/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <android-base/unique_fd.h>
#include <android/binder_ibinder_platform.h>
#include <cutils/properties.h>
#include <errno.h>
#include <cstdint>
#include <functional>

#include "ComposerClient.h"
#include "Debug.h"
#include "DeviceManager.h"
#include "DevicePowerManager.h"

#if defined(HWC_AIDL_V3) || defined(HWC_AIDL_V2)
#include "Common.h"
#endif

using ::aidl::android::hardware::graphics::common::PixelFormat;
using ::sunxi::DeviceManager;
using ::sunxi::Display;
using ::sunxi::Layer;

namespace sunxi {
std::shared_ptr<IDeviceFactory> createDeviceFactory();
}

namespace aidl::android::hardware::graphics::composer3::impl {

class ComposerClient::DisplayLockGuard {
public:
    DisplayLockGuard(ComposerClient& composer)
        : mComposer(composer) { }

    ~DisplayLockGuard() {
        if (mLockedDisplay) {
            std::lock_guard<std::mutex> lock(mComposer.mDisplayMutex);
            mLockedDisplay->decrementRefCount();
            mComposer.releaseDisplay();
        }
    }

    std::shared_ptr<Display> obtain(hwc2_display_t displayId) {
        std::lock_guard<std::mutex> lock(mComposer.mDisplayMutex);
        if (mComposer.mDisplays.count(displayId)) {
            mLockedDisplay = mComposer.mDisplays[displayId];
            mLockedDisplay->incrementRefCount();
            return mLockedDisplay;
        }
        return nullptr;
    }

private:
    std::shared_ptr<Display> mLockedDisplay{nullptr};
    ComposerClient& mComposer;
};

#define GET_DISPLAY_OR_RETURN_ERROR()                         \
    std::shared_ptr<Display> display = getDisplay(displayId); \
    if (display == nullptr) {                                 \
        DLOGE("failed to get display:%" PRIu64, displayId);   \
        return ToBinderStatus(HWC2::Error::BadDisplay);       \
    }

class ComposerClient::CommandResultWriter {
public:
    CommandResultWriter(std::vector<CommandResultPayload>* results)
          : mIndex(0), mResults(results) {}

    void nextCommand() { ++mIndex; }

    void addError(HWC2::Error error) {
        CommandError commandErrorResult;
        commandErrorResult.commandIndex = mIndex;
        commandErrorResult.errorCode = static_cast<int32_t>(error);
        mResults->emplace_back(std::move(commandErrorResult));
    }

    void addPresentFence(int64_t displayId, ::android::base::unique_fd fence) {
        if (fence >= 0) {
            PresentFence presentFenceResult;
            presentFenceResult.display = displayId;
            presentFenceResult.fence = ndk::ScopedFileDescriptor(fence.release());
            mResults->emplace_back(std::move(presentFenceResult));
        }
    }

    void setClientTargetProperty(int64_t display, const ClientTargetProperty& clientTargetProperty,
                                 float brightness, const DimmingStage& dimmingStage) {
        ClientTargetPropertyWithBrightness clientTargetPropertyWithBrightness;
        clientTargetPropertyWithBrightness.display = display;
        clientTargetPropertyWithBrightness.clientTargetProperty = clientTargetProperty;
        clientTargetPropertyWithBrightness.brightness = brightness;
        clientTargetPropertyWithBrightness.dimmingStage = dimmingStage;
        mResults->emplace_back(std::move(clientTargetPropertyWithBrightness));
    }

    void addReleaseFences(int64_t displayId,
                          std::unordered_map<int64_t, ::android::base::unique_fd> layerFences) {
        ReleaseFences releaseFencesResult;
        releaseFencesResult.display = displayId;
        for (auto& [layer, layerFence] : layerFences) {
            if (layerFence >= 0) {
                ReleaseFences::Layer releaseFencesLayerResult;
                releaseFencesLayerResult.layer = layer;
                releaseFencesLayerResult.fence = ndk::ScopedFileDescriptor(layerFence.release());
                releaseFencesResult.layers.emplace_back(std::move(releaseFencesLayerResult));
            }
        }
        mResults->emplace_back(std::move(releaseFencesResult));
    }

    void addChanges(const DisplayChanges& changes) {
        if (changes.compositionChanges) {
            mResults->emplace_back(*changes.compositionChanges);
        }
        if (changes.displayRequestChanges) {
            mResults->emplace_back(*changes.displayRequestChanges);
        }
    }

    void addPresentOrValidateResult(int64_t displayId, PresentOrValidate::Result pov) {
        PresentOrValidate result;
        result.display = displayId;
        result.result = pov;
        mResults->emplace_back(std::move(result));
    }

private:
    int32_t mIndex = 0;
    std::vector<CommandResultPayload>* mResults = nullptr;
};

int ComposerClient::initializeDevices() {
    {
        // make sure all displays are close
        std::lock_guard<std::mutex> lock(mDisplayMutex);
        mDisplays.clear();
        mValidDisplayHandles.clear();
    }

    sunxi::HotplugCallback cb = [this](int32_t display, bool connected) {
        this->onHotplugReceived(display, connected);
    };

    mDeviceManager = std::make_shared<DeviceManager>();
    mDeviceManager->registerHotplugCallback(cb);
    mDeviceManager->startEventThread();

    mPowerManager = sunxi::createDevicePowerManager();
    mDevicePool = sunxi::createDeviceFactory();
    mDevicePool->registerDeviceChangedListener(mDeviceManager.get());
    mDevicePool->setDeviceManager(mDeviceManager.get());
    mDevicePool->scanConnectedDevice();
    mDevicePool->publicVendorService();

#ifdef WRITE_BACK_MODE
    WriteBackManager::getWbInstance()->setDevicePool(mDevicePool);
#endif
    return 0;
}

void ComposerClient::terminateDevices()
{
    mDeviceManager->stopEventThread();
    mDeviceManager = nullptr;

    // force driver into idle state
    mPowerManager->setRuntimeStateIdle();
    mPowerManager = nullptr;

    if (mDisplays.size() > 0) {
        DLOGW("maybe surfaceFlinger crash!!!");
        std::lock_guard<std::mutex> lock(mDisplayMutex);
        // blank all displays
        for (auto& entry : mDisplays) {
            std::shared_ptr<Display> display = entry.second;
            display->setPowerMode(HWC2_POWER_MODE_OFF);
        }
    }

    mDisplays.clear();
    mDevicePool = nullptr;
}

void ComposerClient::onHotplugReceived(int32_t handle, bool connected) {
    hwc2_display_t id = static_cast<hwc2_display_t>(handle);
    DLOGI("display(%lld) connect state[%d]", id, connected);

    if (connected) {
        auto error = mResources->addPhysicalDisplay(id);
        if (error != HWC2::Error::None) {
            DLOGE("%s failed to initialize display:%" PRIu64 " resources", __FUNCTION__, id);
            return;
        }

        std::unique_lock<std::mutex> lock(mDisplayMutex);
        DLOGI("display size: %d display.0 %d display.1 %d display.%lld %d", mDisplays.size(),
              mDisplays.count(0), mDisplays.count(1), id, mDisplays.count(id));
        if (mDisplays.count(id) == 1) {
            if (mDisplays[id]->isConnected()) {
                DLOGW("display(%lld) is already connected", id);
                return;
            }

            waitForDisplayIdle(lock, id);
            mDisplays[id]->hotplugIn(id);
        } else {
            auto display = std::make_shared<Display>(id, mDeviceManager);
            mDisplays.emplace(id, std::move(display));
        }

        auto& display = mDisplays[id];
        DLOGW("display(%lld) is %p", id, display.get());
        if (id == WBID) display->setPowerMode(HWC2_POWER_MODE_ON);
        display->setEventHandler(this);
        mValidDisplayHandles.insert(handle);
    } else {
        std::unique_lock<std::mutex> lock(mDisplayMutex);
        if (!mDisplays.count(id) || !mDisplays[id]->isConnected()) {
            DLOGW("display(%lld) is already disconnect", id);
            return;
        }
    }

#ifdef WRITE_BACK_MODE
    WriteBackManager::getWbInstance()->setDisplays(mDisplays);
    if (id == WBID) {
        return;
    }
#endif
    {
        std::lock_guard<std::mutex> lock(mCallbackMutex);
        if (mCallbacks == nullptr) {
            int state = connected ? HWC2_CONNECTION_CONNECTED : HWC2_CONNECTION_DISCONNECTED;
            auto event = std::make_pair(id, state);
            mPendingHotplugs.push_back(event);
            mCondition.notify_all();
            return;
        }
    }
    mCallbacks->onHotplug(id, connected);
    if (!connected) {
        {
            std::unique_lock<std::mutex> lock(mStateMutex);
            std::chrono::milliseconds timeout(50);
            do {
                mCallbacks->onRefresh(id);
            } while (mConditionPlugOut.wait_for(lock, timeout) ==
                        std::cv_status::timeout || !mDisplays[id]->shouldDestroy());

            waitForDisplayIdle(lock, id);
            mDisplays[id]->hotplugOut(id);

            mResources->removeDisplay(id);
        }
    }
}

void ComposerClient::waitForHotplugIssued(std::unique_lock<std::mutex>& lock) {
    mCondition.wait(lock);
}

void ComposerClient::releaseDisplay() {
    mDisplayReleaseCondition.notify_all();
}

void ComposerClient::waitForDisplayIdle(std::unique_lock<std::mutex>& lock, int displayId)
{
    mDisplayReleaseCondition.wait(lock, [&, this]{
            if (mDisplays.count(displayId))
                return mDisplays[displayId]->isUnreferenced();
            return true;
        });
}

void ComposerClient::onVSyncReceived(hwc2_display_t id, int64_t timestamp) {
    if (mCallbacks == nullptr) return;

    std::shared_ptr<Display> display = getDisplay(id);
    if (display == nullptr) {
        DLOGW("%s failed to get display:%" PRIu64, __FUNCTION__, id);
        return;
    }
    int32_t vsyncPeriodNanos = display->getVsyncPeriod();
    DLOGD_IF(kTagVSync, "display=%" PRIu64 " ts=%" PRId64 " period=%" PRId64, id, timestamp, vsyncPeriodNanos);
    mCallbacks->onVsync(id, timestamp, vsyncPeriodNanos);
}

void ComposerClient::onRefreshReceived(hwc2_display_t id) {
    if (mCallbacks == nullptr) return;
    mCallbacks->onRefresh(id);
}

std::shared_ptr<Display> ComposerClient::getDisplay(hwc2_display_t id) {
    std::lock_guard<std::mutex> lock(mDisplayMutex);
    if (mDisplays.count(id)) {
        return mDisplays[id];
    }
    return nullptr;
}

void ComposerClient::dumpStatus(uint32_t* size, char* buffer) {
    if (buffer == nullptr) {
        *size = 8192;
        return;
    }

    std::string s("\nSUNXI HWC:\n");
    if (buffer) {
        std::lock_guard<std::mutex> lock(mDisplayMutex);
        for (int id = HWC_DISPLAY_PRIMARY; id <= HWC_DISPLAY_EXTERNAL; id++) {
            if (mDisplays.count(id)) {
                std::string result;
                mDisplays[id]->dump(result);
                s.append(result);
            }
        }
    }
    s.append("\n");

    // dump DeviceFactory debug info
    mDevicePool->dump(s);
    s.append("\n");

    *size = s.size() > 8192 ? 8192 : s.size();
    s.copy(buffer, *size);
}

// TODO add more callback handler
ndk::ScopedAStatus ComposerClient::registerCallback(
        const std::shared_ptr<IComposerCallback>& callback) {
    std::unique_lock<std::mutex> lock(mCallbackMutex);

    mResources = std::make_unique<ComposerResources>();
    if (!mResources) {
        DLOGE("%s failed to allocate ComposerResources", __FUNCTION__);
        return ToBinderStatus(HWC2::Error::NoResources);
    }

    auto err = mResources->init();
    if (err != HWC2::Error::None) {
        DLOGE("%s failed to initialize ComposerResources", __FUNCTION__);
        return ToBinderStatus(err);
    }

    // After hotplug callback installed, SurfaceFlinger is ready to
    // handle primary display, So initialize devices at this point.
    int error = initializeDevices();
    if (error != 0) {
        DLOGE("Failed to initialize ComposerClient: %s", strerror(error));
    }
    // Wait for display connected, so that we can perform
    // primary display's hotplug event at surfaceflinger's main thread.
    waitForHotplugIssued(lock);
    mCallbacks = callback;
    for (auto& item : mPendingHotplugs) {
        mCallbacks->onHotplug(item.first, item.second == HWC2_CONNECTION_CONNECTED ? true : false);
    }
    mPendingHotplugs.clear();

    return ndk::ScopedAStatus::ok();
}

ComposerClient::ComposerClient() {
    DEBUG_LOG("%s", __FUNCTION__);
}

ComposerClient::~ComposerClient() {
    DEBUG_LOG("%s", __FUNCTION__);
    std::unique_lock<std::mutex> lock(mStateMutex);
    terminateDevices();
}

ndk::ScopedAStatus ComposerClient::createLayer(int64_t displayId, int32_t bufferSlotCount,
                                               int64_t* layerId) {
    DEBUG_LOG("%s display:%" PRIu64, __FUNCTION__, displayId);

    std::unique_lock<std::mutex> lock(mStateMutex);

    DisplayLockGuard displayGuard(*this);
    std::shared_ptr<Display> display = displayGuard.obtain(displayId);

    if (display == nullptr) {
        DLOGE("failed to get display:%" PRIu64, displayId);
        return ToBinderStatus(HWC2::Error::BadDisplay);
    }

    HWC2::Error error = display->createLayer(reinterpret_cast<hwc2_layer_t*>(layerId));
    if (error != HWC2::Error::None) {
        DLOGE("%s: display:%" PRIu64 " failed to create layer", __FUNCTION__, displayId);
        return ToBinderStatus(error);
    }

    error = mResources->addLayer(displayId, *layerId, bufferSlotCount);
    if (error != HWC2::Error::None) {
        DLOGE("%s: display:%" PRIu64 " resources failed to create layer", __FUNCTION__, displayId);
        return ToBinderStatus(error);
    }

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::createVirtualDisplay(int32_t /*width*/, int32_t /*height*/,
                                                        PixelFormat /*formatHint*/,
                                                        int32_t /*outputBufferSlotCount*/,
                                                        VirtualDisplay* /*display*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::destroyLayer(int64_t displayId, int64_t layerId) {
    DEBUG_LOG("%s display:%" PRIu64, __FUNCTION__, displayId);

    std::unique_lock<std::mutex> lock(mStateMutex);

    DisplayLockGuard displayGuard(*this);
    std::shared_ptr<Display> display = displayGuard.obtain(displayId);

    if (display == nullptr) {
        DLOGE("failed to get display:%" PRIu64, displayId);
        return ToBinderStatus(HWC2::Error::BadDisplay);
    }

    HWC2::Error error = display->destroyLayer(layerId);
    if (error != HWC2::Error::None) {
        DLOGE("%s: display:%" PRIu64 " failed to destroy layer:%" PRIu64, __FUNCTION__, displayId,
              layerId);
        return ToBinderStatus(error);
    }

    error = mResources->removeLayer(displayId, layerId);
    if (error != HWC2::Error::None) {
        DLOGE("%s: display:%" PRIu64 " resources failed to destroy layer:%" PRIu64, __FUNCTION__,
              displayId, layerId);
        return ToBinderStatus(error);
    }

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::destroyVirtualDisplay(int64_t /*displayId*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::executeCommands(
        const std::vector<DisplayCommand>& commands,
        std::vector<CommandResultPayload>* commandResultPayloads) {
    DEBUG_LOG("%s", __FUNCTION__);

    bool isExternalDisplayCommandExist = false;
    std::unique_lock<std::mutex> lock(mStateMutex);

    mCommandResults = std::make_unique<CommandResultWriter>(commandResultPayloads);

    for (const DisplayCommand& command : commands) {
        executeDisplayCommand(command);
        mCommandResults->nextCommand();
        if (command.display == HWC_DISPLAY_EXTERNAL)
            isExternalDisplayCommandExist = true;
    }
    if (!isExternalDisplayCommandExist)
        mConditionPlugOut.notify_all();

    mCommandResults.reset();

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getActiveConfig(int64_t displayId, int32_t* config) {
    DEBUG_LOG("%s", __FUNCTION__);
    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    hwc2_config_t hwcConfig;
    auto ret = ToBinderStatus(display->getActiveConfig(&hwcConfig));

    h2a::translate(hwcConfig, *config);
    return ret;
}

ndk::ScopedAStatus ComposerClient::getColorModes(int64_t displayId,
                                                 std::vector<ColorMode>* colorModes) {
    DEBUG_LOG("%s", __FUNCTION__);
    uint32_t num = 0;
    int32_t* modes = nullptr;
    HWC2::Error err;
    int i;
    ColorMode mode;

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    err = display->getColorModes(&num, modes);
    if (err != HWC2::Error::None || num == 0) return ToBinderStatus(err);
    modes = new int32_t[num];

    err = display->getColorModes(&num, modes);
    if (err != HWC2::Error::None) return ToBinderStatus(err);
    for (i = 0; i < num; i++) {
        h2a::translate(modes[i], mode);
        colorModes->push_back(mode);
    }

    delete[] modes;
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDataspaceSaturationMatrix(common::Dataspace dataspace,
                                                                std::vector<float>* matrix) {
    DEBUG_LOG("%s", __FUNCTION__);

    if (dataspace != common::Dataspace::SRGB_LINEAR) {
        return ToBinderStatus(HWC2::Error::BadParameter);
    }

    // clang-format off
  constexpr std::array<float, 16> kUnit {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f,
  };
    // clang-format on
    matrix->clear();
    matrix->insert(matrix->begin(), kUnit.begin(), kUnit.end());

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayAttribute(int64_t displayId, int32_t config,
                                                       DisplayAttribute attribute, int32_t* value) {
    DEBUG_LOG("%s", __FUNCTION__);
    HWC2::Error err;
    int32_t hwcAttr;
    a2h::translate(attribute, hwcAttr);
    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    err = display->getDisplayAttribute(config, hwcAttr, value);
    return ToBinderStatus(err);
}

// FIXME
ndk::ScopedAStatus ComposerClient::getDisplayCapabilities(int64_t displayId,
                                                          std::vector<DisplayCapability>* outCaps) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    outCaps->emplace_back(DisplayCapability::SKIP_CLIENT_COLOR_TRANSFORM);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayConfigs(int64_t displayId,
                                                     std::vector<int32_t>* outConfigs) {
    std::unique_lock<std::mutex> lock(mStateMutex);
    HWC2::Error err;
    uint32_t num;
    int i;
    hwc2_config_t* cfgs = nullptr;
    DEBUG_LOG("%s", __FUNCTION__);
    GET_DISPLAY_OR_RETURN_ERROR();
    err = display->getDisplayConfigs(&num, cfgs);
    if (err != HWC2::Error::None || num == 0) return ToBinderStatus(err);
    cfgs = new hwc2_config_t[num];

    err = display->getDisplayConfigs(&num, cfgs);
    if (err != HWC2::Error::None) return ToBinderStatus(err);
    for (i = 0; i < num; i++) outConfigs->push_back(cfgs[i]);

    delete[] cfgs;
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayConnectionType(int64_t displayId,
                                                            DisplayConnectionType* outType) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    if (displayId == HWC_DISPLAY_PRIMARY)
        *outType = DisplayConnectionType::INTERNAL;
    else
        *outType = DisplayConnectionType::EXTERNAL;

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayIdentificationData(
        int64_t displayId, DisplayIdentification* outIdentification) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    outIdentification->port = display->getDisplayId();
    outIdentification->data = *(display->getDisplayIdentificationData());

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayName(int64_t displayId, std::string* outName) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    *outName = "display sunxi"; // TODO
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayVsyncPeriod(int64_t displayId,
                                                         int32_t* outVsyncPeriod) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    *outVsyncPeriod = display->getVsyncPeriod();

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayedContentSample(int64_t displayId, int64_t /*maxFrames*/,
                                                             int64_t /*timestamp*/,
                                                             DisplayContentSample* /*outSamples*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::getDisplayedContentSamplingAttributes(
        int64_t displayId, DisplayContentSamplingAttributes* /*outAttributes*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

static common::Transform parsePhysicalOrientationValue(const char* pro)
{
    int orientation = 0;
    std::string content(pro);

    auto loc = content.find("ORIENTATION_");
    if (loc != std::string::npos) {
        /* available config:
         *   ORIENTATION_0
         *   ORIENTATION_90
         *   ORIENTATION_180
         *   ORIENTATION_270
         */
        std::string deg = content.substr(loc + strlen("ORIENTATION_"));
        orientation = std::stoi(deg) / 90;
    } else {
        /*
         * user orientation define:
         *   0 -- no rotate
         *   1 -- rotate 90
         *   2 -- rotate 180
         *   3 -- rotate 270
         */
        orientation = std::stoi(content);
    }
    switch (orientation) {
        case 0: return common::Transform::NONE;
        case 1: return common::Transform::ROT_90;
        case 2: return common::Transform::ROT_180;
        case 3: return common::Transform::ROT_270;
        default:
                DLOGW("unrecognized rot [%s], use default ROT_0", pro);
                return common::Transform::NONE;
    }
}

ndk::ScopedAStatus ComposerClient::getDisplayPhysicalOrientation(
        int64_t displayId, common::Transform* outOrientation) {
    DEBUG_LOG("%s", __FUNCTION__);

    char rotstr[PROPERTY_VALUE_MAX] = {0};
    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    if (displayId == HWC_DISPLAY_PRIMARY) {
        property_get("ro.surface_flinger.primary_display_orientation", rotstr, "ORIENTATION_0");
    } else {
        property_get("persist.vendor.display.external.orientation", rotstr, "0");
    }

    *outOrientation = parsePhysicalOrientationValue(rotstr);
    DLOGI("display[%" PRIu64 "] physical orientation: %s", displayId, common::toString(*outOrientation).c_str());
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getHdrCapabilities(int64_t displayId,
                                                      HdrCapabilities* outCapabilities) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);
    GET_DISPLAY_OR_RETURN_ERROR();
    uint32_t num = 0;
    int32_t* hwcHdrTypes;
    common::Hdr hdr;
    auto err = display->getHdrCapabilities(&num, nullptr, nullptr, nullptr, nullptr);
    if (err != HWC2::Error::None || num == 0) return ToBinderStatus(err);
    hwcHdrTypes = new int32_t[num];
    err = display->getHdrCapabilities(&num, hwcHdrTypes, nullptr, nullptr, nullptr);
    if (err != HWC2::Error::None) return ToBinderStatus(err);

    for (uint32_t i = 0; i < num; i++) {
        h2a::translate(hwcHdrTypes[i], hdr);
        outCapabilities->types.push_back(hdr);
    }

    delete[] hwcHdrTypes;
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getMaxVirtualDisplayCount(int32_t* outCount) {
    DEBUG_LOG("%s", __FUNCTION__);

    // Not supported.
    *outCount = 0;

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getPerFrameMetadataKeys(
        int64_t displayId, std::vector<PerFrameMetadataKey>* /*outKeys*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::getReadbackBufferAttributes(
        int64_t displayId, ReadbackBufferAttributes* /*outAttributes*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::getReadbackBufferFence(
        int64_t displayId, ndk::ScopedFileDescriptor* /*outAcquireFence*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

// FIXME
ndk::ScopedAStatus ComposerClient::getRenderIntents(int64_t displayId, ColorMode mode,
                                                    std::vector<RenderIntent>* outIntents) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    int32_t hwcmode;
    a2h::translate(mode, hwcmode);

    if (hwcmode < HAL_COLOR_MODE_NATIVE || hwcmode > HAL_COLOR_MODE_DISPLAY_P3)
        return ToBinderStatus(HWC2::Error::BadParameter);

    outIntents->push_back(RenderIntent::COLORIMETRIC);
    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getSupportedContentTypes(int64_t displayId,
                                                            std::vector<ContentType>* /*outTypes*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::getDisplayDecorationSupport(
        int64_t displayId, std::optional<common::DisplayDecorationSupport>* /*outSupport*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setActiveConfig(int64_t displayId, int32_t configId) {
    DEBUG_LOG("%s display:%" PRIu64 " config:%" PRIu32, __FUNCTION__, displayId, configId);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(display->setActiveConfig(configId));
}

// TODO
ndk::ScopedAStatus ComposerClient::setActiveConfigWithConstraints(int64_t displayId,
        int32_t configId, const VsyncPeriodChangeConstraints& constraints,
        VsyncPeriodChangeTimeline* outTimeline)
{
    DEBUG_LOG("%s display:%" PRIu64 " config:%" PRIu32, __FUNCTION__, displayId, configId);

    std::unique_lock<std::mutex> lock(mStateMutex);
    GET_DISPLAY_OR_RETURN_ERROR();

    hwc_vsync_period_change_timeline_t timeline;
    auto ret = display->setActiveConfigWithConstraints(
            configId, constraints.seamlessRequired, constraints.desiredTimeNanos, timeline);

    if (ret == HWC2::Error::None) {
        outTimeline->newVsyncAppliedTimeNanos = timeline.newVsyncAppliedTimeNanos;
        outTimeline->refreshRequired = timeline.refreshRequired;
        outTimeline->refreshTimeNanos = timeline.refreshTimeNanos;

        if (constraints.desiredTimeNanos < outTimeline->newVsyncAppliedTimeNanos && mCallbacks) {
            mCallbacks->onVsyncPeriodTimingChanged(
                    displayId, {outTimeline->newVsyncAppliedTimeNanos, false, 0});
        }
    }

    return ToBinderStatus(ret);
}

// TODO
ndk::ScopedAStatus ComposerClient::setBootDisplayConfig(int64_t displayId, int32_t /*configId*/) {
    DEBUG_LOG("%s display:%" PRIu64 " config:%" PRIu32, __FUNCTION__, displayId, configId);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

// TODO
ndk::ScopedAStatus ComposerClient::clearBootDisplayConfig(int64_t displayId) {
    DEBUG_LOG("%s display:%" PRIu64, __FUNCTION__, displayId);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

// TODO
ndk::ScopedAStatus ComposerClient::getPreferredBootDisplayConfig(int64_t displayId,
                                                                 int32_t* outConfigId) {
    DEBUG_LOG("%s display:%" PRIu64, __FUNCTION__, displayId);

    std::unique_lock<std::mutex> lock(mStateMutex);
    *outConfigId = 0;

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setAutoLowLatencyMode(int64_t displayId, bool /*on*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setClientTargetSlotCount(int64_t displayId, int32_t count) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(mResources->setDisplayClientTargetCacheSize(displayId, count));
}

// TODO
ndk::ScopedAStatus ComposerClient::setColorMode(int64_t displayId, ColorMode mode,
                                                RenderIntent intent) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    int32_t hwcmode;
    int32_t hwcintent;
    a2h::translate(mode, hwcmode);
    a2h::translate(intent, hwcintent);

    if (hwcmode < HAL_COLOR_MODE_NATIVE || hwcmode > HAL_COLOR_MODE_DISPLAY_P3)
        return ToBinderStatus(HWC2::Error::BadParameter);

    if (hwcintent < HAL_COLOR_TRANSFORM_IDENTITY || hwcintent > HAL_COLOR_TRANSFORM_CORRECT_TRITANOPIA)
        return ToBinderStatus(HWC2::Error::BadParameter);


    return ToBinderStatus(HWC2::Error::None);
}

ndk::ScopedAStatus ComposerClient::setContentType(int64_t displayId, ContentType type) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();
    hwc2_content_type_t hwcContet;
    a2h::translate(type, hwcContet);
    if (hwcContet == HWC2_CONTENT_TYPE_NONE)
        return ToBinderStatus(HWC2::Error::None);

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setDisplayedContentSamplingEnabled(
        int64_t displayId, bool /*enable*/, FormatColorComponent /*componentMask*/, int64_t /*maxFrames*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setPowerMode(int64_t displayId, PowerMode mode) {
    DEBUG_LOG("%s", __FUNCTION__);

    HWC2::Error err = HWC2::Error::Unsupported;
    int32_t hwcMode;
    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    a2h::translate(mode, hwcMode);
    if (mode == PowerMode::ON_SUSPEND)
        return ToBinderStatus(HWC2::Error::Unsupported);

    err = display->setPowerMode(hwcMode);

    // only response for primary display power request
    if (err == HWC2::Error::None && displayId == HWC_DISPLAY_PRIMARY)
        mPowerManager->setRuntimeState(hwcMode);

    return ToBinderStatus(err);
}

ndk::ScopedAStatus ComposerClient::setReadbackBuffer(
        int64_t displayId, const aidl::android::hardware::common::NativeHandle& buffer,
        const ndk::ScopedFileDescriptor& /*releaseFence*/) {
    DEBUG_LOG("%s", __FUNCTION__);
    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    // Owned by mResources.
    buffer_handle_t importedBuffer = nullptr;

    auto releaser = mResources->createReleaser(true /* isBuffer */);
    auto error = mResources->getDisplayReadbackBuffer(displayId, buffer, &importedBuffer,
                                                      releaser.get());
    if (error != HWC2::Error::None) {
        DLOGE("%s: failed to get readback buffer from resources.", __FUNCTION__);
        return ToBinderStatus(error);
    }
    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::setVsyncEnabled(int64_t displayId, bool enabled) {
    DEBUG_LOG("%s", __FUNCTION__);

    std::unique_lock<std::mutex> lock(mStateMutex);

    GET_DISPLAY_OR_RETURN_ERROR();

    return ToBinderStatus(display->setVsyncEnabled(enabled));
}

ndk::ScopedAStatus ComposerClient::setIdleTimerEnabled(int64_t /*displayId*/, int32_t /*timeoutMs*/) {
    DEBUG_LOG("%s", __FUNCTION__);
    /*
      std::unique_lock<std::mutex> lock(mStateMutex);

      GET_DISPLAY_OR_RETURN_ERROR();

      return ToBinderStatus(display->setIdleTimerEnabled(timeoutMs));*/
    return ToBinderStatus(HWC2::Error::Unsupported);
}

ndk::SpAIBinder ComposerClient::createBinder() {
    auto binder = BnComposerClient::createBinder();
    AIBinder_setInheritRt(binder.get(), true);
    return binder;
}

namespace {

#define DISPATCH_LAYER_COMMAND(layerCmd, display, layer, field, funcName)           \
    do {                                                                            \
        if (layerCmd.field) {                                                       \
            ComposerClient::executeLayerCommandSetLayer##funcName(display, layer,   \
                                                                  *layerCmd.field); \
        }                                                                           \
    } while (0)

#define DISPATCH_DISPLAY_COMMAND(displayCmd, display, field, funcName)   \
    do {                                                                 \
        if (displayCmd.field) {                                          \
            executeDisplayCommand##funcName(display, *displayCmd.field); \
        }                                                                \
    } while (0)

#define DISPATCH_DISPLAY_BOOL_COMMAND(displayCmd, display, field, funcName) \
    do {                                                                    \
        if (displayCmd.field) {                                             \
            executeDisplayCommand##funcName(display);                       \
        }                                                                   \
    } while (0)

#define DISPATCH_DISPLAY_BOOL_COMMAND_AND_DATA(displayCmd, display, field, data, funcName) \
    do {                                                                                   \
        if (displayCmd.field) {                                                            \
            executeDisplayCommand##funcName(display, displayCmd.data);                     \
        }                                                                                  \
    } while (0)

#define LOG_DISPLAY_COMMAND_ERROR(display, error)                                              \
    do {                                                                                       \
        const std::string errorString = toString(error);                                       \
        DLOGE("%s: display:%" PRId64 " failed with:%s", __FUNCTION__, display->getDisplayId(), \
              errorString.c_str());                                                            \
    } while (0)

#define LOG_LAYER_COMMAND_ERROR(display, layer, error)                                  \
    do {                                                                                \
        const std::string errorString = toString(error);                                \
        DLOGE("%s: display:%" PRId64 " layer:%" PRId64 " failed with:%s", __FUNCTION__, \
              display->getDisplayId(), layer->id(), errorString.c_str());               \
    } while (0)

} // namespace

void ComposerClient::executeDisplayCommand(const DisplayCommand& displayCommand) {
    DisplayLockGuard displayGuard(*this);
    std::shared_ptr<Display> display = displayGuard.obtain(displayCommand.display);

    if (display == nullptr) {
        mCommandResults->addError(HWC2::Error::BadDisplay);
        return;
    }

    for (const LayerCommand& layerCmd : displayCommand.layers) {
        executeLayerCommand(display.get(), layerCmd);
    }

    DISPATCH_DISPLAY_COMMAND(displayCommand, display.get(), colorTransformMatrix,
                             SetColorTransform);
    DISPATCH_DISPLAY_COMMAND(displayCommand, display.get(), brightness, SetBrightness);
    DISPATCH_DISPLAY_COMMAND(displayCommand, display.get(), clientTarget, SetClientTarget);
    DISPATCH_DISPLAY_COMMAND(displayCommand, display.get(), virtualDisplayOutputBuffer,
                             SetOutputBuffer);
    DISPATCH_DISPLAY_BOOL_COMMAND_AND_DATA(displayCommand, display.get(), validateDisplay,
                                           expectedPresentTime, ValidateDisplay);
    DISPATCH_DISPLAY_BOOL_COMMAND(displayCommand, display.get(), acceptDisplayChanges,
                                  AcceptDisplayChanges);
    DISPATCH_DISPLAY_BOOL_COMMAND(displayCommand, display.get(), presentDisplay, PresentDisplay);
    DISPATCH_DISPLAY_BOOL_COMMAND_AND_DATA(displayCommand, display.get(), presentOrValidateDisplay,
                                           expectedPresentTime, PresentOrValidateDisplay);
}

void ComposerClient::executeLayerCommand(Display* display, const LayerCommand& layerCommand) {
    std::shared_ptr<Layer> layer = display->getLayer(layerCommand.layer);
    if (layer == nullptr) {
        mCommandResults->addError(HWC2::Error::BadLayer);
        return;
    }

    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), cursorPosition, CursorPosition);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), buffer, Buffer);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), damage, SurfaceDamage);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), blendMode, BlendMode);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), color, Color);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), composition, Composition);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), dataspace, Dataspace);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), displayFrame, DisplayFrame);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), planeAlpha, PlaneAlpha);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), sidebandStream, SidebandStream);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), sourceCrop, SourceCrop);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), transform, Transform);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), visibleRegion, VisibleRegion);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), z, ZOrder);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), colorTransform, ColorTransform);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), brightness, Brightness);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), perFrameMetadata, PerFrameMetadata);
    DISPATCH_LAYER_COMMAND(layerCommand, display, layer.get(), perFrameMetadataBlob,
                           PerFrameMetadataBlobs);
}

void ComposerClient::executeDisplayCommandSetColorTransform(Display* display,
                                                            const std::vector<float>& matrix) {
    DEBUG_LOG("%s", __FUNCTION__);
    constexpr std::array<float, 16> kIdentity = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
    const bool isIdentity = (std::equal(matrix.begin(), matrix.end(), kIdentity.begin()));
    const common::ColorTransform hint = isIdentity ? common::ColorTransform::IDENTITY
                                                   : common::ColorTransform::ARBITRARY_MATRIX;
    int32_t hwcHint;
    a2h::translate(hint, hwcHint);

    //elements in vector is memory-contiguous
    auto error = display->setColorTransform(&matrix[0], hwcHint);
    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeDisplayCommandSetBrightness(Display* display,
                                                        const DisplayBrightness& /*brightness*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = HWC2::Error::Unsupported;
    LOG_DISPLAY_COMMAND_ERROR(display, error);
    mCommandResults->addError(error);
}

void ComposerClient::executeDisplayCommandSetClientTarget(Display* display,
                                                          const ClientTarget& clientTarget) {
    DEBUG_LOG("%s", __FUNCTION__);

    // Owned by mResources.
    buffer_handle_t importedBuffer = nullptr;

    auto releaser = mResources->createReleaser(/*isBuffer=*/true);
    auto error = mResources->getDisplayClientTarget(display->getDisplayId(), clientTarget.buffer,
                                                    &importedBuffer, releaser.get());
    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
        return;
    }

    // it's not defined as const. drop the const to avoid dup
    auto& sfd = const_cast<ndk::ScopedFileDescriptor&>(clientTarget.buffer.fence);
    // take the ownership
    int32_t fence = sfd.get();
    int32_t hwcDataspace;
    *sfd.getR() = -1;

    hwc_region_t r;
    r.numRects = 0;

    a2h::translate(clientTarget.dataspace, hwcDataspace);

    error = display->setClientTarget(importedBuffer, fence, hwcDataspace, r /*not used*/);

    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
        return;
    }
}

void ComposerClient::executeDisplayCommandSetOutputBuffer(Display* display, const Buffer& buffer) {
    DEBUG_LOG("%s", __FUNCTION__);

    // Owned by mResources.
    buffer_handle_t importedBuffer = nullptr;

    auto releaser = mResources->createReleaser(/*isBuffer=*/true);
    auto error = mResources->getDisplayOutputBuffer(display->getDisplayId(), buffer,
                                                    &importedBuffer, releaser.get());
    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
        return;
    }
}

void ComposerClient::executeDisplayCommandValidateDisplay(
        Display* display, const std::optional<ClockMonotonicTimestamp> expectedPresentTime) {
    DEBUG_LOG("%s", __FUNCTION__);

    DisplayChanges changes;
    Composition com;
    uint32_t num_types = 0;
    uint32_t num_requests = 0;

    if (expectedPresentTime)
        display->setExpectedPresentTime(expectedPresentTime->timestampNanos);

    auto error = display->validateDisplay(&num_types, &num_requests);
    if (error != HWC2::Error::None && error != HWC2::Error::HasChanges) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
    } else {
        if (num_types > 0) {
            hwc2_layer_t* layers = new hwc2_layer_t[num_types];
            int32_t* types = new int32_t[num_types];

            display->getChangedCompositionTypes(&num_types, layers, types);
            for (int i = 0; i < num_types; i++) {
                h2a::translate(types[i], com);
                changes.addLayerCompositionChange(display->getDisplayId(), layers[i], com);
            }
            delete[] layers;
            delete[] types;
        }
        mCommandResults->addChanges(changes);
    }

    mResources->setDisplayMustValidateState(display->getDisplayId(), false);
}

void ComposerClient::executeDisplayCommandAcceptDisplayChanges(Display* display) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = display->acceptDisplayChanges();
    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeDisplayCommandPresentOrValidateDisplay(
        Display* display, const std::optional<ClockMonotonicTimestamp> /*expectedPresentTime*/) {
    DEBUG_LOG("%s", __FUNCTION__);

    Composition com;
    DisplayChanges changes;
    uint32_t num_types = 0;
    uint32_t num_requests = 0;

    auto error = display->validateDisplay(&num_types, &num_requests);
    if (error != HWC2::Error::None && error != HWC2::Error::HasChanges) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
    } else {
        if (num_types > 0) {
            hwc2_layer_t* layers = new hwc2_layer_t[num_types];
            int32_t* types = new int32_t[num_types];

            display->getChangedCompositionTypes(&num_types, layers, types);
            for (int i = 0; i < num_types; i++) {
                h2a::translate(types[i], com);
                changes.addLayerCompositionChange(display->getDisplayId(), layers[i], com);
            }
            delete[] layers;
            delete[] types;
        }
        mCommandResults->addChanges(changes);
        mCommandResults->addPresentOrValidateResult(display->getDisplayId(),
                                                    PresentOrValidate::Result::Validated);
    }

    /*
        ClientTargetProperty clientTargetProperty{common::PixelFormat::RGBA_8888,
                                                  common::Dataspace::SRGB};
            static constexpr float kBrightness = 1.f;
        DimmingStage dimmingStage = DimmingStage::NONE;
            mCommandResults->setClientTargetProperty(display->getDisplayId(), clientTargetProperty,
       kBrightness, dimmingStage);
    */

    mResources->setDisplayMustValidateState(display->getDisplayId(), false);
}

void ComposerClient::executeDisplayCommandPresentDisplay(Display* display) {
    DEBUG_LOG("%s", __FUNCTION__);
    if (mResources->mustValidateDisplay(display->getDisplayId())) {
        DLOGE("%s: display:%" PRIu64 " not validated", __FUNCTION__, display->getDisplayId());
        mCommandResults->addError(HWC2::Error::NotValidated);
        return;
    }

    int32_t retire_fence;
    uint32_t num = 0;
    hwc2_layer_t* layers = nullptr;
    int32_t* fences = nullptr;
    std::unordered_map<int64_t, ::android::base::unique_fd> layerFences;

    auto error = display->presentDisplay(&retire_fence);
    if (error != HWC2::Error::None) {
        LOG_DISPLAY_COMMAND_ERROR(display, error);
        mCommandResults->addError(error);
    } else {
        const int64_t displayId = display->getDisplayId();
        ::android::base::unique_fd displayFence(retire_fence);

        display->getReleaseFences(&num, layers, fences);
        layers = new hwc2_layer_t[num];
        fences = new int32_t[num];
        display->getReleaseFences(&num, layers, fences);
        for (int i = 0; i < num; i++) {
            layerFences[layers[i]] = ::android::base::unique_fd(fences[i]);
        }

        delete[] layers;
        delete[] fences;
        mCommandResults->addPresentFence(displayId, std::move(displayFence));
        mCommandResults->addReleaseFences(displayId, std::move(layerFences));
    }
}

void ComposerClient::executeLayerCommandSetLayerCursorPosition(
        Display* display, Layer* layer, const common::Point& cursorPosition) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = layer->setCursorPosition(cursorPosition.x, cursorPosition.y);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerBuffer(Display* display, Layer* layer,
                                                       const Buffer& buffer) {
    DEBUG_LOG("%s layer %d", __FUNCTION__, layer->id());

    // Owned by mResources.
    buffer_handle_t importedBuffer = nullptr;
    //    private_handle_t copy;

    auto releaser = mResources->createReleaser(/*isBuffer=*/true);
    auto error = mResources->getLayerBuffer(display->getDisplayId(), layer->id(), buffer,
                                            &importedBuffer, releaser.get());
    DEBUG_LOG("%d buffer %p", __LINE__, importedBuffer);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
        DEBUG_LOG("%d", __LINE__);
        return;
    }

    error = layer->setLayerBuffer(importedBuffer, dup(buffer.fence.get()));
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerSurfaceDamage(
        Display* display, Layer* layer, const std::vector<std::optional<common::Rect>>& damage)
{
    DEBUG_LOG("%s", __FUNCTION__);

    std::vector<hwc_rect_t> damageRects;
    for (size_t i = 0; i < damage.size(); i++) {
        if (damage[i].has_value()) {
            const common::Rect& damage_rect = *(damage[i]);
            hwc_rect_t rect;
            a2h::translate(damage_rect, rect);
            damageRects.push_back(rect);
        }
    }

    hwc_region_t damageRegion{0, nullptr};
    if (!damageRects.empty()) {
        damageRegion.numRects = damageRects.size();
        damageRegion.rects = damageRects.data();
    }

    auto error = layer->setLayerSurfaceDamage(damageRegion);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerBlendMode(Display* display, Layer* layer,
                                                          const ParcelableBlendMode& blendMode) {
    DEBUG_LOG("%s", __FUNCTION__);
    int32_t hwcMode;
    a2h::translate(blendMode.blendMode, hwcMode);

    auto error = layer->setLayerBlendMode(hwcMode);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerColor(Display* display, Layer* layer,
                                                      const Color& color) {
    DEBUG_LOG("%s", __FUNCTION__);

    hwc_color_t hwc_c;
    hwc_c.r = 0xff * color.r;
    hwc_c.g = 0xff * color.g;
    hwc_c.b = 0xff * color.b;
    hwc_c.a = 0xff * color.a;

    auto error = layer->setLayerColor(hwc_c);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerComposition(
        Display* display, Layer* layer, const ParcelableComposition& composition) {
    DEBUG_LOG("%s", __FUNCTION__);
    int32_t hwcType;
    a2h::translate(composition.composition, hwcType);

    auto error = layer->setLayerCompositionType(hwcType);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerDataspace(Display* display, Layer* layer,
                                                          const ParcelableDataspace& dataspace) {
    DEBUG_LOG("%s", __FUNCTION__);
    int32_t hwcDataspace;
    a2h::translate(dataspace.dataspace, hwcDataspace);

    auto error = layer->setLayerDataspace((hwcDataspace));
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerDisplayFrame(Display* display, Layer* layer,
                                                             const common::Rect& rect) {
    DEBUG_LOG("%s", __FUNCTION__);
    hwc_rect_t hwcFrame;
    a2h::translate(rect, hwcFrame);

    auto error = layer->setLayerDisplayFrame(hwcFrame);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerPlaneAlpha(Display* display, Layer* layer,
                                                           const PlaneAlpha& planeAlpha) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = layer->setLayerPlaneAlpha(planeAlpha.alpha);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerSidebandStream(
        Display* /*display*/, Layer* /*layer*/,
        const aidl::android::hardware::common::NativeHandle& /*handle*/) {
    DEBUG_LOG("%s", __FUNCTION__);
    mCommandResults->addError(HWC2::Error::Unsupported);
}

void ComposerClient::executeLayerCommandSetLayerSourceCrop(Display* display, Layer* layer,
                                                           const common::FRect& sourceCrop) {
    DEBUG_LOG("%s", __FUNCTION__);

    hwc_frect_t hwcCrop;
    a2h::translate(sourceCrop, hwcCrop);

    auto error = layer->setLayerSourceCrop(hwcCrop);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerTransform(Display* display, Layer* layer,
                                                          const ParcelableTransform& transform) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = layer->setLayerTransform((int32_t)transform.transform);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerVisibleRegion(
        Display* /*display*/, Layer* /*layer*/,
        const std::vector<std::optional<common::Rect>>& /*visibleRegion*/) {
    DEBUG_LOG("%s", __FUNCTION__);
}

void ComposerClient::executeLayerCommandSetLayerZOrder(Display* display, Layer* layer,
                                                       const ZOrder& zOrder) {
    DEBUG_LOG("%s", __FUNCTION__);

    auto error = layer->setLayerZOrder(zOrder.z);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerPerFrameMetadata(
        Display* /*display*/, Layer* /*layer*/,
        const std::vector<std::optional<PerFrameMetadata>>& /*perFrameMetadata*/) {
    DEBUG_LOG("%s", __FUNCTION__);
}

void ComposerClient::executeLayerCommandSetLayerColorTransform(
        Display* display, Layer* layer, const std::vector<float>& colorTransform) {
    DEBUG_LOG("%s", __FUNCTION__);
    auto error = layer->setLayerColorTransform(colorTransform);
    if (error != HWC2::Error::None) {
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
}

void ComposerClient::executeLayerCommandSetLayerBrightness(Display* display, Layer* layer,
                                                           const LayerBrightness& brightness) {
    if (std::isnan(brightness.brightness) || brightness.brightness < 0.0f || brightness.brightness > 1.0) {
        auto error = HWC2::Error::BadParameter;
        LOG_LAYER_COMMAND_ERROR(display, layer, error);
        mCommandResults->addError(error);
    }
    DEBUG_LOG("%s", __FUNCTION__);
}

void ComposerClient::executeLayerCommandSetLayerPerFrameMetadataBlobs(
        Display* /*display*/, Layer* /*layer*/,
        const std::vector<std::optional<PerFrameMetadataBlob>>& /*perFrameMetadataBlob*/) {
    DEBUG_LOG("%s", __FUNCTION__);
}

using NotifyFunctionType = std::function<void()>;
class ComposerClient::AutoDestroyNotify {
public:
    AutoDestroyNotify(NotifyFunctionType cb)
        : mNotifyCallback(cb)
    { }
    ~AutoDestroyNotify() { mNotifyCallback(); }
private:
    NotifyFunctionType mNotifyCallback;
};

void ComposerClient::setOnClientDestroyed(NotifyFunctionType onClientDestroyed) {
    if (onClientDestroyed)
        mDestroyNotify = std::make_unique<AutoDestroyNotify>(onClientDestroyed);
}

#if defined(HWC_AIDL_V3) || defined(HWC_AIDL_V2)
// interfaces for android.hardware.graphics.composer3-V3-ndk

ndk::ScopedAStatus ComposerClient::getOverlaySupport(OverlayProperties* /*properties*/)
{
    return ToBinderStatus(HWC3::Error::Unsupported);
}

ndk::ScopedAStatus ComposerClient::getHdrConversionCapabilities(
        std::vector<aidl::android::hardware::graphics::common::HdrConversionCapability>*
                capabilities)
{
    // TODO: supported hdr capabilities for homlet platform
    capabilities->clear();
    return ToBinderStatus(HWC3::Error::None);
}

ndk::ScopedAStatus ComposerClient::setHdrConversionStrategy(
        const aidl::android::hardware::graphics::common::HdrConversionStrategy& conversionStrategy,
        aidl::android::hardware::graphics::common::Hdr* preferredHdrOutputType)
{
    DEBUG_LOG("%s", __FUNCTION__);
    using HdrConversionStrategyTag =
            aidl::android::hardware::graphics::common::HdrConversionStrategy::Tag;
    switch (conversionStrategy.getTag()) {
        case HdrConversionStrategyTag::autoAllowedHdrTypes: {
            auto autoHdrTypes =
                    conversionStrategy.get<HdrConversionStrategyTag::autoAllowedHdrTypes>();
            if (autoHdrTypes.size() != 0) {
                return ToBinderStatus(HWC3::Error::Unsupported);
            }
            break;
        }
        case HdrConversionStrategyTag::passthrough:
        case HdrConversionStrategyTag::forceHdrConversion: {
            break;
        }
    }
    *preferredHdrOutputType = aidl::android::hardware::graphics::common::Hdr::INVALID;
    return ToBinderStatus(HWC3::Error::None);
}

ndk::ScopedAStatus ComposerClient::setRefreshRateChangedCallbackDebugEnabled(
        int64_t displayId, bool /*enabled*/)
{
    DEBUG_LOG("%s", __FUNCTION__);
    GET_DISPLAY_OR_RETURN_ERROR();
    return ToBinderStatus(HWC3::Error::Unsupported);
}
#endif

#if defined(HWC_AIDL_V3)
ndk::ScopedAStatus ComposerClient::getDisplayConfigurations(int64_t displayId,
        int32_t /*maxFrameIntervalNs*/, std::vector<DisplayConfiguration>* outDisplayConfig)
{
    std::unique_lock<std::mutex> lock(mStateMutex);
    GET_DISPLAY_OR_RETURN_ERROR();

    std::vector<sunxi::DisplayConfig> configs;
    display->getDisplayConfigurations(&configs);

    outDisplayConfig->clear();
    outDisplayConfig->reserve(configs.size());

    for (const auto& it : configs) {
        DisplayConfiguration displayConfiguration;
        displayConfiguration.configId = it.mId;
        displayConfiguration.width = it.mWidth;
        displayConfiguration.height = it.mHeight;
        displayConfiguration.dpi = {static_cast<float>(it.mDpiX), static_cast<float>(it.mDpiY)};
        displayConfiguration.vsyncPeriod = it.mVsyncPeriodNanos;
        displayConfiguration.configGroup = it.mConfigGroup;

        if (it.mVrrConfig) {
            VrrConfig vrr;
            vrr.minFrameIntervalNs = it.mVrrConfig->minFrameIntervalNs;
            displayConfiguration.vrrConfig = vrr;
        }

        outDisplayConfig->emplace_back(displayConfiguration);
    }

    return ToBinderStatus(HWC3::Error::None);
}

ndk::ScopedAStatus ComposerClient::notifyExpectedPresent(int64_t displayId,
        const ClockMonotonicTimestamp& expectedPresentTime, int32_t maxFrameIntervalNs)
{
    DEBUG_LOG("%s", __FUNCTION__);
    GET_DISPLAY_OR_RETURN_ERROR();
    return ToBinderStatus(HWC3::Error::Unsupported);
}
#endif

} // namespace aidl::android::hardware::graphics::composer3::impl

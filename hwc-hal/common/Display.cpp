/*
 * Copyright (C) 2016 The Android Open Source Project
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

#include <array>
#include <chrono>
#include <numeric>
#include <sstream>
#include <thread>
#include <android-base/stringprintf.h>
#include <sync/sync.h>
#include <cutils/properties.h>
#include <utils/Timers.h>

#include "Debug.h"
#include "Display.h"
#include "log/log_main.h"
#include "utils.h"
#include "private_handle.h"

using android::base::StringPrintf;

namespace sunxi {

Display::Display(hwc2_display_t id, std::shared_ptr<DeviceManager>& manager)
    : mHandle(id),
      mType(HWC2::DisplayType::Physical),
      mDeviceManager(manager),
      mClientTarget(std::make_shared<Layer>()),
      mColorMode(0),
      mActiveConfig(),
      mEventHandler(nullptr),
      mFrameNumber(0),
      mConnection(),
      mSkipPresent(false),
      mFenceUseless(false)
{
    mConnection = mDeviceManager->createDeviceConnection(mHandle);
    mConnection.setDisplayEventCallback(this);
    mConnection->skipFrameEnable(!primaryDisplay());
    mConnection->setAsPrimary(primaryDisplay());
    initDisplayConfig();
    initDisplayIdentificationData();
}

Display::~Display()
{
    DLOGI("Display[%lld] %p disconnect", mHandle, this);
    mConnection->setPowerMode(HWC2_POWER_MODE_OFF);
    mConnection = DeviceConnection();
    mDeviceManager->disconnect(mHandle);
}

HWC2::Error Display::hotplugIn(int32_t id)
{
    mHandle = id;

    mLayerStack.clear();
    mConnection = mDeviceManager->createDeviceConnection(id);
    mConnection.setDisplayEventCallback(this);
    mConnection->skipFrameEnable(!primaryDisplay());

    DLOGI("Display[%lld] %p hotplug in", mHandle);
    return HWC2::Error::None;
}

HWC2::Error Display::hotplugOut(int32_t id)
{
    ALOG_ASSERT(id == mHandle);
    DLOGI("Display[%lld] %p hotplug out", mHandle, this);

    /*
     * Device had plugout, clean the layers and framebuffertarget!
     * Beause they'll all turn into dangling pointers after a while.
     */
    mLayerStack.clear();
    if (mContext != nullptr) {
        mContext->InputLayers.clear();
        mContext->FramebufferTarget = nullptr;
    }
    setClientTarget(nullptr, -1, HAL_DATASPACE_UNKNOWN, hwc_region_t{});

    mConnection->setPowerMode(HWC2_POWER_MODE_OFF);
    mConnection = DeviceConnection();
    mDeviceManager->disconnect(id);

    return HWC2::Error::None;
}

bool Display::isConnected() const {
    return mConnection.getDeviceHubReady();
}

bool Display::shouldDestroy() const {
    return mLayerStack.empty();
}

HWC2::Error Display::acceptDisplayChanges()
{
    for (auto& l : mLayerStack) {
        l.second->acceptCompositionChanged();
    }
  return HWC2::Error::None;
}

HWC2::Error Display::createLayer(hwc2_layer_t *layer)
{
    std::shared_ptr<Layer> l = std::make_shared<Layer>();
    mLayerStack.emplace(l->id(), l);
    *layer = l->id();
    return HWC2::Error::None;
}

HWC2::Error Display::destroyLayer(hwc2_layer_t layer)
{
    if (mLayerStack.find(layer) == mLayerStack.end()) {
        if (mConnection.getDeviceHubReady() == false) {
            return HWC2::Error::None;
        }
        DLOGE("Failed to destroy unknown layer (%llu)", layer);
        return HWC2::Error::BadLayer;
    }

    mLayerStack.erase(layer);
    return HWC2::Error::None;
}

HWC2::Error Display::getActiveConfig(hwc2_config_t *config)
{
    *config = mActiveConfig.configId;
    return HWC2::Error::None;
}

HWC2::Error Display::getChangedCompositionTypes(uint32_t *num_elements,
            hwc2_layer_t *layers,
            int32_t *types)
{
    uint32_t numberChanges= 0;
    for (auto& layer : mLayerStack){
        if (layer.second->compositionChanged()) {
            if (layers && numberChanges < *num_elements)
                layers[numberChanges] = layer.first;
            if (types && numberChanges < *num_elements)
                types[numberChanges] =
                    static_cast<int32_t>(layer.second->compositionFromValidated());
            numberChanges++;
        }
    }
    if (!layers && !types)
        *num_elements = numberChanges;

    return HWC2::Error::None;
}

HWC2::Error Display::getClientTargetSupport(uint32_t /* width */, uint32_t /* height */,
            int32_t /* format */, int32_t dataspace)
{
    if (dataspace != HAL_DATASPACE_UNKNOWN &&
            dataspace != HAL_DATASPACE_STANDARD_UNSPECIFIED)
        return HWC2::Error::Unsupported;
    return HWC2::Error::None;
}

HWC2::Error Display::getColorModes(uint32_t *num_modes, int32_t *modes)
{
    if (!modes)
        *num_modes = 1;
    else
        *modes = HAL_COLOR_MODE_NATIVE;

    return HWC2::Error::None;
}

HWC2::Error Display::getDisplayAttribute(
        hwc2_config_t id, int32_t attribute, int32_t *value)
{
    syncDisplayConfig();

    DeviceBase::Config* config = [&]() -> DeviceBase::Config* {
        for (int i = 0; i < mSupportedConfigs.size(); ++i) {
            if (mSupportedConfigs[i].configId == id) {
                return &mSupportedConfigs[i];
            }
        }
        if (mActiveConfig.configId == id)
            return &mActiveConfig;
        return nullptr;
    }();

    if (!config)
        return HWC2::Error::BadConfig;

    auto what = static_cast<HWC2::Attribute>(attribute);
    switch (what) {
      case HWC2::Attribute::Width:
        *value = config->width;
        break;
      case HWC2::Attribute::Height:
        *value = config->height;
        break;
      case HWC2::Attribute::VsyncPeriod:
        // in nanoseconds
        *value = config->vsyncPeriodNanos;
        break;
      case HWC2::Attribute::DpiX:
        *value = config->dpix;
        break;
      case HWC2::Attribute::DpiY:
        *value = config->dpiy;
        break;
      case HWC2::Attribute::ConfigGroup:
        *value = config->configGroup;
        break;
      default:
        *value = -1;
        return HWC2::Error::BadConfig;
    }
    return HWC2::Error::None;
}

HWC2::Error Display::getDisplayConfigs(uint32_t* num_configs, hwc2_config_t* configs)
{
    if (!configs) {
        *num_configs = std::max(1, (int)mSupportedConfigs.size());
        return HWC2::Error::None;
    }

    if (mSupportedConfigs.size() > 1) {
        uint32_t wrote = 0;
        for (int i = 0; i < mSupportedConfigs.size() && i < *num_configs; ++i) {
            configs[i] = mSupportedConfigs[i].configId;
            wrote++;
        }
        *num_configs = wrote;
    } else {
        configs[0] = mActiveConfig.configId;
        *num_configs = 1;
    }
    return HWC2::Error::None;
}

HWC2::Error Display::getDisplayName(uint32_t *size, char *name)
{
    std::ostringstream stream;
    stream << "display-" << mHandle;
    std::string str = stream.str();
    size_t length = str.length();
    if (!name) {
        *size = length;
        return HWC2::Error::None;
    }

    *size = std::min<uint32_t>(static_cast<uint32_t>(length - 1), *size);
    strncpy(name, str.c_str(), *size);
    return HWC2::Error::None;
}

HWC2::Error Display::getDisplayRequests(int32_t *display_requests,
            uint32_t *num_elements, hwc2_layer_t *layers,
            int32_t *layer_requests)
{
    // TODO:
    return HWC2::Error::None;
}

HWC2::Error Display::getDisplayType(int32_t *type)
{
    *type = static_cast<int32_t>(mType);
    return HWC2::Error::None;
}

HWC2::Error Display::getDozeSupport(int32_t *support)
{
    *support = 0;
    return HWC2::Error::None;
}

HWC2::Error Display::getHdrCapabilities(uint32_t *num_types, int32_t *types,
            float * /* max_luminance */,
            float * /* max_average_luminance */,
            float * /* min_luminance */) {
    if (!mActiveConfig.isSupportHdr) {
        DLOGW("%s: not hdr supported", __func__);
        *num_types = 0;
        return HWC2::Error::None;
    } else {
        if (types == nullptr) {
            *num_types = 3;
            return HWC2::Error::None;
        }
        types[0] = (int32_t)Hdr::HDR10;
        types[1] = (int32_t)Hdr::HLG;
        types[2] = (int32_t)Hdr::HDR10_PLUS;
        *num_types = 3;
        DLOGD("%s: support hdr10, hlg and hdr10p", __func__);
        return HWC2::Error::None;
    }
}

HWC2::Error Display::getReleaseFences(uint32_t *num_elements, hwc2_layer_t *layers,
            int32_t *fences)
{
    uint32_t num_layers = 0;
    for (auto& layer : mLayerStack) {
        if (layers && fences) {
            if (num_layers < *num_elements) {
                layers[num_layers] = layer.first;
                fences[num_layers] = layer.second->takeReleaseFence();
                if (mFenceUseless && fences[num_layers] > 0) {
                    close(fences[num_layers]);
                    fences[num_layers] = -1;
                }
            } else {
                DLOGW("%s: Overflow %d/%d", __func__, num_layers, *num_elements);
                return HWC2::Error::None;
            }
        }
        num_layers++;
    }
    *num_elements = num_layers;
    return HWC2::Error::None;
}

HWC2::Error Display::setActiveConfig(hwc2_config_t config)
{
    if (mConnection.getDeviceHubReady() == false) {
        return HWC2::Error::BadDisplay;
    }

    HWC2::Error ret = mConnection->setActiveConfig(config);
    if (ret == HWC2::Error::None) {
        mActiveConfig.configId = mConnection->getActiveConfig();
        mActiveConfig.refreshRate = mConnection->getRefreshRate();
    }

    return ret;
}

HWC2::Error Display::setActiveConfigWithConstraints(int32_t config, bool seamless,
        int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out)
{
    if (mConnection.getDeviceHubReady() == false) {
        return HWC2::Error::BadDisplay;
    }

    HWC2::Error ret =
            mConnection->setActiveConfigWithConstraints(config, seamless, desiredTimeNanos, out);
    if (ret == HWC2::Error::None) {
        mActiveConfig.configId = mConnection->getActiveConfig();
        mActiveConfig.refreshRate = mConnection->getRefreshRate();
    }

    return ret;
}

HWC2::Error Display::setClientTarget(buffer_handle_t target, int32_t acquire_fence,
            int32_t dataspace, hwc_region_t /* damage */)
{
    uniquefd fence(acquire_fence);
    mClientTarget->setBufferHandle(target);
    mClientTarget->setAcquireFence(fence.dup());
    mClientTarget->setLayerDataspace(dataspace);
    return HWC2::Error::None;
}

void Display::setupClientTarget()
{
    mClientTarget->setLayerBlendMode(HWC2_BLEND_MODE_PREMULTIPLIED);
    mClientTarget->setLayerCompositionType(HWC2_COMPOSITION_DEVICE);
    mClientTarget->setLayerPlaneAlpha(1.0f);
    mClientTarget->setLayerDisplayFrame(hwc_rect_t{0, 0, mActiveConfig.width, mActiveConfig.height});
    mClientTarget->setLayerSourceCrop(
            hwc_frect_t{
            0.0f,
            0.0f,
            static_cast<float>(mActiveConfig.width),
            static_cast<float>(mActiveConfig.height)});
    mClientTarget->setLayerZOrder(0xFF);
}

HWC2::Error Display::setColorMode(int32_t mode)
{
    if (mode < HAL_COLOR_MODE_NATIVE || mode > HAL_COLOR_MODE_DISPLAY_P3)
        return HWC2::Error::BadParameter;
    if (mode != HAL_COLOR_MODE_NATIVE && mode != HAL_COLOR_MODE_SRGB)
        return HWC2::Error::Unsupported;

    mColorMode = mode;
    return HWC2::Error::None;
}

HWC2::Error Display::setColorTransform(const float *matrix, int32_t hint)
{
    if (mConnection.getDeviceHubReady() == false)
        return HWC2::Error::None;

    mConnection->setColorTransform(matrix, hint);
    return HWC2::Error::None;
}

HWC2::Error Display::setOutputBuffer(buffer_handle_t buffer, int32_t release_fence)
{
    // TODO: Need virtual display support
    DLOGW("Unsupported function: %s", __func__);
    return HWC2::Error::Unsupported;
}

HWC2::Error Display::setPowerMode(int32_t mode)
{
    if (mode < HWC2_POWER_MODE_OFF || mode > HWC2_POWER_MODE_DOZE_SUSPEND)
        return HWC2::Error::BadParameter;

    if (mConnection.getDeviceHubReady() == false)
        return HWC2::Error::None;

    int error = mConnection->setPowerMode(mode);
    return static_cast<HWC2::Error>(error);
}

HWC2::Error Display::setVsyncEnabled(int32_t enabled)
{
    if (enabled && !primaryDisplay()) {
        DLOGW("Enable vsync on non primary display!");
        return HWC2::Error::None;
    }

    if (mConnection.getDeviceHubReady() == false)
        return HWC2::Error::None;

    mConnection->setVsyncEnabled(enabled == HWC2_VSYNC_ENABLE);
    return HWC2::Error::None;
}

HWC2::Error Display::validateDisplay(uint32_t *num_types, uint32_t *num_requests)
{
    DTRACE_FUNC();

    *num_types = 0;
    *num_requests = 0;
    mFenceUseless = false;
    mSkipPresent = false;

    if (mValidMode == ValidMode::BYPASS) {
        return HWC2::Error::None;
    }

    if (mConnection.getDeviceHubReady() == false)
        return HWC2::Error::None;

    mContext.reset(createComposition());
    for (auto& layer : mContext->InputLayers) {
        if (layer->compositionChanged())
            ++*num_types;
        if (layer->compositionFromSurfaceFlinger() > HWC2::Composition::Sideband)
            return HWC2::Error::Unsupported;
    }
    return *num_types ? HWC2::Error::HasChanges : HWC2::Error::None;
}

HWC2::Error Display::getRenderIntents(int32_t mode, uint32_t *outNumIntents,
        int32_t *outIntents)
{
    if (mode < HAL_COLOR_MODE_NATIVE || mode > HAL_COLOR_MODE_BT2100_HLG)
        return HWC2::Error::BadParameter;
    if (mode != HAL_COLOR_MODE_NATIVE)
        return HWC2::Error::Unsupported;

    if (!outIntents) {
        *outNumIntents = 1;
    } else {
        *outIntents = HAL_RENDER_INTENT_COLORIMETRIC;
    }
    return HWC2::Error::None;
}

HWC2::Error Display::setColorModeWithRenderIntent(int32_t mode, int32_t intent)
{
    if (mode < HAL_COLOR_MODE_NATIVE || mode > HAL_COLOR_MODE_BT2100_HLG)
        return HWC2::Error::BadParameter;
    if (intent < HAL_RENDER_INTENT_COLORIMETRIC || intent > HAL_RENDER_INTENT_TONE_MAP_ENHANCE)
        return HWC2::Error::BadParameter;
    if (mode != HAL_COLOR_MODE_NATIVE || intent != HAL_RENDER_INTENT_COLORIMETRIC)
        return HWC2::Error::Unsupported;
    return HWC2::Error::None;
}

HWC2::Error Display::presentDisplay(int32_t *retire_fence)
{
    DTRACE_FUNC();

    *retire_fence = -1;
    if (mSkipPresent) {
        setFenceUseless();
        goto OUT;
    }
    if (!mContext) {
        DLOGW("presentDisplay: not validateDisplay yet");
        return HWC2::Error::BadParameter;
    }

    if (mConnection.getDeviceHubReady() == false) {
        return HWC2::Error::None;
    }

    if (mExpectedPresentTimestamp > 0) {
        nsecs_t current = systemTime(SYSTEM_TIME_MONOTONIC);
        nsecs_t period = 1000 * 1000 * 1000 / mActiveConfig.refreshRate;
        if (current + period / 2 < mExpectedPresentTimestamp) {
            std::this_thread::sleep_for(
                    std::chrono::nanoseconds(mExpectedPresentTimestamp - current - period / 2));
        }
        mExpectedPresentTimestamp = 0;
    }

    commitFrame();
    dumpInputBuffer();

    if (mConnection->supportExplicitFence()) {
        // for drm/kms display framework
        *retire_fence = mContext->RetireFence.release();
    } else {
        // The retire fence returned here is for the last frame,
        // So return it and promote the next retire fence
        *retire_fence = mRetireFence.release();
        mRetireFence = std::move(mContext->RetireFence);
    }

    ++mFrameNumber;
OUT:
    if (mFenceUseless && *retire_fence > 0) {
        close(*retire_fence);
        *retire_fence = -1;
    }
    return HWC2::Error::None;
}

CompositionContext* Display::createComposition()
{
    DTRACE_FUNC();

    CompositionContext* ctx = new CompositionContext();
    if (ctx == nullptr) {
        DLOGE("Failed to allocate CompositionContext!");
        return nullptr;
    }

    if (mValidMode == ValidMode::WRITEBACK) {
        ctx->InputLayers.insert(mWriteBackLyr);
    } else {
        // Insert visible layers and sort it by zorder
        for (auto& item : mLayerStack)
            ctx->InputLayers.insert(item.second);
    }
    setupClientTarget();
    ctx->FramebufferTarget = mClientTarget;
    ctx->Viewport = mViewport;

    // Check whether downstream display device needs to be update/swap
    if (mDeviceManager->onPerValidateDisplay(mHandle)) {
        /*
         * underlay display device had changed, reset the fence!
         *  1. reset the retire fence
         *  2. reset release fence of every layer
         */
        mRetireFence = std::move(uniquefd(-1));
        for (auto& item : mLayerStack) item.second->invalidReleaseFence();
    }

    // setup layer composition type
    mConnection->prepare(ctx);

    return ctx;
}

void Display::commitFrame()
{
    DTRACE_FUNC();

    // commit to hardware
    mConnection->commit(mContext.get());
}

void Display::dumpInputBuffer()
{
    if (!primaryDisplay()) {
        // only support dump primary display's input buffer
        return;
    }

    int zorder = 0;
    for (auto& layer : mContext->InputLayers) {
        if (DumpBufferRequest::get().requestDump(DumpBufferRequest::eInputBuffer, 1 << zorder)) {
            private_handle_t* handle = (private_handle_t *)layer->bufferHandle();
            if (handle == nullptr)
                continue;

            char path[128] = {0};
            sprintf(path, "/data/dump_%s_%d(%d)x%d_z%d_%d.dat",
                    getHalPixelFormatString(handle->format),
                    handle->width,
                    sunxi::getAllocWidth(handle),
                    handle->height,
                    zorder,
                    mFrameNumber);
            sync_wait(layer->acquireFence(), 1000);
            dumpBuffer(layer->bufferHandle(), path);
            DLOGD("dump input buffer: %s", path);
        }
        zorder++;
    }

    if (DumpBufferRequest::get().requestDump(DumpBufferRequest::eInputBuffer, 1 << 30)) {
        private_handle_t* handle = (private_handle_t *)mContext->FramebufferTarget->bufferHandle();
        if (handle == nullptr)
            return;

        char path[128] = {0};
        sprintf(path, "/data/dump_%s_%d(%d)x%d_client_target_%d.dat",
                    getHalPixelFormatString(handle->format),
                    handle->width,
                    sunxi::getAllocWidth(handle),
                    sunxi::getAllocHeight(handle),
                    mFrameNumber);
        sync_wait(mContext->FramebufferTarget->acquireFence(), 1000);
        dumpBuffer(mContext->FramebufferTarget->bufferHandle(), path);
        DLOGD("dump input buffer: %s", path);
    }

}

void Display::setEventHandler(EventHandler* handler)
{
    if (handler == nullptr) {
        DLOGE("Rejected attempt to clear handler");
        return;
    }
    mEventHandler = handler;
}

void Display::onVsync(int64_t timestamp)
{
    if (mEventHandler == nullptr) {
        DLOGW("vsyncHook: mEventHandler is nullptr");
        return;
    }
    mEventHandler->onVSyncReceived(mHandle, timestamp);
}

void Display::requestRefresh()
{
    if (mEventHandler == nullptr) {
        DLOGW("refreshHook: mEventHandler is nullptr");
        return;
    }
    mEventHandler->onRefreshReceived(mHandle);
}

void Display::initDisplayConfig()
{
    if (mConnection.getDeviceHubReady() == false)
        return;
    const DeviceBase::Config& defaultConfig = mConnection->getDefaultConfig();
    mActiveConfig = defaultConfig;
    mViewport = Rect(mActiveConfig.width, mActiveConfig.height);

    // retrieve legacy display configs, for VRR display.
    mConnection->getLegacyDisplayConfigs(&mSupportedConfigs);

    if (primaryDisplay()) {
        char value[64] = {0};
        snprintf(value, sizeof(value), "%d", mActiveConfig.refreshRate);
        property_set("vendor.display.fps", value);
    }
}

void Display::syncDisplayConfig()
{
    if (mConnection.getDeviceHubReady() == false)
        return;
    // TODO: add multi configs supported
    // We just sync the refreshRate here
    int oldRefreshRate = mActiveConfig.refreshRate;
    mActiveConfig.refreshRate = mConnection->getRefreshRate();
    if (primaryDisplay() && (oldRefreshRate != mActiveConfig.refreshRate)) {
        char value[64];
        snprintf(value, sizeof(value), "%d", mActiveConfig.refreshRate);
        property_set("vendor.display.fps", value);
    }
}

void Display::dump(std::string& out)
{
    out += StringPrintf(" Display[%" PRIu64 "] %dx%d DPI=%d",
            mHandle, mActiveConfig.width, mActiveConfig.height, mActiveConfig.dpix);
    out += StringPrintf(" FrameNumber=%d", mFrameNumber);
    out += StringPrintf(" LayerCount=%zu\n", mLayerStack.size());
    std::string devinfo;
    if (mConnection.getDeviceHubReady() == false)
        return;
    mConnection->dump(devinfo);
    out += StringPrintf("   DeviceInfo:\n") + devinfo;
}

void Display::initDisplayIdentificationData()
{
    static constexpr const std::array<uint8_t, 128> kEdid0 = {
        0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x1c, 0xec, 0x01, 0x00,
        0x01, 0x00, 0x00, 0x00, 0x1b, 0x10, 0x01, 0x03, 0x80, 0x50, 0x2d, 0x78,
        0x0a, 0x0d, 0xc9, 0xa0, 0x57, 0x47, 0x98, 0x27, 0x12, 0x48, 0x4c, 0x00,
        0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
        0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x3a, 0x80, 0x18, 0x71, 0x38,
        0x2d, 0x40, 0x58, 0x2c, 0x45, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xfc, 0x00, 0x48, 0x57, 0x43, 0x2D, 0x64, 0x69, 0x73,
        0x70, 0x6c, 0x61, 0x79, 0x2D, 0x30, 0x00, 0x4b};

    mEdid.insert(mEdid.end(), kEdid0.begin(), kEdid0.end());
    const uint32_t size = mEdid.size();

    // Year of manufacture
    mEdid[17] = 2023 - 1990;

    // Update the name to HWC-display-<ID>
    mEdid[size - 3] = '0' + mHandle;

    // Update the checksum byte
    uint8_t checksum = -(uint8_t)std::accumulate(
            mEdid.data(), mEdid.data() + size - 1, static_cast<uint8_t>(0));
    mEdid[size - 1] = checksum;
}

const std::vector<uint8_t>* Display::getDisplayIdentificationData()
{
    return &mEdid;
}

HWC2::Error Display::getDisplayConfigurations(std::vector<DisplayConfig>* out)
{
    mConnection->getDisplayConfigurations(&mConfigs);
    out->assign(mConfigs.begin(), mConfigs.end());

    return HWC2::Error::None;
}

int32_t Display::getVsyncPeriod()
{
    DisplayConfig config;
    if (mConnection->getCurrentDisplayConfiguration(&config) == 0) {
        return config.mVsyncPeriodNanos;
    }

    // default VsyncPeriod in nanoseconds
    return 1000 * 1000 * 1000 / 60;
}

} // namespace sunxi


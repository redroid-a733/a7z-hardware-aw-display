/*
 * Copyright (C) 2023  Allwinnertech
 * Author: yajianz <yajianz@allwinnertech.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <android-base/stringprintf.h>
#include <cutils/properties.h>
#include <algorithm>

#include "ConfigManager.h"
#include "Debug.h"
#include "drmDeviceFactory.h"
#include "drmDisplay.h"
#include "fakeDisplay.h"
#include "drmHelper.h"
#include "drmHwcProxy.h"
#include "drmPipeline.h"
#include "displayconfig-service.h"
#include "utils/Errors.h"
#ifdef HWC_DISPPARAM_SUPPORTED
#include "displayParameter.h"
#endif

#ifdef HWC_POWER_CLIENT_SUPPORTED
#include <AwPowerAidlClient.h>
using com::softwinner::power::AwPowerAidlClient;
#endif

namespace sunxi {

DrmDeviceFactory::DrmDeviceFactory()
    : mConnectedDisplays(),
      mListener(nullptr)
{ }

DrmDeviceFactory::~DrmDeviceFactory()
{
    mConnectedDisplays.clear();
    mListener = nullptr;

    if (mDrmEventThread)
        mDrmEventThread->stop();
}

int32_t DrmDeviceFactory::publicVendorService()
{
    // public vendor hidl service
    mComposerProxy = std::make_unique<DrmHwcProxy>(*this);
    DrmConfigService::getService()->setComposer(mComposerProxy.get());
    android::status_t ret = DrmConfigService::getService()->publish();
    if (ret != android::NO_ERROR) {
        DLOGE("DrmConfigService register return failed: ret=%d(%s)", ret,
                android::statusToString(ret).c_str());
    }

    DLOGI("public IDisplayConfig service ret=%d.", ret);
    return ret;
}

class HotplugEventListener : public DrmEventHandler {
public:
    HotplugEventListener(DrmDeviceFactory& factory) : mFactory(factory) {}
    void handleEvent(uint64_t timestamp_us) override { mFactory.onHotplug(timestamp_us); }

private:
    DrmDeviceFactory& mFactory;
};

int DrmDeviceFactory::bringupDevices()
{
    mMaster = DrmClient::create("sunxi-drm");

    if (mMaster == nullptr) {
        DLOGE("DrmClient init failed!");
        return -1;
    }

    // init hotplug event thread
    mEventListener = std::make_unique<HotplugEventListener>(*this);
    mDrmEventThread = std::make_unique<DrmEventThread>(*(mMaster.get()));

    mDrmEventThread->init();
    mDrmEventThread->registerHotplugHandler(mEventListener.get());

    return 0;
}

void DrmDeviceFactory::onHotplug(uint64_t timestamp_us)
{
    DLOGI("timestamp_us=%" PRIu64, timestamp_us);
    scheduleDisplayUpdate();
}

std::shared_ptr<DrmDisplay> DrmDeviceFactory::createDisplay(std::shared_ptr<DrmPipeline>& pipeline)
{
    int dpix, dpiy;

    if (pipeline->initBootstrpMode() != android::OK) {
        DLOGE("bootstrap mode init failed !");
        return nullptr;
    }

    DrmPipeline::Info info = pipeline->getPipelineInfo();

    if (pipeline->connector()->internal()) {
        dpix = info.physicalWidth ? (info.width * 25.4) / info.physicalWidth * 1000 : 240 * 1000;
        dpiy = info.physicalHeight ? (info.height * 25.4) / info.physicalHeight * 1000 : 230 * 1000;
    } else {
        dpix = 240 * 1000;
        dpiy = 230 * 1000;
    }

    DeviceBase::Config config = {
            .name = std::string("default-config"),
            .configId = 0,
            .width = static_cast<int>(info.width),
            .height = static_cast<int>(info.height),
            .dpix = static_cast<int>(dpix),
            .dpiy = static_cast<int>(dpiy),
            .vsyncPeriodNanos = static_cast<int>(1000000000ULL / info.refreshRate),
            .refreshRate = static_cast<int>(info.refreshRate),
    };

    // override framebuffer size by user config property
    std::optional<Rect> rect =
        ConfigManager::getInstance().getFramebufferSize(drmConnectorName(info.connectorType), info.width, info.height);
    if (rect) {
        config.width = rect->width();
        config.height = rect->height();
    }

    std::string name = std::string("CRTC.") + std::to_string(info.crtcId);
    std::shared_ptr<DrmDisplay> display = std::make_shared<DrmDisplay>(name, pipeline, config);

    /* init physical output size and refreshRate */
    display->setOutput(info.width, info.height, info.refreshRate);
    display->setMargin(100, 100, 100, 100);

    /*
     * Aim at hotplug cable, should not enable indemidiatly before we tap
     * "mirror" button to set Display Power Mode to active and show layer,
     * otherwise might cause such sence: audio output play already without
     * video output before we tap "mirror" button.
     *
     * TODO: HDMI might also need to do it later.
     */
    if (strcmp(drmConnectorName(info.connectorType), "DP") == 0) {
        DLOGD("display %p %s bind with %s, skip setActive", display.get(), display->name(), drmConnectorName(info.connectorType));
    } else  {
        display->setActive(true);
    }


    if (pipeline->connector()->internal())
        display->setForceClientCompositionOnFreezed(true);

    return display;
}

std::shared_ptr<FakeDisplay> DrmDeviceFactory::createFakeDisplay(void)
{
    DeviceBase::Config config = {
            .name = std::string("default-config"),
            .configId = 0,
            .width = static_cast<int>(1920),
            .height = static_cast<int>(1080),
            .dpix = 240 * 1000,
            .dpiy = 230 * 1000,
            .vsyncPeriodNanos = static_cast<int>(1000000000ULL / 60),
            .refreshRate = static_cast<int>(60),
    };

    std::string name = std::string("FAKE_DISPLAY");
    std::shared_ptr<FakeDisplay> display = std::make_shared<FakeDisplay>(name, config);

    /* init physical output size and refreshRate */
    display->setOutput(1920, 1080, 60);

    return display;
}

void DrmDeviceFactory::updateDisplays()
{
    std::unique_lock<std::mutex> lock(mDeviceMutex);

    std::vector<std::shared_ptr<DrmPipeline>> pipelines = mMaster->getPipelines();

    // sort pipeline by connector's priority
    std::sort(pipelines.begin(), pipelines.end(), [](const auto& it1, const auto& it2) {
        const DrmPipeline* p1 = it1.get();
        const DrmPipeline* p2 = it2.get();
        return p1->connector()->priority() > p2->connector()->priority();
    });

    /* HWC_DISPLAY_PRIMARY is 0 */
    int displayId = 0;
    std::vector<ConnectedInfo> displayList;
    std::unordered_map<int32_t, std::shared_ptr<DrmDisplay>> oldConnectedDisplays;
    oldConnectedDisplays.swap(mConnectedDisplays);

    // lambda function to find target display
    auto findDisplay = [&](int displayId) {
        std::shared_ptr<DrmDisplay> display = nullptr;
        if (oldConnectedDisplays[displayId]) {
            display = oldConnectedDisplays[displayId];
            oldConnectedDisplays.erase(displayId);
        }
        return display;
    };

    // collect all connected display
    for (int i = 0; i < pipelines.size() && displayList.size() < MaxDisplayCount; i++) {
        std::shared_ptr<DrmPipeline> p = pipelines[i];
        if (p->connector()->connection() != DRM_MODE_CONNECTED)
            continue;

        std::shared_ptr<DrmDisplay> display = findDisplay(displayId);
        if (display) {
            display->setPipeline(p);
        } else {
            /* create new display for hotplug device */
            display = createDisplay(p);
            if (!display) {
                DLOGE("failed to create new display !");
                continue;
            }
        }

        mConnectedDisplays.emplace(displayId, display);

        ConnectedInfo c{displayId, 1, display, -1};
        displayList.push_back(c);
        DLOGD("display.%d %p %s", displayId, display.get(), display->name());
        displayId += 1;
    }

    // remove disconnect displays
    for (auto& entry : oldConnectedDisplays) {
        int32_t id = entry.first;
        std::shared_ptr<DrmDisplay> display = entry.second;
        if (mConnectedDisplays.count(id) == 0) {
            ConnectedInfo c{id, 0, display, -1};
            displayList.push_back(c);
        }
    }

    DLOGD("updateDisplays:");
    for (auto& cinfo : displayList) {
        DLOGD("  [%d] connected=%d %p %s", cinfo.displayId, cinfo.connected, cinfo.device.get(),
              cinfo.device->name());
    }

    /* callback without mDeviceMutex */
    lock.unlock();
    if (mListener)
        mListener->onDeviceChanged(displayList);
}

int DrmDeviceFactory::updateDisplays2()
{
    DLOGD("-- updateDisplays2 BEGIN --");

    std::unique_lock<std::mutex> lock(mDeviceMutex);

    // retrieve connect status form driver,
    // apply a simple debounce here!
    int timeout = 0;
    uint32_t legacy = 0, current = 0;
    do {
        usleep(100 * 1000);
        legacy = current; // cache the current connection state for next detect loop
        current = 0;      // reset it, and retrieve the state from connector
        mMaster->traverseConnectors([&](DrmConnector* connector) {
            if (connector) {
                connector->retrieveConnectionFromDriver(mMaster->fd());
                current = (current << 4) | connector->connection();
            }
        });
    } while (current != legacy && timeout++ < 4);

    if (current != legacy) {
        DLOGW("The hotplug state is unstable, skip hotplug process!");
        return 0;
    }

    mMaster->updatePipelines();

    std::vector<DrmClient::PipelineMapping> mapping;
    mMaster->remapPipelines(mapping);

    // check if we should plug out current external display first.
    // we only plug out when the connector had changed, which means the framebuffer size need to be
    // changed.
    int32_t maxDisplayId = mConnectedDisplays.size();
    for (int i = 1; i < maxDisplayId; i++) {
        if (mConnectedDisplays.count(i)) {
            std::shared_ptr<DrmDisplay> display = mConnectedDisplays[i];
            const DrmPipeline& pipeline = display->pipeline();
            // we only plug out when the connector had changed, which means the framebuffer size
            // need to be changed.
            if ((i >= mapping.size()) || pipeline.varyFrom(nullptr, mapping[i].connector)) {
                DLOGI("Plug out display.%d, connector changed!", i);
                mConnectedDisplays.erase(i);
                mDeviceManager->plugoutDisplay(i);
            }
        }
    }

    // handle connected displays
    std::unordered_map<int32_t, std::shared_ptr<DrmDisplay>> newDisplays;
    std::vector<ConnectedInfo> displayList;
    for (int i = 0; i < mapping.size(); i++) {
        DrmClient::PipelineMapping& map = mapping[i];
        if (mConnectedDisplays.count(i)) {
            std::shared_ptr<DrmDisplay> display = mConnectedDisplays[i];
            const DrmPipeline& pipeline = display->pipeline();
            if (pipeline.varyFrom(map.crtc, map.connector)) {
                std::shared_ptr<DrmPipeline> newpipeline = mMaster->getOrCreatePipeline(map.crtc, map.connector);
                display->setActive(false);
                display = createDisplay(newpipeline);
                mConnectedDisplays.erase(i);
            }
            newDisplays.emplace(i, display);
            ConnectedInfo c{i, 1, display, -1};
            displayList.push_back(c);
        } else {
            /* create display for new plugin device */
            std::shared_ptr<DrmPipeline> newpipeline = mMaster->getOrCreatePipeline(map.crtc, map.connector);
            std::shared_ptr<DrmDisplay> display = createDisplay(newpipeline);
            if (!display) {
                DLOGE("failed to create new display !");
                continue;
            }
            newDisplays.emplace(i, display);
            ConnectedInfo c{i, 1, display, -1};
            displayList.push_back(c);
        }
    }

#ifdef HWC_POWER_CLIENT_SUPPORTED
    if (mapping.size() >= 2) {
        DLOGD("double display, set dfs to performance\n");
        AwPowerAidlClient::setExtensionBoost("double_display_output", 0);
    } else {
        AwPowerAidlClient::setExtensionBoost("double_display_output", -1);
    }
#endif

    if (!mapping.size()) {
        /* turn off the primary display to reduce power consumption. */
        while (mConnectedDisplays.size()) {
            std::shared_ptr<DrmDisplay> display = mConnectedDisplays[0];
            display->setActive(false);
            mConnectedDisplays.erase(0);
        }

        /* if there is no connector as the primary display, a fake display is used. */
        if (!mFakeDisplay) {
            mFakeDisplay = createFakeDisplay();
            if (!mFakeDisplay) {
                DLOGE("failed to create new fake display !");
                return -ENOMEM;
            }
        }
        ConnectedInfo c{0, 1, mFakeDisplay, -1};
        displayList.push_back(c);
    }

    mConnectedDisplays.swap(newDisplays);

    lock.unlock();
    mDeviceManager->deviceChangedEventProcess(displayList);

#ifdef HWC_DISPPARAM_SUPPORTED
    struct Screen screen;
    for (int i = 0; i < MAX_SCREEN_PARAMS; i++) {
        if (sunxi::displayParameter::getMutableInstance().readScreen(i, &screen) ||
            !screen.connectorType)
            continue;

        sunxi::displayParameter::getMutableInstance().writeScreenParameter(
            screen.connectorType, screen.connectorId,
            [&](sunxi::ScreenParameter& screenParam){
                screenParam.enable = 0;
            });
    }

    int i = 0;
    for (auto map = mapping.begin(); map != mapping.end(); ++map) {
        if (!mDynamicLogo.count(i)) {
            /* load logo name during initialization */
            sunxi::ScreenParameter screenParam;
            sunxi::displayParameter::getMutableInstance().readScreenParameter(
                    map->connector->type(), map->connector->hwId(), &screenParam);
            mDynamicLogo.emplace(i, std::string((const char *)screenParam.connector.logo));
        }

        sunxi::displayParameter::getMutableInstance().writeScreenParameter(
            map->connector->type(), map->connector->hwId(),
            [&](sunxi::ScreenParameter& screenParam){
                std::string str;
                screenParam.enable              = 1;
                screenParam.connector.de_id     = map->crtc->getIndexInResourcesArray();
                screenParam.connector.priority  = map->connector->priority();
                screenParam.connector.best_crtc = map->connector->bestCrtc();
                memset(screenParam.connector.logo, 0, sizeof(screenParam.connector.logo));
                std::copy(mDynamicLogo[i].begin(),
                          mDynamicLogo[i].begin() + sizeof(screenParam.connector.logo) - 1,
                          screenParam.connector.logo);
                memset(screenParam.connector.dtsNodePath, 0, sizeof(screenParam.connector.dtsNodePath));
                if (!map->connector->node_path(&str)) {
                    std::copy(str.begin(), str.begin() + strlen(str.c_str()), screenParam.connector.dtsNodePath);
                    DLOGI("node_path len %d , %s", strlen(str.c_str()), str.c_str());
                } else {
                    DLOGI("get node_path err");
                }
            });

        i++;
    }
#endif

    DLOGD("-- updateDisplays2 END --");

    return 0;
}

std::future<int> DrmDeviceFactory::scheduleDisplayUpdate()
{
    ThreadTask_t task([&]() { return updateDisplays2(); });

    auto future = task.get_future();
    mDeviceManager->postTask(std::move(task));

    return future;
}

void DrmDeviceFactory::scanConnectedDevice()
{
    // bringup drm crtc/connector/planes.
    if (bringupDevices() != 0)
        return;

    scheduleDisplayUpdate();
}

void DrmDeviceFactory::registerDeviceChangedListener(DeviceChangedListener* listener)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    mListener = listener;
}

std::shared_ptr<DrmDisplay> DrmDeviceFactory::getDisplayByLogicalIdLocked(int displayId)
{
    std::shared_ptr<DrmDisplay> display = nullptr;
    if (mConnectedDisplays.count(displayId))
        display = mConnectedDisplays[displayId];

    return display;
}

std::shared_ptr<DeviceBase> DrmDeviceFactory::getPrimaryDevice()
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    return getDisplayByLogicalIdLocked(HWC_DISPLAY_PRIMARY);
}

int DrmDeviceFactory::freezeOuput(int displayId, bool enabled)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->freezeOuput(enabled);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::autoswitchComposition(int displayId, bool enabled)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setForceClientCompositionOnFreezed(enabled);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setCompositionStrategy(int displayId, int strategy)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setCompositionStrategy(strategy);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::hotplugEventInject(int displayId, int connected)
{
    if (displayId == HWC_DISPLAY_PRIMARY) {
        DLOGW("not support inject hotplug even for primary display!");
        return -EINVAL;
    }

    if (connected == 0) {
        std::lock_guard<std::mutex> lock(mDeviceMutex);
        mConnectedDisplays.erase(displayId);
        mDeviceManager->plugoutDisplay(displayId);
    } else {
        std::future<int> result = scheduleDisplayUpdate();
        return result.get();
    }

    return 0;
}

int DrmDeviceFactory::refreshEventInject()
{
    std::future<int> result = scheduleDisplayUpdate();
    return result.get();
}

// NOTE: !!! call from HIDL vbinder thread !!!
void DrmDeviceFactory::traverseDevices(const DrmDeviceFactory::DeviceVisitor& vistor)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);

    for (auto& item : mConnectedDisplays) {
        DrmDisplay* display = item.second.get();
        vistor(item.first, display);
    }
}

// TODO
int DrmDeviceFactory::updateConnectedDevices(std::vector<DeviceInfo *>& devices) { return 0; }
int DrmDeviceFactory::blankDevice(int display, bool enabled) { return 0; }
int DrmDeviceFactory::setDeviceOutputInfo(int display, int xres, int yres, int refreshRate) { return 0; }

int DrmDeviceFactory::setDeviceOutputMargin(int displayId, int l, int r, int t, int b)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setMargin(l, r, t, b);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::getDeviceOutputMargin(int displayId, int *l, int *r, int *t, int *b)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->getMargin(l, r, t, b);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setDataSpace(int display, int dataspace) { return 0; }
int DrmDeviceFactory::setDisplaydCb(void*) { return 0; }
int DrmDeviceFactory::set3DMode(int display, int mode) { return 0; }
int DrmDeviceFactory::setDeviceLayerMode(int display, int mode) { return 0; }
int DrmDeviceFactory::getPowerMode(int display) { return 0; }

int DrmDeviceFactory::setMode(int displayId, uint32_t modeBlobId, const drmModeModeInfoPtr)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        // check if the request mode in the supported mode list
        std::vector<DrmMode> supportedModes = display->pipeline().connector()->getSupportedModes();
        auto it = std::find_if(supportedModes.begin(), supportedModes.end(),
                [&](const DrmMode& m) { return m.getBlobId() == modeBlobId; });

        if (it != supportedModes.end()) {
            std::unique_ptr<DrmMode> modptr = std::make_unique<DrmMode>(*it);
            display->setMode(modptr);
            return 0;
        }

        DLOGW("Can't find request mode %d in mode list", modeBlobId);
        return -EINVAL;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setPixelFormat(int displayId, int pixelFormat)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        // check if the request pixel format in the supported mode list
        int pixelFormats = display->pipeline().connector()->getSupportedPixelFormats();

        if (pixelFormats & pixelFormat) {
            display->setPixelFormat(pixelFormat);
            return 0;
        }

        DLOGW("Can't find pixelFormat %d in supportedPixelFormats %d", pixelFormat, pixelFormats);
        return -EINVAL;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setDynamicRange(int displayId, int dynamicRange)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        // check if the request dynamic range in the supported mode list
        int dynamicRangeSupported = display->pipeline().connector()->getSupportedDynamicRange();

        if (dynamicRange & dynamicRangeSupported) {
            display->setDynamicRange(dynamicRange);
            return 0;
        }

        DLOGW("Can't find dynamicRange %d in supportedDynamicRange %d",
              dynamicRange, dynamicRangeSupported);
        return -EINVAL;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setEnhanceDemo(int display, bool enable)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> disp = getDisplayByLogicalIdLocked(display);

    if (disp != nullptr) {
        disp->setEnhanceDemo(enable);
        return 0;
    }

    DLOGW("Can't find display %d", display);
    return -ENODEV;
}

int DrmDeviceFactory::setColorEnhance(int displayId, ColorEnhance& enhance)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        sunxi::ColorEnhance v = {
                enhance.brightness, enhance.saturation, enhance.contrast, enhance.hue};
        display->setColorEnhance(v);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setGammaLut(int displayId, drm_color_lut* lut, int size)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setGammaLut(lut, size);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setWhitePoint(int displayId, hwc_color_t whitepoint)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setWhitePoint(whitepoint);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setSmartBacklight(int displayId, bool enable)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setSmartBacklight(enable);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::setSmartBacklightDemo(int displayId, bool enable)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        display->setSmartBacklightDemo(enable);
        return 0;
    }

    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::writeback(int displayId, buffer_handle_t outbuf, int* fence)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr && mMaster->getWriteback()) {
        return mMaster->getWriteback()->writeback(display.get(), outbuf, fence);
    }
    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

int DrmDeviceFactory::getConnectorPriority(std::vector<DrmHwcProxy::DrmPriorityInfo>& info)
{
    mMaster->traverseConnectors([&](DrmConnector* connector) {
        if (connector) {
            DrmHwcProxy::DrmPriorityInfo tmp;
            tmp.connectorType = connector->type();
            tmp.connectorId   = connector->hwId();
            tmp.priority      = connector->priority();
            info.push_back(tmp);
        }
    });
    return 0;
}

int DrmDeviceFactory::setConnectorPriority(const std::vector<DrmHwcProxy::DrmPriorityInfo>& info)
{
    for (auto it = info.begin(); it != info.end(); ++it) {
        mMaster->traverseConnectors([&](DrmConnector* connector) {
            if (connector && it->connectorType == connector->type() &&
                it->connectorId == connector->hwId()) {
                connector->setPriority(it->priority);
            }
        });
    }
    return 0;
}

std::string DrmDeviceFactory::getDynamicLogoName(int display)
{
    return mDynamicLogo.count(display) ? mDynamicLogo[display] : std::string();
};

int DrmDeviceFactory::setDynamicLogoName(int display, const std::string& logo)
{
    mDynamicLogo[display] = logo;
    return 0;
};

using android::base::StringPrintf;
void DrmDeviceFactory::dump(std::string& out)
{
    std::string str;
    std::unique_lock<std::mutex> lock(mDeviceMutex);

    str += StringPrintf("Connected displays:\n");
    if (!mConnectedDisplays.size()) {
            str += StringPrintf("  FakeDisplay %p\n", mFakeDisplay.get());
    } else {
        for (const auto& item : mConnectedDisplays) {
            str += StringPrintf("  Display[%d] %p\n", item.first, item.second.get());
        }
    }
    out += str;

    mMaster->dump(out);
}

// require by HWComposer.cpp
std::shared_ptr<IDeviceFactory> createDeviceFactory() {
    DLOGI("IDeviceFactory from %s", __FILE__);
    return std::make_shared<DrmDeviceFactory>();
}

} // namespace sunxi


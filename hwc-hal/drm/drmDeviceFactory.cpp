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
#include "drmHelper.h"
#include "drmHwcProxy.h"
#include "drmPipeline.h"
#include "drmconfig-service.h"
#include "utils/Errors.h"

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
    std::unique_lock<std::mutex> lock(mDeviceMutex);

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

    mDisplayPipelines = mMaster->getAvailablePipelines();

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
    mMaster->updatePipelines();
    updateDisplays();
}

std::shared_ptr<DrmDisplay> DrmDeviceFactory::createDisplay(DrmPipeline* pipeline)
{
    if (pipeline->initBootstrpMode() != android::OK) {
        DLOGE("bootstrap mode init failed !");
        return nullptr;
    }

    DrmPipeline::Info info = pipeline->getPipelineInfo();
    DeviceBase::Config config = {
            .name = std::string("default-config"),
            .configId = 0,
            .width = static_cast<int>(info.width),
            .height = static_cast<int>(info.height),
            .dpix = 240 * 1000,
            .dpiy = 230 * 1000,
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
    display->setActive(true);

    if (pipeline->connector()->internal())
        display->setForceClientCompositionOnFreezed(true);

    return display;
}

void DrmDeviceFactory::updateDisplays()
{
    std::unique_lock<std::mutex> lock(mDeviceMutex);

    std::vector<DrmPipeline*> pipelines = mMaster->getPipelines();

    // sort pipeline by connector's priority
    std::sort(pipelines.begin(), pipelines.end(), [](auto it1, auto it2) {
        const DrmPipeline* p1 = it1;
        const DrmPipeline* p2 = it2;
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
        DrmPipeline* p = pipelines[i];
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

void DrmDeviceFactory::scanConnectedDevice()
{
    // bringup drm crtc/connector/planes.
    if (bringupDevices() != 0)
        return;

    updateDisplays();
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
int DrmDeviceFactory::setDeviceOutputMargin(int display, int l, int r, int t, int b) { return 0; }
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

int DrmDeviceFactory::writeback(int displayId, buffer_handle_t outbuf, int* fence)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DrmDisplay> display = getDisplayByLogicalIdLocked(displayId);

    if (display != nullptr) {
        return mMaster->getWriteback()->writeback(display.get(), outbuf, fence);
    }
    DLOGW("Can't find display %d", displayId);
    return -ENODEV;
}

using android::base::StringPrintf;
void DrmDeviceFactory::dump(std::string& out)
{
    std::string str;
    std::unique_lock<std::mutex> lock(mDeviceMutex);

    str += StringPrintf("Connected displays:\n");
    for (const auto& item : mConnectedDisplays) {
        str += StringPrintf("  Display[%d] %p\n", item.first, item.second.get());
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


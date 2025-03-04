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

#ifndef _SUNXI_DRM_DEVICE_FACTORY_H_
#define _SUNXI_DRM_DEVICE_FACTORY_H_

#include "DeviceManager.h"
#include "drmClient.h"
#include "drmEventThread.h"
#include "vendorservice/general/IVendorInterface.h"
#include "drmHwcProxy.h"

namespace sunxi {

class DrmDisplay;
class FakeDisplay;
class HotplugEventListener;

class DrmDeviceFactory: public IDeviceFactory, public IVendorInterface {
public:
    DrmDeviceFactory();
   ~DrmDeviceFactory();

    void scanConnectedDevice() override;
    void registerDeviceChangedListener(DeviceChangedListener* listener) override;
    std::shared_ptr<DeviceBase> getPrimaryDevice() override;
    int freezeOuput(int display, bool enabled) override;
    int autoswitchComposition(int display, bool enabled) override;
    int setCompositionStrategy(int display, int strategy) override;
    int getPowerMode(int display) override;
    int getHwIdx(int logicId) override { return -1; }

    int updateConnectedDevices(std::vector<DeviceInfo *>& devices) override;
    int blankDevice(int display, bool enabled) override;
    int setDeviceOutputInfo(int display, int xres, int yres, int refreshRate) override;
    int setDeviceOutputMargin(int displayId, int l, int r, int t, int b) override;
    int getDeviceOutputMargin(int displayId, int *l, int *r, int *t, int *b);
    int setDataSpace(int displayId, int dataspace) override;
    int setDisplaydCb(void*) override;
    int set3DMode(int display, int mode) override;
    int setDeviceLayerMode(int display, int mode) override;

    int setMaxLuminance(int display, int maxLuminance) override { return -EINVAL; };
    int setColorEnhance(int display, ColorEnhance& enhance) override;
    int setEnhanceDemo(int display, bool enable);
    int setGammaLut(int display, drm_color_lut* lut, int size);
    int setWhitePoint(int display, hwc_color_t whitepoint);
    int writeback(int display, buffer_handle_t outbuf, int* fence);
    int setMode(int displayId, uint32_t modeBlobId, const drmModeModeInfoPtr);
    int setPixelFormat(int displayId, int pixelFormat);
    int setDynamicRange(int displayId, int dynamicRange);
    int setSmartBacklight(int display, bool enable);
    int setSmartBacklightDemo(int displayId, bool enable);

    int hotplugEventInject(int display, int connected);

    int getConnectorPriority(std::vector<DrmHwcProxy::DrmPriorityInfo>& info);
    int setConnectorPriority(const std::vector<DrmHwcProxy::DrmPriorityInfo>& info);
    int refreshEventInject();
    std::string getDynamicLogoName(int display);
    int setDynamicLogoName(int display, const std::string& logo);

    /*
     * DeviceVisitor: lambda function to visit DrmDisplay outside DrmDeviceFactory.
     *  - int32_t : logical display id
     *  - DrmDisplay* : DrmDisplay object to be visit
     */
    using DeviceVisitor = std::function<void(int32_t, DrmDisplay*)>;
    void traverseDevices(const DeviceVisitor& vistor);

    void onHotplug(uint64_t timestamp_us);

    // we should public displayconfig service only after device init finish.
    int32_t publicVendorService() override;
    void setDeviceManager(DeviceManager* devmgr) override { mDeviceManager = devmgr; }

    // dump info interfalce for debugging purposes,
    // call by "dumpsys SurfaceFlinger"
    void dump(std::string& out) override;

private:
    int bringupDevices();
    std::shared_ptr<DrmDisplay> getDisplayByLogicalIdLocked(int displayId);
    std::shared_ptr<DrmDisplay> createDisplay(std::shared_ptr<DrmPipeline>& pipeline);
    std::shared_ptr<FakeDisplay> createFakeDisplay(void);
    void updateDisplays();

    int updateDisplays2();
    std::future<int> scheduleDisplayUpdate();

    const static int MaxDisplayCount = 2;
    std::unordered_map<int32_t, std::shared_ptr<DrmDisplay>> mConnectedDisplays;
    std::shared_ptr<FakeDisplay> mFakeDisplay{nullptr};
    DeviceChangedListener* mListener;
    std::mutex mDeviceMutex;

    std::unordered_map<int32_t, std::string> mDynamicLogo;

    std::unique_ptr<DrmClient> mMaster;
    std::unique_ptr<DrmHwcProxy> mComposerProxy;

    /* receive drm connector hotplug event */
    std::unique_ptr<HotplugEventListener> mEventListener;
    std::unique_ptr<DrmEventThread> mDrmEventThread;

    DeviceManager* mDeviceManager{nullptr};
};

} // namespace sunxi
#endif

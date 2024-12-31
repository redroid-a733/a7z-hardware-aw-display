/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef SUNXI_GENERAL_DEVICE_FACTORY_H
#define SUNXI_GENERAL_DEVICE_FACTORY_H

#include "DeviceManager.h"
#include "Disp2Device.h"
#include "vendorservice/general/IVendorInterface.h"
#include "configs/DeviceConfig.h"

namespace sunxi {

class GeneralDeviceFactory: public IDeviceFactory, public IVendorInterface {
public:
    GeneralDeviceFactory();
   ~GeneralDeviceFactory();

// IDeviceFactory interface
    void scanConnectedDevice() override;
    void registerDeviceChangedListener(DeviceChangedListener* listener) override;
    std::shared_ptr<DeviceBase> getPrimaryDevice() override;
    int32_t getHwIdx(int32_t logicId);
    int32_t publicVendorService() override;
    void setDeviceManager(DeviceManager*) override { /*TODO*/ }
    void dump(std::string&) override { /*TODO*/ }

// IVendorInterface interface
    int updateConnectedDevices(std::vector<DeviceInfo *>& devices) override;
    int blankDevice(int display, bool enabled) override;
    int setDeviceOutputInfo(int display, int xres, int yres, int refreshRate) override;
    int setDeviceOutputMargin(int display, int l, int r, int t, int b) override;
    int setDataSpace(int display, int dataspace) override;
    int setMaxLuminance(int display, int maxLuminance) override;
    int setDisplaydCb(void* cb) override;
    int set3DMode(int display, int mode) override;
    int setDeviceLayerMode(int display, int mode) override;
    int freezeOuput(int display, bool enabled) override;
    int autoswitchComposition(int display, bool enabled) override;
    int setCompositionStrategy(int display, int strategy) override;
    int setPostprocess(int display, int enable) override;
    int getPowerMode(int display) override;

private:
    enum {
        eTopologySingleScreen = 0,
        eTopologyDualScreen   = 1,
        eTopologyMaxNumber    = 2,
    };
    std::shared_ptr<DeviceBase> findDevice(int display);
    void scanConnectedDeviceNonHotplug();
    void scanConnectedDeviceHotplug();
    void fixDisplaySizebyMemory(DeviceBase::Config &config);
    int bringupLcdDevices();
    std::vector<IVendorInterface::DeviceInfo> getLcdOutputTopology() const;
    void notifyDeviceChanged();
    std::shared_ptr<Disp2Device> createDisplayDevice(int hardwareid);
    DeviceBase::Config makeLcdDefaultConfig() const;
    DeviceBase::Config makeConfigFromHardwareInfo(struct DeviceInfo *info);
    int updataDeviceInfoFromDriver(struct DeviceInfo *info);
    void sortByDisplayId(std::vector<DeviceInfo *>& devices);

    const static int MaxDisplayCount = 2;
    std::map<int, std::shared_ptr<Disp2Device>> mHardwareDevices;
    std::vector<ConnectedInfo> mConnectedDisplays;
    DeviceChangedListener* mListener;
    void* mDisplaydCb;

    std::mutex mDeviceMutex;
    mutable std::condition_variable mCondition;
    const DeviceConfig& mDeviceConfigInfo;
};

} // namespace sunxi
#endif

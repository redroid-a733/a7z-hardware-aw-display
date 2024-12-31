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

#include <cutils/properties.h>
#include "Debug.h"
#include "disputils.h"
#include "uniquefd.h"
#include "CompositionEngineV2Impl.h"
#include "GeneralDeviceFactory.h"
#include "hardware/sunxi_display2.h"
#include "RotatorManager.h"
#include "vendorservice/default/VendorServiceAdapter.h"
#include "configs/DeviceConfig.h"

namespace sunxi {

GeneralDeviceFactory::GeneralDeviceFactory()
    : mConnectedDisplays(),
      mListener(nullptr),
      mDeviceConfigInfo(DeviceConfig::getInstance())
{
    VendorServiceAdapter::getService()->setVendorInterface(this);
}

GeneralDeviceFactory::~GeneralDeviceFactory()
{
    mConnectedDisplays.clear();
    mListener = nullptr;
}

int32_t GeneralDeviceFactory::publicVendorService()
{
    return 0;
}

int GeneralDeviceFactory::bringupLcdDevices()
{
    std::vector<DeviceInfo> mapping = getLcdOutputTopology();
    for (auto& info : mapping) {
        if (info.connected == 1) {
            if (getDisplayOutputType(info.hardwareIndex) != info.type) {
                DLOGW("display.%d was off, request type %d, try to bringup it!",
                        info.hardwareIndex, info.type);
                int ret = ::switchDisplay(info.hardwareIndex, info.type);
                DLOGI("display.%d switch to type %d, return %d",
                        info.hardwareIndex, info.type, ret);
            }
        }
    }
    return 0;
}

void GeneralDeviceFactory::scanConnectedDeviceHotplug()
{
    std::unique_lock<std::mutex> lock(mDeviceMutex);
    if (mConnectedDisplays.empty()) {
        DLOGI("wait for device connect");
        mCondition.wait(lock);
    }
    notifyDeviceChanged();
}

void GeneralDeviceFactory::notifyDeviceChanged()
{
    if (!mListener) {
        DLOGE("DeviceChangedListener not register yet! %d", __LINE__);
        return;
    }
    mListener->onDeviceChanged(mConnectedDisplays);
}

void GeneralDeviceFactory::sortByDisplayId(std::vector<DeviceInfo *>& devices)
{
    std::sort(devices.begin(), devices.end(),
            [](DeviceInfo* a, DeviceInfo* b){ return a->logicalId < b->logicalId; });
}

int GeneralDeviceFactory::updateConnectedDevices(std::vector<DeviceInfo *>& devices)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
#ifdef WRITE_BACK_MODE
    std::shared_ptr<WriteBackManager> wbManger = WriteBackManager::getWbInstance();
    bool hasWbIdx = false;

    wbManger->setHotplugState(true);
#endif
    /*const DeviceBase::Config config = {
        .name = std::string("default-config"),
        .configId = 0,
        .width = 1280,
        .height = 720,
        .dpix = 213,
        .dpiy = 213,
        .refreshRate = 60,
    };*/

    mConnectedDisplays.clear();
    sortByDisplayId(devices);

    for (const auto devinfo : devices) {
        if (devinfo == nullptr) {
            DLOGE("DeviceInfo should not be nullptr!");
            continue;
        }

        int hardwareIndex = devinfo->hardwareIndex;
        std::shared_ptr<Disp2Device> device = nullptr;
        if (devinfo->connected) {
            if (mHardwareDevices.count(hardwareIndex)) {
                device = mHardwareDevices[hardwareIndex];
                if (devinfo->type == DISP_OUTPUT_TYPE_LCD || devinfo->type == DISP_OUTPUT_TYPE_EDP)
                    updataDeviceInfoFromDriver(devinfo);
                device->setOutput(devinfo->xres, devinfo->yres, devinfo->refreshRate);
            } else {
                std::string name = std::string(outputType2Name(devinfo->type))
                    + std::to_string(hardwareIndex);
                std::shared_ptr<CompositionEngineV2Impl> engine
                    = CompositionEngineV2Impl::create(hardwareIndex, devinfo->logicalId == HWC_DISPLAY_PRIMARY);
                DeviceBase::Config config = makeConfigFromHardwareInfo(devinfo);
                device = std::make_shared<Disp2Device>(name, engine, config);
                if (devinfo->type == DISP_OUTPUT_TYPE_LCD || devinfo->type == DISP_OUTPUT_TYPE_EDP)
                    updataDeviceInfoFromDriver(devinfo);
                device->setForceClientCompositionOnFreezed(true);
                device->setOutput(devinfo->xres, devinfo->yres, devinfo->refreshRate);
                device->setDisplaydCb(mDisplaydCb);
                std::shared_ptr<RotatorManager> rotator = std::make_shared<RotatorManager>();
                device->setRotatorManager(rotator);
                mHardwareDevices.emplace(hardwareIndex, device);
            }
        } else {
            if (mHardwareDevices.count(hardwareIndex)) {
                device = mHardwareDevices[hardwareIndex];
                mHardwareDevices.erase(hardwareIndex);
            }
        }
        ConnectedInfo c;
        c.displayId = devinfo->logicalId;
        c.connected = devinfo->connected;
        c.hardwareIndex = devinfo->hardwareIndex;
        c.device = device;
        mConnectedDisplays.push_back(c);

#ifdef WRITE_BACK_MODE
        if (wbManger->isSupportWb() && wbManger->getWriteBackId() == hardwareIndex) {
            hasWbIdx = true;
            ConnectedInfo ci;
            std::shared_ptr<Disp2Device> dev = nullptr;
            if (mHardwareDevices.count(WBID)) {
                dev = mHardwareDevices[WBID];
            }
            if (devinfo->connected) {
                if (dev != nullptr) {
                    ci.displayId = WBID;
                    ci.connected = 0;
                    ci.hardwareIndex = hardwareIndex;
                    ci.device = dev;
                    mConnectedDisplays.push_back(ci);
                }
                DLOGD("wb device %p plugout! size=%d", dev.get(), mConnectedDisplays.size());
            } else {
                if (dev == nullptr || dev.get() == nullptr) {
                    std::string name = std::string("wb") + std::to_string(hardwareIndex);
                    std::shared_ptr<CompositionEngineV2Impl> engine
                        = CompositionEngineV2Impl::create(hardwareIndex);
                    DeviceBase::Config config = makeConfigFromHardwareInfo(devinfo);
                    dev = std::make_shared<Disp2Device>(name, engine, config);
                    dev->setDisplaydCb(mDisplaydCb);
                    dev->setMargin(100, 100, 100, 100);
                }
                dev->setOutput(SCWD, SCHG, SCRATE);
                ci.displayId = WBID;
                ci.connected = 1;
                ci.hardwareIndex = hardwareIndex;
                ci.device = dev;
                mHardwareDevices.emplace(WBID, dev);
                mConnectedDisplays.push_back(ci);
                DLOGD("wb device %p plugin!size %d", dev.get(), mConnectedDisplays.size());
            }
        }
#endif
        DLOGI("display[%d] connected=%d type=%d device=%p",
                devinfo->logicalId, devinfo->connected, devinfo->type, device.get());
    }

    mCondition.notify_all();
    notifyDeviceChanged();

    // we had finished, clear the disconnected devcie
    for (auto& display : mConnectedDisplays) {
        if (display.connected == 0) {
            display.device = nullptr;
        }
    }
    return 0;
}

int GeneralDeviceFactory::blankDevice(int display, bool enabled)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setActive(!enabled);
    }
    return 0;
}

int GeneralDeviceFactory::setDeviceOutputMargin(int display, int l, int r, int t, int b)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setMargin(l, r, t, b);
    }
    return 0;
}

int GeneralDeviceFactory::setDeviceLayerMode(int display, int mode)
{
    return 0;
}

int GeneralDeviceFactory::setDataSpace(int display, int dataspace)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setDataSpace(dataspace);
    }
    return 0;
}

int GeneralDeviceFactory::setMaxLuminance(int display, int maxLuminance)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setMaxLuminance(maxLuminance);
    }
    return 0;
}

int GeneralDeviceFactory::setDisplaydCb(void* cb)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    for (auto& item : mConnectedDisplays) {
        if (item.device) {
            Disp2Device *disp2dev = static_cast<Disp2Device *>(item.device.get());
            disp2dev->setDisplaydCb(cb);
        }
    }
    mDisplaydCb = cb;
    return 0;
}

int GeneralDeviceFactory::set3DMode(int display, int mode)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->set3DMode(mode);
    }
    return 0;
}

int GeneralDeviceFactory::getPowerMode(int display)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);

    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        hwc2_power_mode_t pm = disp2dev->getPowerMode();
        return pm == HWC2_POWER_MODE_ON ? 1 : 0;
    }

    DLOGW("Can't found display %d", display);
    return -ENODEV;
}

void GeneralDeviceFactory::fixDisplaySizebyMemory(DeviceBase::Config &config)
{
    int lowmem_768m = property_get_bool("persist.vendor.lowmem.768m", 0);
    if (lowmem_768m) {
        int width = config.width;
        int height = config.height;
        float scale = 1.0, wscale, hscale;
        if (width > height) {
            wscale = 960.f / width;
            hscale = 540.f / height;
        } else {
            wscale = 960.f / height;
            hscale = 540.f / width;
        }
        scale = wscale > hscale ? hscale : wscale;
        width = (int)(width * scale) / 10 * 10;
        height = (int)(height * scale) / 10 * 10;
        config.width = width;
        config.height = height;
    }
}

std::vector<IVendorInterface::DeviceInfo> GeneralDeviceFactory::getLcdOutputTopology() const
{
    const IVendorInterface::DeviceInfo displayDeviceTopology[eTopologyMaxNumber][MaxDisplayCount] = {
        /* single display mapping */
        {
            {
                .logicalId     = HWC_DISPLAY_PRIMARY,
                .connected     = 1,
                .hardwareIndex = 0,
                .type          = DISP_OUTPUT_TYPE_LCD,
            },
            {
                .logicalId     = HWC_DISPLAY_EXTERNAL,
                .connected     = 0,
                .hardwareIndex = 1,
                .type          = 0,
            },
        },

        /* dual display mapping */
        {
            {
                .logicalId     = HWC_DISPLAY_PRIMARY,
                .connected     = 1,
                .hardwareIndex = 0,
                .type          = DISP_OUTPUT_TYPE_LCD,
            },
            {
                .logicalId     = HWC_DISPLAY_EXTERNAL,
                .connected     = 1,
                .hardwareIndex = 1,
                .type          = DISP_OUTPUT_TYPE_LCD,
            },
        },
    };

    std::vector<IVendorInterface::DeviceInfo> mapping;
#if defined(_DUAL_LCD_SCREEN_)
    mapping.push_back(displayDeviceTopology[eTopologyDualScreen][0]);
    mapping.push_back(displayDeviceTopology[eTopologyDualScreen][1]);
#else
    mapping.push_back(displayDeviceTopology[eTopologySingleScreen][0]);
    mapping.push_back(displayDeviceTopology[eTopologySingleScreen][1]);
#endif
    return mapping;
}

DeviceBase::Config GeneralDeviceFactory::makeLcdDefaultConfig() const
{
    DeviceBase::Config config = {
        .name = std::string("default-config"),
        .configId = 0,
        .width = 1280,
        .height = 720,
        .dpix = 160 * 1000,
        .dpiy = 160 * 1000,
        .vsyncPeriodNanos = 1000000000ULL / 60,
        .refreshRate = 60,
    };
    struct fb_var_screeninfo info;
    if (getFramebufferVarScreenInfo(&info) != 0) {
        DLOGE("Get var screeninfo failed! Try to get screen size by disp2 IOCTL.");
        int value[2] = {0};
        getDisplayOutputSize(0, &value[0], &value[1]);
        config.width  = value[0];
        config.height = value[1];
        return config;
    }

    double refreshRate = 1000000000000.f /
        (double(info.upper_margin + info.lower_margin + info.vsync_len + info.yres)
         * ( info.left_margin  + info.right_margin + info.hsync_len + info.xres)
         * info.pixclock);

    refreshRate = floor(refreshRate + 0.5f);

    config.refreshRate = refreshRate;
    if (config.refreshRate <= 0 || refreshRate > 600) {
        DLOGE("invalid refresh rate, assuming 60 Hz");
        config.refreshRate = 60;
    }
    config.vsyncPeriodNanos = 1000000000ULL / config.refreshRate;

    DLOGD("lcd info: %dx%d %dHz", info.xres, info.yres, config.refreshRate);

    if (info.width != 0 && info.height != 0) {
        config.dpix = 1000 * (info.xres * 25.4f) / info.width;
        config.dpiy = 1000 * (info.yres * 25.4f) / info.height;
    }
    config.width  = info.xres;
    config.height = info.yres;

    return config;
}

void GeneralDeviceFactory::scanConnectedDeviceNonHotplug()
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);

    bool asPrimaryDisplay = true;
    mConnectedDisplays.clear();

    bringupLcdDevices();

    for (int hardwareIndex  = 0; hardwareIndex < MaxDisplayCount; hardwareIndex++) {
        int type = getDisplayOutputType(hardwareIndex);
        const char *typestr = outputType2Name(type);
        DLOGI("DE[%d] output type: %s(%d)", hardwareIndex, typestr, type);

        if (type == DISP_OUTPUT_TYPE_LCD) {
            DeviceBase::Config config = makeLcdDefaultConfig();
            std::string name = std::string(typestr) + std::to_string(hardwareIndex);
            int width = config.width;
            int height = config.height;
            fixDisplaySizebyMemory(config);
            auto engine = CompositionEngineV2Impl::create(hardwareIndex, asPrimaryDisplay);

            // adjust the memory limitation according to framebuffer size.
            engine->reconfigBandwidthLimitation(config);

            auto device = std::make_shared<Disp2Device>(name, engine, config);
            device->setForceClientCompositionOnFreezed(true);
            device->setOutput(width, height, config.refreshRate);

            std::shared_ptr<RotatorManager> rotator = std::make_shared<RotatorManager>();
            device->setRotatorManager(rotator);

            ConnectedInfo c;
            c.connected = 1;
            c.device = device;
            c.hardwareIndex = hardwareIndex;

            if (asPrimaryDisplay) {
                c.displayId = HWC_DISPLAY_PRIMARY;
                asPrimaryDisplay = false;
            } else {
                // override with the actual screen size
                int width = 0;
                int height = 0;
                getDisplayOutputSize(hardwareIndex, &width, &height);
                device->setOutput(width, height, config.refreshRate);
                c.displayId = HWC_DISPLAY_EXTERNAL;
            }
            mConnectedDisplays.push_back(c);

        } else {
            DLOGW("not support type [%s] on tablet platform yet!", typestr);
        }
    }

    if (!mListener) {
        DLOGE("DeviceChangedListener not register yet! %d", __LINE__);
        return;
    }
    notifyDeviceChanged();
}

void GeneralDeviceFactory::scanConnectedDevice()
{
#if defined(_HOTPLUG_SUPPORT_)
    return scanConnectedDeviceHotplug();
#else
    return scanConnectedDeviceNonHotplug();
#endif
}

DeviceBase::Config GeneralDeviceFactory::makeConfigFromHardwareInfo(struct DeviceInfo *info)
{
    DeviceBase::Config config = {
        .name = std::string("default-config"),
        .configId = 0,
        .width = 1280,
        .height = 720,
        .dpix = 160 * 1000,
        .dpiy = 160 * 1000,
        .vsyncPeriodNanos = 1000000000ULL / 60,
        .refreshRate = 60,
    };

    const std::vector<DeviceConfig::DeviceHardwareInfo>& devlist =
        mDeviceConfigInfo.getDeviceList();

    if (info->hardwareIndex < 0 || info->hardwareIndex >= devlist.size()) {
        return config;
    }

    DeviceConfig::DeviceHardwareInfo hardwareInfo;
    for (const auto& item : devlist) {
        if (item.DisplayEnginePortId == info->hardwareIndex &&
            item.InterfaceType == info->type) {
            hardwareInfo = item;
            break;
        }
    }

    if (hardwareInfo.InterfaceType == DISP_OUTPUT_TYPE_LCD &&
            hardwareInfo.DisplayEnginePortId == 0) {
        config = makeLcdDefaultConfig();
    }

    if (hardwareInfo.OverrideFramebufferSize &&
            hardwareInfo.FramebufferWidth != 0 && hardwareInfo.FramebufferHeight != 0) {
        config.width  = hardwareInfo.FramebufferWidth;
        config.height = hardwareInfo.FramebufferHeight;
        config.dpix = hardwareInfo.DpiX * 1000;
        config.dpiy = hardwareInfo.DpiY * 1000;
    }

    return config;
}

int GeneralDeviceFactory::updataDeviceInfoFromDriver(struct DeviceInfo *info)
{
    int value[3] = {0};
    unsigned int hardwareIndex = info->hardwareIndex;

    if (getDisplayOutputSize(hardwareIndex, &value[0], &value[1]) < 0) {
        value[0] = 1280;
        value[1] = 720;
        DLOGE("Can't getDisplayOutputSize id%d, use the default", hardwareIndex);
    }
    if (getDeviceFps(hardwareIndex, &value[2]) < 0) {
        value[2] = 60;
        DLOGE("Can't getDeviceFps id%d, use the default", hardwareIndex);
    }

    info->xres = value[0];
    info->yres = value[1];
    info->refreshRate = value[2];
    DLOGD("updata device info: %dx%d %dHz", info->xres, info->yres, info->refreshRate);
    return 0;
}

void GeneralDeviceFactory::registerDeviceChangedListener(DeviceChangedListener* listener)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    mListener = listener;
    DLOGE("DeviceChangedListener registered %d", __LINE__);
}

std::shared_ptr<DeviceBase> GeneralDeviceFactory::getPrimaryDevice()
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = nullptr;
    for (auto& item : mConnectedDisplays) {
        if (item.displayId == HWC_DISPLAY_PRIMARY) {
            device = item.device;
            break;
        }
    }
    return device;
}

int GeneralDeviceFactory::freezeOuput(int display, bool enabled)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = nullptr;
    for (auto& item : mConnectedDisplays) {
        if (item.displayId == HWC_DISPLAY_PRIMARY) {
            device = item.device;
            break;
        }
    }

    if (device != nullptr) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->freezeOuput(enabled);
        return 0;
    }
    DLOGW("Can't found display %d", display);
    return -ENODEV;
}

int GeneralDeviceFactory::autoswitchComposition(int display, bool enabled)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = nullptr;
    for (auto& item : mConnectedDisplays) {
        if (item.displayId == display) {
            device = item.device;
            break;
        }
    }

    if (device != nullptr) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setForceClientCompositionOnFreezed(enabled);
        return 0;
    }
    DLOGW("Can't found display %d", display);
    return -ENODEV;
}

int GeneralDeviceFactory::setCompositionStrategy(int display, int strategy)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);

    if (device != nullptr) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setCompositionStrategy(strategy);
        return 0;
    }
    DLOGW("Can't found display %d", display);
    return -ENODEV;
}

int GeneralDeviceFactory::setPostprocess(int display, int enable)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);

    if (device != nullptr) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setPostprocess(enable);
        return 0;
    }
    DLOGW("Can't found display %d", display);
    return -ENODEV;
}

std::shared_ptr<DeviceBase> GeneralDeviceFactory::findDevice(int display)
{
    std::shared_ptr<DeviceBase> device = nullptr;
    for (auto& item : mConnectedDisplays) {
        if (item.displayId == display) {
            device = item.device;
        }
    }
    return device;
}

int32_t GeneralDeviceFactory::getHwIdx(int32_t logicId)
{
    for (auto& item : mConnectedDisplays) {
        if (item.displayId == logicId) {
            return item.hardwareIndex;
        }
    }
    return -1;
}

// require by HWComposer.cpp
std::shared_ptr<IDeviceFactory> createDeviceFactory()
{
    DLOGI("IDeviceFactory from %s", __FILE__);
    return std::make_shared<GeneralDeviceFactory>();
}

int GeneralDeviceFactory::setDeviceOutputInfo(
        int display, int xres, int yres, int refreshRate)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    std::shared_ptr<DeviceBase> device = findDevice(display);
    if (device) {
        Disp2Device *disp2dev = static_cast<Disp2Device *>(device.get());
        disp2dev->setOutput(xres, yres, refreshRate);
    }
    return 0;
}

} // namespace sunxi

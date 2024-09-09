/*
 * Copyright (C) 2017 The Android Open Source Project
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

#include "displayd/device_manager.h"

#include "debug.h"
#include "IHWCPrivateService.h"
#include "platform.h"
#include "hotplug_monitor.h"
#include "output_policy.h"
#include "device/device_controler.h"
#include "mq_thread.h"
#include "hdcp/HdcpManager.h"
#include "device/device_hdmi.h"
#include "configs/DeviceConfig.h"
#include "utils.h"

#include <cutils/properties.h>

class DeviceManager::HotplugCallback : public HotplugMonitor::Callback {
public:
    HotplugCallback(DeviceManager &manager) : mManager(manager) {
        hotplug = hotplugHook;
    }

    static void hotplugHook(const HotplugMonitor::Callback *cb,
                            int type, int connected) {
        auto callback = static_cast<const HotplugCallback *>(cb);
        callback->mManager.hotplug(type, connected);
    }

private:
    DeviceManager& mManager;
};

class DeviceManager::HWCCallback: public sunxi::IHWCPrivateService::EventCallback {
public:
    HWCCallback(DeviceManager& dm) : mDeviceManager(dm) { }
   ~HWCCallback() { };

private:
   virtual void onDataspaceChanged(int dataspace) {
        mDeviceManager.onDataspaceChange(dataspace);
    }

    DeviceManager& mDeviceManager;
};

DeviceManager::DeviceManager(sunxi::IHWCPrivateService& client)
  : mHotplugCallback(nullptr), mClient(client), mHdcpManager(nullptr),
    mDeviceConfig(sunxi::DeviceConfig::getInstance())
{
    // MessageQueue thread initialize
    mMessageThread = new MessageQueueThread();
    mMessageThread->run("MQ-Thread");

    class StartupMsg: public MessageBase {
        DeviceManager *manager;
    public:
        StartupMsg(DeviceManager *m) : manager(m) { }
        virtual bool handler() {
            manager->threadedStartup();
            return true;
        }
    };

    android::sp<MessageBase> msg = new StartupMsg(this);
    mMessageThread->postMessage(msg);

    if (mHdcpManager == nullptr) {
        mHdcpManager = std::make_unique<HdcpManager>();
    }
}

DeviceManager::~DeviceManager() { }

using DeviceHardwareInfo = sunxi::DeviceConfig::DeviceHardwareInfo;

void DeviceManager::threadedStartup()
{
    dd_info("threadedStartup begin");
    initialize();
    mHotplugCallback = new HotplugCallback(*this);
    mHotplugMonitor =
        new HotplugMonitor(static_cast<const HotplugMonitor::Callback *>(mHotplugCallback),
                HotplugMonitor::createUeventSocket());
    dd_info("threadedStartup end");
}

void DeviceManager::initialize()
{
    std::string info;
    mDeviceConfig.dump(info);
    dd_info("%s", info.c_str());

#if 1
    std::vector<OutputDeviceInfo> perfectMapping;
    const std::vector<DeviceHardwareInfo>& devices = mDeviceConfig.getDeviceList();

    int swap = property_get_int32(DISPLAY_SWAP_OUTPUT_PROPERTY, DISPLAY_SWAP_OUTPUT_DISABLE);
    if (swap != DISPLAY_SWAP_OUTPUT_DISABLE && swap != DISPLAY_SWAP_OUTPUT_ENABLE) {
        dd_error("unknow display swap output value: %d, set to disable", swap);
        swap = DISPLAY_SWAP_OUTPUT_DISABLE;
    }
    if (devices.size() < 2)
        swap = DISPLAY_SWAP_OUTPUT_DISABLE;

    for (size_t i = 0; i < devices.size(); i++) {
        DeviceHardwareInfo devinfo(devices[i]);
        if (swap == DISPLAY_SWAP_OUTPUT_ENABLE) {
            switch (devinfo.DisplayId) {
                case HWC_PRIMARY_DISPLAY_ID:
                    devinfo.DisplayId = HWC_EXTERNAL_DISPLAY_ID;
                    break;
                case HWC_EXTERNAL_DISPLAY_ID:
                    devinfo.DisplayId = HWC_PRIMARY_DISPLAY_ID;
                    break;
                default :
                    break;
            }
        }
        perfectMapping.push_back(OutputDeviceInfo{devinfo.DisplayId, devinfo.InterfaceType, devinfo.DisplayEnginePortId, 0, 0});
    }
#else
    std::vector<OutputDeviceInfo> perfectMapping;
    perfectMapping.push_back(OutputDeviceInfo{0, DISP_OUTPUT_TYPE_HDMI, 0, 0});
    perfectMapping.push_back(OutputDeviceInfo{1, DISP_OUTPUT_TYPE_TV, 0, 0});
#endif

    mPolicy = createOutputPolicy(perfectMapping);

    for (size_t i = 0; i < devices.size(); i++) {
        const DeviceHardwareInfo& devinfo = devices[i];
        DeviceControler* device = createDevice(
                                        devinfo.DisplayEnginePortId,
                                        devinfo.InterfaceType,
                                        mClient);
        if (device) {
            mDevices.push_back(device);
        }
    }

#if 0
    /* FIXME: just for debug */
    DeviceControler *controler = getControler(PRIMARY_DEVICE);
    controler->setLogicalId(0);
    mDisplayDevices.clear();
    mDisplayDevices.emplace(0, controler);
#else
    /* Trigger a hotplug to rebuild device mapping */
    dd_info("Initizlize display device mapping");
    setupDefaultOutput();

    /* Register callback for dataspace change notify */
    mHwcCallback = new HWCCallback(*this);
    mClient.registerCallback(mHwcCallback);
#endif
}

static void dumpDeviceMapping(sunxi::DeviceTable& map)
{
    char outbuf[256] = {0};
    char *p = outbuf;
    p += sprintf(p, "Current device mapping:\n");
    for (auto& t : map.mTables) {
        p += sprintf(p, "  + display [%d]: DE portId=%d enable=%d type=%d mode=%d\n",
                     t.logicalId, t.hardwareId, t.enabled, t.type, t.mode);
    }
    dd_info("%s", outbuf);
}

void DeviceManager::setupDefaultOutput()
{
    std::unique_lock<std::mutex> lock(mLock);
    char property[PROPERTY_VALUE_MAX] = {0};

    /* Force a rebuild to get current output mapping. */
    std::vector<OutputDeviceInfo> mapping;
    mPolicy->updateConnectState(-1, -1);
    mPolicy->getOutputDeviceMapping(mapping);

    sunxi::DeviceTable routing;
    mDisplayDevices.clear();
    for (size_t i = 0; i < mapping.size(); i++) {
        int type = mapping[i].type;
        int id   = mapping[i].logicalId;

        DeviceControler *controler = getControlerByTypeAndHardwareId(type, mapping[i].DisplayEnginePortId);
        if (!controler) {
            dd_error("Skip unknow device, type=%d, hardwareId=%d", type, mapping[i].DisplayEnginePortId);
            continue;
        }
        controler->setLogicalId(id);
        if (type == DISP_OUTPUT_TYPE_HDMI) {
            int strategy = 0 >= property_get(HDMI_USER_STRATEGY, property, NULL) ?
                         HDMI_AUTO_MODE : atoi(property);
            dd_info("setupDefaultOutput: hdmi user strategy: %d", strategy);
            controler->setHdmiUserSetting(strategy);
        } else if (type == DISP_OUTPUT_TYPE_DP) {
            int strategy = 0 >= property_get(DP_USER_STRATEGY, property, NULL) ?
                         DP_AUTO_MODE : atoi(property);
            dd_info("setupDefaultOutput: dp user strategy: %d", strategy);
            controler->setDpUserSetting(strategy);
        }
        controler->performDefaultConfig(mapping[i].enabled);
        mDisplayDevices.emplace(id, controler);

        routing.mTables.push_back(
                sunxi::DeviceTable::device_info(
                    id, controler->type(), controler->hardwareId(),
                    controler->getDisplayMode(), mapping[i].enabled));
    }

#if 1
    if (mClient.switchDevice(routing) != 0) {
        dd_error("SwitchDevice notify return error");
    }

    /* Unblank and present */
    for (const auto& device : mDisplayDevices) {
        device.second->present();
    }
#endif

    dumpDeviceMapping(routing);
}

inline DeviceControler *DeviceManager::getControler(int type)
{
    for (auto iter = mDevices.begin();
              iter != mDevices.end(); ++iter) {
        if ((*iter)->type() == type)
            return *iter;
    }
    dd_error("Cant't fine device controler (type=%d)", type);
    return nullptr;
}

inline DeviceControler *DeviceManager::getControlerByTypeAndHardwareId(int type, int hardwareId)
{
    for (auto iter = mDevices.begin();
              iter != mDevices.end(); ++iter) {
        if ((*iter)->type() == type && (*iter)->hardwareId() == hardwareId)
            return *iter;
    }
    dd_error("Cant't fine device controler (type=%d, hardwareId=%d)", type, hardwareId);
    return nullptr;
}

inline DeviceControler *DeviceManager::getControlerById(int id)
{
    if (mDisplayDevices.count(id) != 1) {
        dd_error("Cant't fine device controler (id=%d)", id);
        return nullptr;
    }
    return mDisplayDevices[id];
}

void DeviceManager::hotplug(int type, int connected)
{
    std::unique_lock<std::mutex> lock(mLock);

    std::vector<OutputDeviceInfo> mapping;

    if (getControler(type) == nullptr) {
        dd_error("Skip unknow device hotplug, type=%d", type);
        return;
    }

    /* 1. Trigger outputPolicy to rebuild device mapping */
    mPolicy->updateConnectState(type, connected);
    mPolicy->getOutputDeviceMapping(mapping);

    /* 2. Update logical device map */
    sunxi::DeviceTable routing;
    mDisplayDevices.clear();
    for (size_t i = 0; i < mapping.size(); i++) {
        int type = mapping[i].type;
        int id   = mapping[i].logicalId;
        int port = mapping[i].DisplayEnginePortId;

        DeviceControler *controler = getControlerByTypeAndHardwareId(type, port);
        if (!controler) {
            dd_error("Skip unknow device, type=%d", type);
            continue;
        }
        controler->setLogicalId(id);
        controler->performOptimalConfig(mapping[i].enabled);
        mDisplayDevices.emplace(id, controler);

        routing.mTables.push_back(
                sunxi::DeviceTable::device_info(
                    id, controler->type(), controler->hardwareId(), controler->getDisplayMode(),
                    mapping[i].enabled));
    }

    /* 3. Notify hwc adapter service */
    if (mClient.switchDevice(routing) != 0) {
        dd_error("SwitchDevice notify return error");
    }

    /* 4. Unblank and present/setup margin */
    for (const auto& device : mDisplayDevices) {
        device.second->present();
    }

    /* 5. debug output */
    dumpDeviceMapping(routing);
}

/*
 * Interface for displayd client.
 * Protect by std::mutex mLock
 */

int DeviceManager::getType(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler && controler->isConnected())
        return controler->type();
    return 0;            // DISP_OUTPUT_TYPE_NONE
}

int DeviceManager::getMode(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getDisplayMode();
    return -1;
}

int DeviceManager::setMode(int display, int mode)
{
    std::unique_lock<std::mutex> lock(mLock);

    bool hdmiNativeMode = false;
    DeviceControler *controler = getControlerById(display);

    if (!controler) {
        dd_error("Can not find controler for %d\n", display);
        return -1;
    }

    if (controler->type() == DISP_OUTPUT_TYPE_HDMI && mode == HDMI_AUTO_MODE) {
        mode = controler->getHDMINativeMode();
        hdmiNativeMode = true;
    }

    if (!controler->isSupportMode(mode)) {
        dd_error("device(type=%d) not support mode %d", controler->type(),
                 mode);
        return -1;
    }

    if (controler->type() == DISP_OUTPUT_TYPE_HDMI) {
        setHdmiUserSetting(hdmiNativeMode ? HDMI_AUTO_MODE : mode);
        controler->setHdmiUserSetting(hdmiNativeMode ? HDMI_AUTO_MODE : mode);
    }
    return controler->setDisplayMode(mode);
}

int DeviceManager::isSupportedMode(int display, int mode)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->isSupportMode(mode) ? 1 : 0;
    return 0;
}

int DeviceManager::getSupportedModes(int display, std::vector<int>& outlist)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getSupportModeList(outlist);
    return -1;
}

int DeviceManager::setAspectRatio(int display, int ratio)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->setAspectRatio(ratio);
    return -1;
}

int DeviceManager::getAspectRatio(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getAspectRatio();
    return -1;
}

int DeviceManager::setMargin(int display, int l, int r, int t, int b)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->setDisplayMargin(l, r, t, b);
    return -1;
}

int DeviceManager::getMargin(int display, std::vector<int>& out)
{
    int ret = -1;
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler) {
        int margin[4] = {0};
        ret = controler->getDisplayMargin(margin);
        out.push_back(margin[0]);
        out.push_back(margin[1]);
        out.push_back(margin[2]);
        out.push_back(margin[3]);
    }
    return ret;
}

int DeviceManager::setDevicePriority(int primary, int extend0, int extend1, int extend2)
{
    std::unique_lock<std::mutex> lock(mLock);
    saveDevicePriorityToSst(primary, extend0, extend1, extend2);
	return 0;
}

int DeviceManager::getDevicePriority(std::vector<int>& out)
{
    int ret = -1;
    std::unique_lock<std::mutex> lock(mLock);
    int priority[4] = {0};

    ret = getDevicePriorityFromSst(priority);
	if (ret)
		return ret;

    out.push_back(priority[0]);
    out.push_back(priority[1]);
    out.push_back(priority[2]);
    out.push_back(priority[3]);
    return ret;
}

int DeviceManager::isSupported3D(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->isSupport3D();
    return 0;
}

int DeviceManager::get3DLayerMode(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->get3DLayerMode();
    return 0;
}

int DeviceManager::set3DLayerMode(int display, int mode)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->set3DLayerMode(mode);
    return 0;
}

int DeviceManager::getSupportedPixelFormats(int display, std::vector<int>& formats)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getSupportPixelFormat(formats);
    return 0;
}

int DeviceManager::getPixelFormat(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getPixelFormat();
    return 0;
}

int DeviceManager::setPixelFormat(int display, int format)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->setPixelFormat(format);
    return 0;
}

int DeviceManager::getCurrentDataspace(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getCurrentDataspace();
    return 0;
}

int DeviceManager::getDataspaceMode(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getDataspaceMode();
    return 0;
}

int DeviceManager::setDataspaceMode(int display, int mode)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->setDataspaceMode(mode);
    return 0;
}

int DeviceManager::getMaxLuminance(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->getMaxLuminance();
    return 0;
}

int DeviceManager::setMaxLuminance(int display, int maxLuminance)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler)
        return controler->setMaxLuminance(maxLuminance);
    return 0;
}

int DeviceManager::onDataspaceChange(int dataspace)
{
    /* dd_info("onDataspaceChange: request dataspace 0x%08x", dataspace); */

    class DataspaceChangeMsg: public MessageBase {
        DeviceManager *manager;
        int dataspace;
    public:
        DataspaceChangeMsg(DeviceManager *m, int d)
            : manager(m), dataspace(d) {
        }

        virtual bool handler() {
            manager->handleDataspaceChange(dataspace);
            return true;
        }
    };

    /*
     * device->onDataspaceChange() will callback into hwc,
     * So, use async handle here to avoid death lock.
     */
    android::sp<MessageBase> msg = new DataspaceChangeMsg(this, dataspace);
    mMessageThread->postMessage(msg);
    return 0;
}

void DeviceManager::handleDataspaceChange(int dataspace)
{
    dd_info("handleDataspaceChange: dataspace 0x%08x", dataspace);

    std::unique_lock<std::mutex> lock(mLock);
    if (mDisplayDevices.count(0) == 1) {
        DeviceControler *device = mDisplayDevices[0];
        if (device)
            device->onDataspaceChange(dataspace);
    }
}

int DeviceManager::dump(std::string& out)
{
    android::String8 buf;
    std::unique_lock<std::mutex> lock(mLock);

    buf.appendFormat("Hotplug policy: %s\n", mPolicy->getDebugName().c_str());
    buf.appendFormat("Devices (%zd entries)\n", mDisplayDevices.size());
    for (const auto& device : mDisplayDevices) {
        buf.appendFormat(" + Device [%d] ==>\n", device.first);
        device.second->dump(buf);
    }
    out.append(buf.c_str());
    return 0;
}

int DeviceManager::configHdcp(bool enable)
{
    std::unique_lock<std::mutex> lock(mLock);
    if (mHdcpManager)
        return mHdcpManager->configHdcp(enable);
    return -1;
}

int DeviceManager::getConnectedHdcpLevel() const
{
    std::unique_lock<std::mutex> lock(mLock);
    if (mHdcpManager)
        return mHdcpManager->getConnectedHdcpLevel();
    return HdcpManager::HdcpManager::HDCP_UNKNOWN;
}

int DeviceManager::getAuthorizedStatus() const
{
    std::unique_lock<std::mutex> lock(mLock);
    if (mHdcpManager)
        return mHdcpManager->getAuthorizedStatus();
    return HdcpManager::ERROR;
}

/**
 * @name       :getHDMINativeMode
 * @brief      :get best resolution from edid
 * @param[IN]  :display:index of display device
 * @param[OUT] :NONE
 * @return     :- resolution mode id(vic)
 *              - -1 if native mode not found
 *              - -2 if current display is not hdmi
 */
int DeviceManager::getHDMINativeMode(int display)
{
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);
    if (controler && controler->type() == DISP_OUTPUT_TYPE_HDMI)
        return controler->getHDMINativeMode();
    else
        return -2;
}

void DeviceManager::setHdmiUserSetting(int strategy)
{
    char property[PROPERTY_VALUE_MAX] = {0};
    sprintf(property, "%d", strategy);
    property_set(HDMI_USER_STRATEGY, property);
}

/**
 * @name       :getHdmiUserSetting
 * @brief      :get best resolution from edid
 * @param[IN]  :display:index of display device
 * @param[OUT] :NONE
 * @return     :- 255:hdmi auto mode
 *		- dispmode defined in sunxi_display2.h
 *		- -2:if not hdmi device
 */
int DeviceManager::getHdmiUserSetting(int display)
{
    char property[PROPERTY_VALUE_MAX] = {0};
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);

    if (controler && controler->type() == DISP_OUTPUT_TYPE_HDMI) {
        if (0 >= property_get(HDMI_USER_STRATEGY, property, NULL)) {
            dd_error("property_get '%s' failed", HDMI_USER_STRATEGY);
            return HDMI_AUTO_MODE;
        }
        int strategy = atoi(property);
        dd_info("hdmi user strategy: %d", strategy);
        return strategy;
    } else
        return -2;
}

/**
 * @name       :getDpUserSetting
 * @brief      :get best resolution from edid
 * @param[IN]  :display:index of display device
 * @param[OUT] :NONE
 * @return     :- 255:dp auto mode
 *              - dispmode defined in sunxi_display2.h
 *              - -2:if not dp device
 */
int DeviceManager::getDpUserSetting(int display)
{
    char property[PROPERTY_VALUE_MAX] = {0};
    std::unique_lock<std::mutex> lock(mLock);
    DeviceControler *controler = getControlerById(display);

    if (controler && controler->type() == DISP_OUTPUT_TYPE_DP) {
        if (0 >= property_get(DP_USER_STRATEGY, property, NULL)) {
            dd_error("property_get '%s' failed", DP_USER_STRATEGY);
            return DP_AUTO_MODE;
        }
        int strategy = atoi(property);
        dd_info("dp user strategy: %d", strategy);
        return strategy;
    } else
        return -2;
}

int DeviceManager::forceRepluginExternalDisplay()
{
    std::unique_lock<std::mutex> lock(mLock);

    dd_info("replugin start");
    sunxi::DeviceTable routing;
    for (const auto& device : mDisplayDevices) {
        int id = device.first;
        DeviceControler* controler = device.second;

        if (id == HWC_EXTERNAL_DISPLAY_ID) {
            if (!controler->isConnected()) {
                dd_error("external display is not available!");
                return -1;
            }
            routing.mTables.push_back(
                    sunxi::DeviceTable::device_info(id, controler->type(),
                        controler->hardwareId(), controler->getDisplayMode(), 0));
        } else
            routing.mTables.push_back(
                    sunxi::DeviceTable::device_info(id, controler->type(),
                        controler->hardwareId(), controler->getDisplayMode(),
                        controler->isConnected()));
    }
    if (mClient.switchDevice(routing) != 0) {
        dd_error("SwitchDevice notify return error");
        return -1;
    }
    usleep(500*1000);

    for (auto &table : routing.mTables) {
        if (table.logicalId == HWC_EXTERNAL_DISPLAY_ID) {
            table.enabled = 1;
            break;
        }
    }
    if (mClient.switchDevice(routing) != 0) {
        dd_error("SwitchDevice notify return error");
        return -1;
    }

    /* Unblank and present/setup margin */
    for (const auto& device : mDisplayDevices) {
        device.second->present();
        device.second->onDeviceReconnected();
    }

    /* debug output */
    dumpDeviceMapping(routing);
    return 0;
}

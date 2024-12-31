#ifndef _GENERAL_DISPLAY_CONFIG_H_
#define _GENERAL_DISPLAY_CONFIG_H_


#include <memory>
#include "DisplayConfigImpl.h"
#include "displayd/device_manager.h"
#include "snr/SNRManager.h"
#include "enhance/EnhanceBase.h"

namespace sunxi {

class GeneralDisplayConfig: public DisplayConfigImpl {
public:
    GeneralDisplayConfig(IHWCPrivateService& client)
        : mHWComposer(client)
    {
#if defined(_HOTPLUG_SUPPORT_)
        mDeviceManager = std::make_unique<DeviceManager>(mHWComposer);
        mSNRManager = std::make_unique<SNRManager>(mHWComposer);
#endif
        mEnhanceHandle = createEnhanceHandle();
    }
   ~GeneralDisplayConfig() { }

    int setDisplayArgs(int display, int cmd1, int cmd2, int data) override {
        switch (cmd1) {
            case kEnhanceSetting:
                return mEnhanceHandle->setEnhanceComponent(cmd2, data);
            case kSmartBackLight:
                return mEnhanceHandle->setSmartBackLight(data);
            case kTemperature:
                return mEnhanceHandle->setEnhanceComponent(
                        EnhanceBase::kColorTemperature, data);
            default:
                return mHWComposer.setDisplayArgs(display, cmd1, cmd2, data);
        }
    }

    // Interface for homlet platform.

#if defined(_HOTPLUG_SUPPORT_)
    int getPortType(int display) override {
        return mDeviceManager->getType(display);
    }
    // int setPortType(int display, int type);

    int getMode(int display) override {
        return mDeviceManager->getMode(display);
    }
    int setMode(int display, int mode) override {
        return mDeviceManager->setMode(display, mode);
    }
    int getSupportedModes(int display, std::vector<int>& outlist) override {
        return mDeviceManager->getSupportedModes(display, outlist);
    }

    int supported3D(int display) override {
        return mDeviceManager->isSupported3D(display);
    }
    int get3DLayerMode(int display) override {
        return mDeviceManager->get3DLayerMode(display);
    }
    int set3DLayerMode(int display, int mode) override {
        return mDeviceManager->set3DLayerMode(display, mode);
    }

    int getSupportedPixelFormats(int display, std::vector<int>& formats) override {
        return mDeviceManager->getSupportedPixelFormats(display, formats);
    }
    int getPixelFormat(int display) override {
        return mDeviceManager->getPixelFormat(display);
    }
    int setPixelFormat(int display, int format) override {
        return mDeviceManager->setPixelFormat(display, format);
    }

    int getCurrentDataspace(int display) override {
        return mDeviceManager->getCurrentDataspace(display);
    }
    int getDataspaceMode(int display) override {
        return mDeviceManager->getDataspaceMode(display);
    }
    int setDataspaceMode(int display, int mode) override {
        return mDeviceManager->setDataspaceMode(display, mode);
    }
    int getMaxLuminance(int display) {
        return mDeviceManager->getMaxLuminance(display);
    }
    int setMaxLuminance(int display, int maxLuminance) {
        return mDeviceManager->setMaxLuminance(display, maxLuminance);
    }
    int getAspectRatio(int display) override {
        return mDeviceManager->getAspectRatio(display);
    }
    int setAspectRatio(int display, int ratio) override {
        return mDeviceManager->setAspectRatio(display, ratio);
    }
    int getMargin(int display, std::vector<int>& margin) override {
        return mDeviceManager->getMargin(display, margin);
    }
    int setMargin(int display, int l, int r, int t, int b) override {
        return mDeviceManager->setMargin(display, l, r, t, b);
    }

    int getDevicePriority(std::vector<int>& priority) override {
        return mDeviceManager->getDevicePriority(priority);
    }
    int setDevicePriority(int primary, int extend0, int extend1, int extend2) override {
		ALOGI("setDevicePriority: %d %d %d %d", primary, extend0, extend1, extend2);
        return mDeviceManager->setDevicePriority(primary, extend0, extend1, extend2);
    }
    bool supportedSNRSetting(int display) override {
        return mSNRManager->platformSupportSNR(display);
    }
    int getSNRInfo(int display,
            ::vendor::display::config::V1_0::SNRInfo& info) override {
        if (mSNRManager != nullptr) {
            return mSNRManager->getSNRInfo(display, info);
        }
        return -ENODEV;
    }
    int setSNRInfo(int display,
            const ::vendor::display::config::V1_0::SNRInfo& info) override {
        if (mSNRManager != nullptr) {
            return mSNRManager->setSNRInfo(display, info);
        }
        return -ENODEV;
    }

    int configHdcp(bool enable) override {
        return mDeviceManager->configHdcp(enable);
    }
    int getConnectedHdcpLevel() const override {
        return mDeviceManager->getConnectedHdcpLevel();
    }
    int getAuthorizedStatus() const override {
        return mDeviceManager->getAuthorizedStatus();
    }

    int dump(std::string& out) override {
        return mDeviceManager->dump(out);
    }

    int getHDMINativeMode(int display) override {
        return mDeviceManager->getHDMINativeMode(display);
    }

    int getHdmiUserSetting(int display) override {
        return mDeviceManager->getHdmiUserSetting(display);
    }

    int forceRepluginExternalDisplay() override {
        return mDeviceManager->forceRepluginExternalDisplay();
    }
#else
    int dump(std::string& out) override {
        out += "\n TabletDisplayConfig \n";
        return 0;
    }
#endif
    int getEnhanceComponent(int display, int item) {
        ALOGV("TabletDisplayConfig getEnhanceComponent %d %d", display, item);
        return mEnhanceHandle->getEnhanceComponent(item);
    }

    int setEnhanceComponent(int display, int item, int value) {
        ALOGV("TabletDisplayConfig setEnhanceComponent %d %d %d", display, item, value);
        if (item == static_cast<int>(::vendor::display::config::V1_0::EnhanceItem::ENHANCE_SMART_BACKLIGHT))
            return mEnhanceHandle->setSmartBackLight(value);
        else if (item == static_cast<int>(::vendor::display::config::V1_0::EnhanceItem::ENHANCE_AISR))
            return mHWComposer.setPostprocess(display, value == 1);
        return mEnhanceHandle->setEnhanceComponent(item, value);
    }

    // eink
    int setEinkMode(int mode) override {
        return mHWComposer.setEinkMode(mode);
    }

    int setEinkBufferFd(int fd) override {
        return mHWComposer.setEinkBufferFd(fd);
    }

    int updateEinkRegion(int left, int top, int right, int bottom) override {
        return mHWComposer.updateEinkRegion(left, top, right, bottom);
    }

    int setEinkUpdateArea(int left, int top, int right, int bottom) override {
        return mHWComposer.setEinkUpdateArea(left, top, right, bottom);
    }

    int forceEinkRefresh(bool rightNow) override {
        return mHWComposer.forceEinkRefresh(rightNow);
    }

private:
    static const int kEnhanceSetting = 1;
    static const int kSmartBackLight = 2;
    static const int kTemperature    = 3;

    IHWCPrivateService& mHWComposer;
#if defined(_HOTPLUG_SUPPORT_)
    std::unique_ptr<DeviceManager> mDeviceManager;
    std::unique_ptr<SNRManager> mSNRManager;
#endif
    std::unique_ptr<EnhanceBase> mEnhanceHandle;
};

} // namespace sunxi
#endif

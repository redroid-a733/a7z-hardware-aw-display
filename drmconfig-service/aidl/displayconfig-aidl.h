/*
 * Copyright (C) 2024  Allwinnertech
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

#pragma once

#include <aidl/vendor/display/config/BnDisplayConfig2.h>
#include <string>

#include "drm/include/drmHwcProxy.h"
#include "sunxi_hwc_types.h"
#include "hdcp/HdcpManager.h"

namespace aidl {
namespace vendor {
namespace display {
namespace config {

class DrmDisplayConfig : public BnDisplayConfig2 {
public:
    DrmDisplayConfig();
    void setComposer(sunxi::DrmHwcProxy* composer);

    ::ndk::ScopedAStatus backend(std::string* _aidl_return) override;
    ::ndk::ScopedAStatus configHdcp(bool enable, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus dumpDebugInfo(std::string* _aidl_return) override;
    ::ndk::ScopedAStatus forceEinkRefresh(bool rightNow, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus forceRepluginExternalDisplay(int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus get3DLayerMode(int32_t display, ::aidl::vendor::display::config::LayerMode* _aidl_return) override;
    ::ndk::ScopedAStatus getActiveMode(int32_t display, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getAspectRatio(int32_t display, ::aidl::vendor::display::config::AspectRatio* _aidl_return) override;
    ::ndk::ScopedAStatus getAuthorizedStatus(::aidl::vendor::display::config::HdcpAuthorizedStatus* _aidl_return) override;
    ::ndk::ScopedAStatus getConnectedHdcpLevel(::aidl::vendor::display::config::HdcpLevel* _aidl_return) override;
    ::ndk::ScopedAStatus getConnectorInfo(int32_t display, ::aidl::vendor::display::config::DrmConnectorInfo* _aidl_return) override;
    ::ndk::ScopedAStatus getCurrentDataspace(int32_t display, ::aidl::vendor::display::config::Dataspace* _aidl_return) override;
    ::ndk::ScopedAStatus getDataspaceMode(int32_t display, ::aidl::vendor::display::config::Dataspace* _aidl_return) override;
    ::ndk::ScopedAStatus getDisplayPortType(int32_t display, ::aidl::vendor::display::config::DisplayPortType* _aidl_return) override;
    ::ndk::ScopedAStatus getEnhanceComponent(int32_t display, ::aidl::vendor::display::config::EnhanceItem item, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getHDMINativeMode(int32_t display, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getHdmiUserSetting(int32_t display, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getMaxLuminance(int32_t display, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getPixelFormat(int32_t display, ::aidl::vendor::display::config::PixelFormat* _aidl_return) override;
    ::ndk::ScopedAStatus getSNRInfo(int32_t display, ::aidl::vendor::display::config::SNRInfo* _aidl_return) override;
    ::ndk::ScopedAStatus getScreenMargin(int32_t display, ::aidl::vendor::display::config::ScreenMargin* _aidl_return) override;
    ::ndk::ScopedAStatus getSupportedModes(int32_t display, std::vector<int32_t>* _aidl_return) override;
    ::ndk::ScopedAStatus getSupportedPixelFormats(int32_t display, std::vector<::aidl::vendor::display::config::PixelFormat>* _aidl_return) override;
    ::ndk::ScopedAStatus set3DLayerMode(int32_t display, ::aidl::vendor::display::config::LayerMode mode, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setActiveMode(int32_t display, int32_t mode, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setAspectRatio(int32_t display, ::aidl::vendor::display::config::AspectRatio ratio, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setDataspaceMode(int32_t display, ::aidl::vendor::display::config::Dataspace mode, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setDisplayArgs(int32_t display, int32_t cmd1, int32_t cmd2, int32_t data, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setDisplayPortType(int32_t display, ::aidl::vendor::display::config::DisplayPortType type, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setEinkBufferFd(const ::aidl::android::hardware::common::NativeHandle& fd, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setEinkMode(int32_t mode, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setEinkUpdateArea(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setEnhanceComponent(int32_t display, ::aidl::vendor::display::config::EnhanceItem item, int32_t value, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setMaxLuminance(int32_t display, int32_t maxLuminance, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setMode(int32_t display, const ::aidl::vendor::display::config::DrmModeInfo& mode, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setPixelFormat(int32_t display, ::aidl::vendor::display::config::PixelFormat fmt, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setSNRInfo(int32_t display, const ::aidl::vendor::display::config::SNRInfo& snr, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus setScreenMargin(int32_t display, const ::aidl::vendor::display::config::ScreenMargin& margin, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus supported3D(int32_t display, bool* _aidl_return) override;
    ::ndk::ScopedAStatus supportedSNRSetting(int32_t display, bool* _aidl_return) override;
    ::ndk::ScopedAStatus updateEinkRegion(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus writeback(int32_t display, int32_t port, const ::aidl::android::hardware::common::NativeHandle& buffer, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getConnectorPriority(std::vector<DrmPriorityInfo> *_aidl_return) override;
    ::ndk::ScopedAStatus setConnectorPriority(const std::vector<DrmPriorityInfo>& info, int32_t* _aidl_return) override;
    ::ndk::ScopedAStatus getDynamicLogoName(int32_t display, std::string* _aidl_return);
    ::ndk::ScopedAStatus setDynamicLogoName(int32_t display, const std::string& logo, int32_t *_aidl_return);


private:
    void loadDisplayConfig();
    int setColorTemperature(int display, int value);

    sunxi::DrmHwcProxy* mHWComposer;
    sunxi::ColorEnhance mEnhance;
    std::unique_ptr<HdcpManager> mHdcpManager;
};

} // namespace config
} // namespace display
} // namespace vendor
} // namespace aidl


/*
 * Copyright (C) 2023  Allwinnertech
 * Author: SWC-GTD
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

#include <vendor/display/config/1.0/IDisplayConfig.h>
#include <hidl/MQDescriptor.h>
#include <hidl/Status.h>

#include "drm/include/drmHwcProxy.h"
#include "sunxi_hwc_types.h"

namespace vendor {
namespace display {
namespace config {
namespace V1_0 {
namespace implementation {

using ::android::hardware::hidl_array;
using ::android::hardware::hidl_handle;
using ::android::hardware::hidl_memory;
using ::android::hardware::hidl_string;
using ::android::hardware::hidl_vec;
using ::android::hardware::Return;
using ::android::hardware::Void;
using ::android::sp;

struct DrmDisplayConfig: public IDisplayConfig {
    // Methods from ::vendor::display::config::V1_0::IDisplayConfig follow.
    Return<int32_t> setDisplayArgs(int32_t display, int32_t cmd1, int32_t cmd2, int32_t data) override;
    Return<::vendor::display::config::V1_0::DisplayPortType> getDisplayPortType(int32_t display) override;
    Return<int32_t> setDisplayPortType(int32_t display, ::vendor::display::config::V1_0::DisplayPortType type) override;
    Return<void> getActiveMode(int32_t display, getActiveMode_cb _hidl_cb) override;
    Return<int32_t> setActiveMode(int32_t display, uint32_t mode) override;
    Return<void> getSupportedModes(int32_t display, getSupportedModes_cb _hidl_cb) override;
    Return<bool> supported3D(int32_t display) override;
    Return<::vendor::display::config::V1_0::LayerMode> get3DLayerMode(int32_t display) override;
    Return<int32_t> set3DLayerMode(int32_t display, ::vendor::display::config::V1_0::LayerMode mode) override;
    Return<void> getSupportedPixelFormats(int32_t display, getSupportedPixelFormats_cb _hidl_cb) override;
    Return<::vendor::display::config::V1_0::PixelFormat> getPixelFormat(int32_t display) override;
    Return<int32_t> setPixelFormat(int32_t display, ::vendor::display::config::V1_0::PixelFormat fmt) override;
    Return<::vendor::display::config::V1_0::Dataspace> getCurrentDataspace(int32_t display) override;
    Return<::vendor::display::config::V1_0::Dataspace> getDataspaceMode(int32_t display) override;
    Return<int32_t> setDataspaceMode(int32_t display, ::vendor::display::config::V1_0::Dataspace mode) override;
    Return<int32_t> setAspectRatio(int32_t display, ::vendor::display::config::V1_0::AspectRatio ratio) override;
    Return<::vendor::display::config::V1_0::AspectRatio> getAspectRatio(int32_t display) override;
    Return<int32_t> setScreenMargin(int32_t display, const ::vendor::display::config::V1_0::ScreenMargin& margin) override;
    Return<void> getScreenMargin(int32_t display, getScreenMargin_cb _hidl_cb) override;
    Return<int32_t> setDevicePriority(const ::vendor::display::config::V1_0::DevicePriority& priority) override;
    Return<void> getDevicePriority(getDevicePriority_cb _hidl_cb) override;
    Return<int32_t> getEnhanceComponent(int32_t display, ::vendor::display::config::V1_0::EnhanceItem item) override;
    Return<int32_t> setEnhanceComponent(int32_t display, ::vendor::display::config::V1_0::EnhanceItem item, int32_t value) override;
    Return<bool> supportedSNRSetting(int32_t display) override;
    Return<void> getSNRInfo(int32_t display, getSNRInfo_cb _hidl_cb) override;
    Return<int32_t> setSNRInfo(int32_t display, const ::vendor::display::config::V1_0::SNRInfo& snr) override;
    Return<int32_t> configHdcp(bool enable) override;
    Return<::vendor::display::config::V1_0::HdcpLevel> getConnectedHdcpLevel() override;
    Return<::vendor::display::config::V1_0::HdcpAuthorizedStatus> getAuthorizedStatus() override;
    Return<void> dumpDebugInfo(dumpDebugInfo_cb _hidl_cb) override;
    Return<int32_t> getHDMINativeMode(int32_t display) override;
    Return<int32_t> getHdmiUserSetting(int32_t display) override;
    Return<int32_t> forceRepluginExternalDisplay(void) override;
    Return<int32_t> setEinkMode(int32_t mode) override;
    Return<int32_t> setEinkBufferFd(const hidl_handle& fd) override;
    Return<int32_t> updateEinkRegion(int32_t left, int32_t top, int32_t right, int32_t bottom) override;
    Return<int32_t> forceEinkRefresh(bool rightNow) override;
    Return<int32_t> setEinkUpdateArea(int32_t left, int32_t top, int32_t right, int32_t bottom) override;

    Return<int32_t> getMaxLuminance(int32_t display) override;
    Return<int32_t> setMaxLuminance(int32_t display, int32_t maxLuminance) override;
    Return<int32_t> writeback(int32_t display, int32_t port, const hidl_handle& buffer) override;

    Return<void> backend(backend_cb _hidl_cb) override;
    Return<void> getConnectorInfo(int32_t display, getConnectorInfo_cb _hidl_cb) override;
    Return<int32_t> setMode(int32_t display, const ::vendor::display::config::V1_0::DrmModeInfo& mode) override;

    DrmDisplayConfig();
    void setComposer(sunxi::DrmHwcProxy* composer);

private:
    void loadDisplayConfig();
    int setColorTemperature(int display, int value);

    sunxi::DrmHwcProxy* mHWComposer;
    sunxi::ColorEnhance mEnhance;
};

}  // namespace implementation
}  // namespace V1_0
}  // namespace config
}  // namespace display
}  // namespace vendor

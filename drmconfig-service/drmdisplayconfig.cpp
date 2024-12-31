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

#include <android-base/stringprintf.h>
#include <hardware/hwcomposer_defs.h>
#include <sync/sync.h>
#include <ui/GraphicBufferMapper.h>
#include <utils/Errors.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "drmdisplayconfig.h"
#include "drmutils.h"
#include "gamma.h"
#include "log.h"

using android::base::StringPrintf;

namespace vendor {
namespace display {
namespace config {
namespace V1_0 {
namespace implementation {

using ::vendor::display::config::V1_0::AspectRatio;
using ::vendor::display::config::V1_0::Dataspace;
using ::vendor::display::config::V1_0::DisplayPortType;
using ::vendor::display::config::V1_0::EnhanceItem;
using ::vendor::display::config::V1_0::HdcpAuthorizedStatus;
using ::vendor::display::config::V1_0::HdcpLevel;
using ::vendor::display::config::V1_0::LayerMode;
using ::vendor::display::config::V1_0::PixelFormat;
using ::vendor::display::config::V1_0::ScreenMargin;
using ::vendor::display::config::V1_0::SNRInfo;

DrmDisplayConfig::DrmDisplayConfig()
{
    loadDisplayConfig();
}

void DrmDisplayConfig::loadDisplayConfig()
{
    // TODO: load from saved config
    mEnhance.brightness = mEnhance.saturation = mEnhance.contrast = mEnhance.hue = 50;
}

void DrmDisplayConfig::setComposer(sunxi::DrmHwcProxy* composer)
{
    mHWComposer = composer;
}

Return<int32_t> DrmDisplayConfig::setDisplayArgs(int32_t display, int32_t cmd1, int32_t cmd2,
                                                 int32_t data)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " params: 0x" << std::hex << cmd1 << " 0x"
                            << cmd2 << " 0x" << data << std::endl;
    return mHWComposer->setDebugArgs(display, cmd1, cmd2, data);
}

Return<DisplayPortType> DrmDisplayConfig::getDisplayPortType(int32_t display)
{
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(display, &info) == android::OK) {
        return sunxi::drmConnector2dispType(info.connectorType);
    }

    return DisplayPortType::DISPLAY_PORT_NONE;
}

Return<int32_t> DrmDisplayConfig::setDisplayPortType(int32_t display, DisplayPortType type)
{
    return 0;
}

Return<void> DrmDisplayConfig::getActiveMode(int32_t display, getActiveMode_cb _hidl_cb)
{
    _hidl_cb(-1, 0);
    return Void();
}

Return<int32_t> DrmDisplayConfig::setActiveMode(int32_t display, uint32_t mode)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " mode = " << mode << std::endl;
    return 0;
}

Return<void> DrmDisplayConfig::getSupportedModes(int32_t display, getSupportedModes_cb _hidl_cb)
{
    std::vector<uint32_t> tmp;
    hidl_vec<uint32_t> result;
    result.setToExternal(tmp.data(), tmp.size());
    _hidl_cb(result);

    return Void();
}

Return<bool> DrmDisplayConfig::supported3D(int32_t display)
{
    return false;
}

Return<LayerMode> DrmDisplayConfig::get3DLayerMode(int32_t display)
{
    return LayerMode::LAYER_2D_ORIGINAL;
}

Return<int32_t> DrmDisplayConfig::set3DLayerMode(int32_t display, LayerMode mode)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " LayerMode = " << toString(mode)
                            << std::endl;
    return 0;
}

Return<void> DrmDisplayConfig::getSupportedPixelFormats(int32_t display,
                                                        getSupportedPixelFormats_cb _hidl_cb)
{
    std::vector<PixelFormat> tmp;
    hidl_vec<PixelFormat> result;
    result.setToExternal(tmp.data(), tmp.size());
    _hidl_cb(result);

    return Void();
}

Return<PixelFormat> DrmDisplayConfig::getPixelFormat(int32_t display)
{
    return PixelFormat::PIXEL_FORMAT_AUTO;
}

Return<int32_t> DrmDisplayConfig::setPixelFormat(int32_t display, PixelFormat fmt)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " PixelFormat = " << toString(fmt)
                            << std::endl;
    return 0;
}

Return<Dataspace> DrmDisplayConfig::getCurrentDataspace(int32_t display)
{
    return Dataspace::DATASPACE_MODE_SDR;
}

Return<Dataspace> DrmDisplayConfig::getDataspaceMode(int32_t display)
{
    return Dataspace::DATASPACE_MODE_SDR;
}

Return<int32_t> DrmDisplayConfig::setDataspaceMode(int32_t display, Dataspace mode)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " Dataspace = " << toString(mode)
                            << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::setAspectRatio(int32_t display, AspectRatio ratio)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " AspectRatio = " << toString(ratio)
                            << std::endl;
    return 0;
}

Return<AspectRatio> DrmDisplayConfig::getAspectRatio(int32_t display)
{
    return AspectRatio::ASPECT_RATIO_AUTO;
}

Return<int32_t> DrmDisplayConfig::setScreenMargin(int32_t display, const ScreenMargin& margin)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " ScreenMargin = " << toString(margin)
                            << std::endl;
    return 0;
}

Return<void> DrmDisplayConfig::getScreenMargin(int32_t display, getScreenMargin_cb _hidl_cb)
{
    ScreenMargin margin;
    margin.left = 100;
    margin.right = 100;
    margin.top = 100;
    margin.bottom = 100;
    _hidl_cb(margin);

    return Void();
}

Return<int32_t> DrmDisplayConfig::setDevicePriority(const DevicePriority& priority)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<void> DrmDisplayConfig::getDevicePriority(getDevicePriority_cb _hidl_cb)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return Void();
}

Return<int32_t> DrmDisplayConfig::getEnhanceComponent(int32_t display, EnhanceItem item)
{
    return 0;
}

Return<int32_t> DrmDisplayConfig::setEnhanceComponent(int32_t display, EnhanceItem item,
                                                      int32_t value)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " " << toString(item) << " " << value
                            << std::endl;

    int ret = 0;
    uint32_t sRGBWhitePoint = value;

    // drm property range from 0 ~ 100
    value = std::min(value, 100);
    value = std::max(value, 0);

    switch (item) {
        case EnhanceItem::ENHANCE_MODE:
            if (value == 0) {
                sunxi::ColorEnhance defval = {50, 50, 50, 50};
                ret = mHWComposer->setColorEnhance(display, defval);
            }

            DRM_CONFIG_LOG(INFO) << "demo " << value << std::endl;

            ret = mHWComposer->setEnhanceDemo(display, value == 2);
            break;
        case EnhanceItem::ENHANCE_BRIGHT:
            mEnhance.brightness= value;
            ret = mHWComposer->setColorEnhance(display, mEnhance);
            break;
        case EnhanceItem::ENHANCE_CONTRAST:
            mEnhance.contrast = value;
            ret = mHWComposer->setColorEnhance(display, mEnhance);
            break;
        case EnhanceItem::ENHANCE_SATURATION:
            mEnhance.saturation = value;
            ret = mHWComposer->setColorEnhance(display, mEnhance);
            break;
        case EnhanceItem::ENHANCE_COLOR_TEMPERATURE:
            ret = setColorTemperature(display, value);
            break;
        case EnhanceItem::ENHANCE_AISR:
            ret = mHWComposer->setPostprocess(display, value == 1);
            break;
        case EnhanceItem::ENHANCE_sRGB_White_Point:
            DRM_CONFIG_LOG(INFO) << "display: " << display << " white point = 0x" << std::hex
                                 << sRGBWhitePoint << std::endl;
            if (sRGBWhitePoint != 0) {
                uint8_t r = sRGBWhitePoint & 0xff;
                uint8_t g = (sRGBWhitePoint >> 8) & 0xff;
                uint8_t b = (sRGBWhitePoint >> 16) & 0xff;
                hwc_color_t color = {r, g, b, 0xff};
                ret = mHWComposer->setWhitePoint(display, color);
            }
            break;
        default:
            ret = -EINVAL;
            break;
    }

    return ret;
}

int DrmDisplayConfig::setColorTemperature(int display, int value)
{
    constexpr int ColorTemperatureStrengthOffset = 50;
    value -= ColorTemperatureStrengthOffset;

    sunxi::DrmPipeline::Info info;
    if (mHWComposer->getPipelineInfo(display, &info) == android::OK) {
        DRM_CONFIG_LOG(INFO) << "setColorTemperature: " << value
                             << " Gamma lut size: " << info.GammaLutSize << std::endl;
        drm_color_lut* lut = sunxi::createGammaLutByColorTemperature(info.GammaLutSize, value);
        mHWComposer->setGammaLut(display, lut, info.GammaLutSize);
        free(lut);
    }

    return 0;
}

Return<bool> DrmDisplayConfig::supportedSNRSetting(int32_t display)
{
    return false;
}

Return<void> DrmDisplayConfig::getSNRInfo(int32_t display, getSNRInfo_cb _hidl_cb)
{
    SNRInfo info;
    info.mode = SNRFeatureMode::SNR_DISABLE;
    info.y = 0;
    info.u = 0;
    info.v = 0;
    _hidl_cb(0, info);

    return Void();
}

Return<int32_t> DrmDisplayConfig::setSNRInfo(int32_t display,
                                             const ::vendor::display::config::V1_0::SNRInfo& snr)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " SNRInfo " << toString(snr) << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::configHdcp(bool enable)
{
    DRM_CONFIG_LOG(VERBOSE) << "HDCP " << enable << std::endl;
    return 0;
}

Return<::vendor::display::config::V1_0::HdcpLevel> DrmDisplayConfig::getConnectedHdcpLevel()
{
    return HdcpLevel::HDCP_NONE;
}

Return<::vendor::display::config::V1_0::HdcpAuthorizedStatus>
DrmDisplayConfig::getAuthorizedStatus()
{
    return HdcpAuthorizedStatus::UN_AUTHORIZED;
}

Return<void> DrmDisplayConfig::dumpDebugInfo(dumpDebugInfo_cb _hidl_cb)
{
    std::string buf{"DrmDisplayConfig: V0.1\n"};
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(HWC_DISPLAY_PRIMARY, &info) == android::OK) {
        buf += StringPrintf(" PRIMARY:\n");
        buf += StringPrintf("         type - %s\n", toString(sunxi::drmConnector2dispType(info.connectorType)).c_str());
        buf += StringPrintf("         size - %dx%d\n", info.width, info.height);
        buf += StringPrintf("  refreshRate - %5.2f\n", info.refreshRate);
        buf += StringPrintf("   connection - %d\n", info.status);
    }

    hidl_string buf_reply(buf.data(), buf.size());
    _hidl_cb(buf_reply);

    return Void();
}

Return<int32_t> DrmDisplayConfig::getHDMINativeMode(int32_t display)
{
    return 0;
}

Return<int32_t> DrmDisplayConfig::getHdmiUserSetting(int32_t display)
{
    return 0;
}

Return<int32_t> DrmDisplayConfig::forceRepluginExternalDisplay(void)
{
    return 0;
}

Return<int32_t> DrmDisplayConfig::setEinkMode(int32_t mode)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::setEinkBufferFd(const hidl_handle& fd)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::updateEinkRegion(int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::forceEinkRefresh(bool rightNow)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::setEinkUpdateArea(int32_t left, int32_t top, int32_t right, int32_t bottom)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}


Return<int32_t> DrmDisplayConfig::getMaxLuminance(int32_t display)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::setMaxLuminance(int32_t display, int32_t maxLuminance)
{
    DRM_CONFIG_LOG(WARNING) << "TODO" << std::endl;
    return 0;
}

Return<int32_t> DrmDisplayConfig::writeback(
        int32_t display, int32_t port, const hidl_handle& buffer)
{
    auto& mapper = android::GraphicBufferMapper::get();
    const native_handle_t* rawHandle = buffer.getNativeHandle();
    const native_handle_t* outBufferHandle = nullptr;

    if (!rawHandle || (!rawHandle->numFds && !rawHandle->numInts)) {
        return android::BAD_VALUE;
    }

#if PLATFORM_SDK_VERSION <= 33
    int fence = -1;
    (void)mapper;
    (void)outBufferHandle;
    mHWComposer->writeback(display, rawHandle, &fence);
    sync_wait(fence, 500);
    close(fence);
    return android::OK;
#else
    android::status_t status = mapper.importBufferNoValidate(rawHandle, &outBufferHandle);
    if (status == android::OK) {
        int fence = -1;
        mHWComposer->writeback(display, outBufferHandle, &fence);
        sync_wait(fence, 500);
        close(fence);
        mapper.freeBuffer(outBufferHandle);
        return android::OK;
    }
#endif

    return android::BAD_VALUE;
}

Return<void> DrmDisplayConfig::backend(backend_cb _hidl_cb)
{
    hidl_string backend_name("DRM/KMS");

    _hidl_cb(backend_name);
    return Void();
}

Return<void> DrmDisplayConfig::getConnectorInfo(int32_t display, getConnectorInfo_cb _hidl_cb)
{
    DrmConnectorInfo connectorInfo;
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(display, &info) != android::OK) {
        DRM_CONFIG_LOG(WARNING) << "getPipelineInfo failure" << std::endl;
        _hidl_cb(-1, connectorInfo);
        return Void();
    }

    connectorInfo.type = info.connectorType;
    connectorInfo.connected = info.status;
    connectorInfo.currentModeId = info.modeId;

    std::vector<DrmModeInfo> modes;
    std::vector<sunxi::DrmMode> supported = mHWComposer->getSupportedModes(display);
    modes.reserve(supported.size());

    for (auto& s : supported) {
        DrmModeInfo m;
        m.clock = s.clock;
        m.hdisplay = s.hdisplay;
        m.hsync_start = s.hsync_start;
        m.hsync_end = s.hsync_end;
        m.htotal = s.htotal;
        m.hskew = s.hskew;
        m.vdisplay = s.vdisplay;
        m.vsync_start = s.vsync_start;
        m.vsync_end = s.vsync_end;
        m.vtotal = s.vtotal;
        m.vscan = s.vscan;
        m.vrefresh = s.vrefresh;
        m.flags = s.flags;
        m.type = s.type;
        m.name = s.name;
        m.id = s.getBlobId();
        modes.push_back(m);
    }
    connectorInfo.supportedModes = modes;

    _hidl_cb(0, connectorInfo);
    return Void();
}

Return<int32_t> DrmDisplayConfig::setMode(
        int32_t display, const ::vendor::display::config::V1_0::DrmModeInfo& mode)
{
    return mHWComposer->setMode(display, mode.id, nullptr);
}

}  // namespace implementation
}  // namespace V1_0
}  // namespace config
}  // namespace display
}  // namespace vendor

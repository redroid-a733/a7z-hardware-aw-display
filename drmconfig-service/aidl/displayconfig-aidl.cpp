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

#include <aidlcommonsupport/NativeHandle.h>
#include <android-base/stringprintf.h>
#include <hardware/hwcomposer_defs.h>
#include <sync/sync.h>
#include <ui/GraphicBufferMapper.h>
#include <utils/Errors.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "../gamma.h"
#include "../log.h"

#include "displayconfig-aidl.h"
#include "misc.h"
#ifdef HWC_DISPPARAM_SUPPORTED
#include "displayParameter.h"
#endif

#define AUTO_MODE (255)

using android::base::StringPrintf;

namespace aidl {
namespace vendor {
namespace display {
namespace config {

DrmDisplayConfig::DrmDisplayConfig()
    : mHWComposer(nullptr),
      mHdcpManager(nullptr)
{
    loadDisplayConfig();

    if (mHdcpManager == nullptr) {
        mHdcpManager = std::make_unique<HdcpManager>();
    }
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

::ndk::ScopedAStatus DrmDisplayConfig::setDisplayArgs(
        int32_t display, int32_t cmd1, int32_t cmd2, int32_t data, int32_t* _aidl_return)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " params: 0x" << std::hex << cmd1 << " 0x"
                            << cmd2 << " 0x" << data << std::endl;
    *_aidl_return = mHWComposer->setDebugArgs(display, cmd1, cmd2, data);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getDisplayPortType(
        int32_t display, DisplayPortType* _aidl_return)
{
    sunxi::DrmPipeline::Info info;

    *_aidl_return = DisplayPortType::DISPLAY_PORT_NONE;
    if (mHWComposer->getPipelineInfo(display, &info) == ::android::OK) {
        *_aidl_return = sunxi::drmConnector2PortType(info.connectorType);
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::backend(std::string* _aidl_return)
{
    if (!_aidl_return)
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

    _aidl_return->assign("DRM/KMS");
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::dumpDebugInfo(std::string* _aidl_return)
{
    std::string buf{"DrmDisplayConfig: V0.1\n"};
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(HWC_DISPLAY_PRIMARY, &info) == ::android::OK) {
        buf += StringPrintf(" PRIMARY:\n");
        buf += StringPrintf("         type - %s\n", toString(sunxi::drmConnector2PortType(info.connectorType)).c_str());
        buf += StringPrintf("         size - %dx%d\n", info.width, info.height);
        buf += StringPrintf("  refreshRate - %5.2f\n", info.refreshRate);
        buf += StringPrintf("   connection - %d\n", info.status);
    }

    *_aidl_return = buf;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::forceEinkRefresh(bool rightNow, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

::ndk::ScopedAStatus DrmDisplayConfig::forceRepluginExternalDisplay(int32_t* _aidl_return)
{
    *_aidl_return = mHWComposer->forceRepluginExternalDisplay();
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setActiveMode(
        int32_t display, int32_t mode, int32_t* _aidl_return)
{
    std::vector<sunxi::DrmMode> supported = mHWComposer->getSupportedModes(display);
    int blobId;

    if (mode == AUTO_MODE) {
        /* TODO: support native mode setup */
        blobId = getMaxScreenSizeBlobId(supported);

        *_aidl_return = mHWComposer->setMode(display, blobId, nullptr);
        goto UPDATE_TO_FILE;
    } else {
        for (auto& s : supported) {
            /* disp2 mode -> drm mode */
            if (dispModeMatchDrmMode(mode, s)) {
                blobId = s.getBlobId();
                *_aidl_return = mHWComposer->setMode(display, blobId, nullptr);
                goto UPDATE_TO_FILE;
            }
        }
    }
    return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);

UPDATE_TO_FILE:
#ifdef HWC_DISPPARAM_SUPPORTED
    sunxi::DrmPipeline::Info info;
    if (mHWComposer->getPipelineInfo(display, &info) == ::android::OK) {
        sunxi::ConnectorParameter connector;

        int ret = sunxi::displayParameter::getMutableInstance().readConnectorParameter(
                info.connectorType, info.hwId, &connector);
        if (ret) {
            DRM_CONFIG_LOG(ERROR) << "readConnectorParameter error!" << std::endl;
        }

        for (auto& s : supported) {
            if (s.getBlobId() == blobId) {
                drmModeModeInfo modeInfo = s.getModeInfo();
                memcpy(&connector.info, &modeInfo, sizeof(connector.info));
                break;
            }
        }

        ret = sunxi::displayParameter::getMutableInstance().writeScreenParameter(
                info.connectorType, info.hwId,
                [&](sunxi::ScreenParameter& screenParam){
                    screenParam.connector.info = connector.info;
                    screenParam.connector.mode = mode;
                });
        if (ret) {
            DRM_CONFIG_LOG(ERROR) << "mode: writeConnectorParameter error!" << std::endl;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
    } else {
        DRM_CONFIG_LOG(ERROR) << "mode: getPipelineInfo error!" << std::endl;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }
#endif
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getActiveMode(int32_t display, int32_t* _aidl_return)
{
    sunxi::DrmPipeline::Info info;
    *_aidl_return = -1;

    if (mHWComposer->getPipelineInfo(display, &info) != ::android::OK) {
        DRM_CONFIG_LOG(WARNING) << "getPipelineInfo failure" << std::endl;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }

    std::vector<sunxi::DrmMode> supported = mHWComposer->getSupportedModes(display);
    for (auto& s : supported) {
        if (info.modeId == s.getBlobId()) {
            *_aidl_return = drmMode2DispMode(s);
            return ::ndk::ScopedAStatus::ok();
        }
    }

    return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
}

::ndk::ScopedAStatus DrmDisplayConfig::getSupportedModes(
        int32_t display, std::vector<int32_t>* _aidl_return)
{
    std::vector<int32_t>* p = _aidl_return;
    p->clear();

    std::vector<sunxi::DrmMode> supported = mHWComposer->getSupportedModes(display);

    p->reserve(supported.size());
    for (auto& s : supported) {
        /* drm mode -> disp2 mode */
        int mode = drmMode2DispMode(s);
        if (mode < 0)
            continue;

        if (std::find(p->begin(), p->end(), mode) == p->end())
            p->push_back(mode);
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::supported3D(int32_t display, bool* _aidl_return)
{
    *_aidl_return = false;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::get3DLayerMode(int32_t display, LayerMode* _aidl_return)
{
    // TODO
    *_aidl_return = LayerMode::LAYER_2D_ORIGINAL;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::set3DLayerMode(
        int32_t display, LayerMode mode, int32_t* _aidl_return)
{
    // TODO
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " LayerMode = " << toString(mode)
                            << std::endl;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getSupportedPixelFormats(
        int32_t display, std::vector<PixelFormat>* _aidl_return)
{
    std::vector<PixelFormat> *p = _aidl_return;
    std::map<std::string, uint64_t> bitmask;
    mHWComposer->getPixelFormatBitMasks(display, bitmask);

    int pixelFormats = mHWComposer->getSupportedPixelFormats(display);

    p->clear();
    p->push_back(PixelFormat::PIXEL_FORMAT_AUTO);

    for (const auto& mask : bitmask) {
        if (pixelFormats & (0x1 << mask.second)) {
            PixelFormat pixelFormat = sunxi::drmMaskName2PixelFormat(mask.first);

            if (std::find(p->begin(), p->end(), pixelFormat) == p->end())
                p->push_back(pixelFormat);
        }
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getPixelFormat(int32_t display, PixelFormat* _aidl_return)
{
    std::map<std::string, uint64_t> bitmask;
    mHWComposer->getPixelFormatBitMasks(display, bitmask);

    int pixelFormat = mHWComposer->getPixelFormat(display);

    for (const auto& mask : bitmask) {
        if (pixelFormat & (0x1 << mask.second)) {
            *_aidl_return = sunxi::drmMaskName2PixelFormat(mask.first);
            break;
        }
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setPixelFormat(
        int32_t display, PixelFormat fmt, int32_t* _aidl_return)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " PixelFormat = " << toString(fmt)
                            << std::endl;

    if (fmt == PixelFormat::PIXEL_FORMAT_AUTO) {
        /* TODO */
        *_aidl_return = 0;
    } else {
        std::map<std::string, uint64_t> bitmask;
        mHWComposer->getPixelFormatBitMasks(display, bitmask);

        const std::string name = sunxi::PixelFormat2DrmMaskName(fmt);

        auto it = bitmask.find(name);
        if (it == bitmask.end()) {
            *_aidl_return = -1;
            DRM_CONFIG_LOG(WARNING) << "Unsupport PixelFormat: " << toString(fmt) << std::endl;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }

        int pixelFormat = (0x1 << it->second);
        DRM_CONFIG_LOG(VERBOSE) << "setPixelFormat: " << pixelFormat << std::endl;
        *_aidl_return = mHWComposer->setPixelFormat(display, pixelFormat);
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getAspectRatio(int32_t display, AspectRatio* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

::ndk::ScopedAStatus DrmDisplayConfig::configHdcp(bool enable, int32_t* _aidl_return)
{
    *_aidl_return = -1;
    if (mHdcpManager)
        *_aidl_return = mHdcpManager->configHdcp(enable);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getAuthorizedStatus(HdcpAuthorizedStatus* _aidl_return)
{
    *_aidl_return = HdcpAuthorizedStatus::ERROR;
    if (mHdcpManager) {
        HdcpManager::HdcpAuthorizedStatus status = mHdcpManager->getAuthorizedStatus();

        if (status == HdcpManager::HdcpAuthorizedStatus::UN_AUTHORIZED)
            *_aidl_return = HdcpAuthorizedStatus::UN_AUTHORIZED;
        else if (status == HdcpManager::HdcpAuthorizedStatus::AUTHORIZED)
            *_aidl_return = HdcpAuthorizedStatus::AUTHORIZED;
        else
            *_aidl_return = HdcpAuthorizedStatus::ERROR;
    }
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getConnectedHdcpLevel(HdcpLevel* _aidl_return)
{
    *_aidl_return = HdcpLevel::HDCP_UNKNOWN;
    if (mHdcpManager) {
        HdcpManager::HdcpLevel level = mHdcpManager->getConnectedHdcpLevel();

        if (level == HdcpManager::HdcpLevel::HDCP_V1)
            *_aidl_return = HdcpLevel::HDCP_V1;
        else if (level == HdcpManager::HdcpLevel::HDCP_V2_2)
            *_aidl_return = HdcpLevel::HDCP_V2_2;
        else
            *_aidl_return = HdcpLevel::HDCP_UNKNOWN;
    }
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getConnectorInfo(
        int32_t display, DrmConnectorInfo* _aidl_return)
{
    DrmConnectorInfo* p = _aidl_return;
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(display, &info) != ::android::OK) {
        DRM_CONFIG_LOG(WARNING) << "getPipelineInfo failure" << std::endl;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }

    p->type = info.connectorType;
    p->connected = info.status;
    p->currentModeId = info.modeId;

    std::vector<DrmModeInfo> modes;
    std::vector<sunxi::DrmMode> supported = mHWComposer->getSupportedModes(display);
    modes.reserve(supported.size());

    for (auto& s : supported) {
        DrmModeInfo m;
        drmModeModeInfo modeInfo = s.getModeInfo();
        m.clock = modeInfo.clock;
        m.hdisplay = modeInfo.hdisplay;
        m.hsync_start = modeInfo.hsync_start;
        m.hsync_end = modeInfo.hsync_end;
        m.htotal = modeInfo.htotal;
        m.hskew = modeInfo.hskew;
        m.vdisplay = modeInfo.vdisplay;
        m.vsync_start = modeInfo.vsync_start;
        m.vsync_end = modeInfo.vsync_end;
        m.vtotal = modeInfo.vtotal;
        m.vscan = modeInfo.vscan;
        m.vrefresh = modeInfo.vrefresh;
        m.flags = modeInfo.flags;
        m.type = modeInfo.type;
        m.name = modeInfo.name;
        m.id = s.getBlobId();
        modes.push_back(m);
    }
    p->supportedModes.swap(modes);

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getCurrentDataspace(int32_t display, Dataspace* _aidl_return)
{
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getDataspaceMode(int32_t display, Dataspace* _aidl_return)
{
    std::map<std::string, uint64_t> bitmask;
    mHWComposer->getDynamicRangeBitMasks(display, bitmask);

    int dynamicRange = mHWComposer->getDynamicRange(display);

    for (const auto& mask : bitmask) {
        if (dynamicRange & (0x1 << mask.second)) {
            *_aidl_return = sunxi::drmMaskName2Dataspace(mask.first);
            break;
        }
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setDataspaceMode(int32_t display, Dataspace mode,
                                                        int32_t* _aidl_return)
{
    DRM_CONFIG_LOG(VERBOSE) << "display: " << display << " Dataspace = " << toString(mode)
                            << std::endl;

    if (mode == Dataspace::DATASPACE_MODE_AUTO) {
        /* TODO */
        *_aidl_return = 0;
    } else {
        std::map<std::string, uint64_t> bitmask;
        mHWComposer->getDynamicRangeBitMasks(display, bitmask);

        const std::string name = sunxi::dataspace2DrmMaskName(mode);

        auto it = bitmask.find(name);
        if (it == bitmask.end()) {
            *_aidl_return = -1;
            DRM_CONFIG_LOG(WARNING) << "Unsupport Dataspace: " << toString(mode) << std::endl;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }

        int dynamicRange = (0x1 << it->second);
        DRM_CONFIG_LOG(VERBOSE) << "dynamicRange: " << dynamicRange << std::endl;
        *_aidl_return = mHWComposer->setDynamicRange(display, dynamicRange);
    }

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getEnhanceComponent(int32_t display, EnhanceItem item, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::getHDMINativeMode(int32_t display, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::getHdmiUserSetting(int32_t display, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::getMaxLuminance(int32_t display, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::getSNRInfo(int32_t display, SNRInfo* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

::ndk::ScopedAStatus DrmDisplayConfig::getScreenMargin(int32_t display, ScreenMargin* _aidl_return)
{
    mHWComposer->getMargin(display, &_aidl_return->left, &_aidl_return->right,
                           &_aidl_return->top, &_aidl_return->bottom);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setAspectRatio(int32_t display, AspectRatio ratio, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::setDisplayPortType(int32_t display, DisplayPortType type, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::setEinkBufferFd(const ::aidl::android::hardware::common::NativeHandle& fd, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::setEinkMode(int32_t mode, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::setEinkUpdateArea(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

int DrmDisplayConfig::setColorTemperature(int display, int value)
{
    constexpr int ColorTemperatureStrengthOffset = 50;
    value -= ColorTemperatureStrengthOffset;

    sunxi::DrmPipeline::Info info;
    if (mHWComposer->getPipelineInfo(display, &info) == ::android::OK) {
        DRM_CONFIG_LOG(INFO) << "setColorTemperature: " << value
                             << " Gamma lut size: " << info.GammaLutSize << std::endl;
        drm_color_lut* lut = sunxi::createGammaLutByColorTemperature(info.GammaLutSize, value);
        mHWComposer->setGammaLut(display, lut, info.GammaLutSize);
        free(lut);
    }

    return 0;
}

::ndk::ScopedAStatus DrmDisplayConfig::setEnhanceComponent(
        int32_t display, EnhanceItem item, int32_t value, int32_t* _aidl_return)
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
            mEnhance.brightness = value;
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
        case EnhanceItem::ENHANCE_SMART_BACKLIGHT:
            if (value == 0) {
                ret |= mHWComposer->setSmartBacklight(display, 0);
                ret |= mHWComposer->setSmartBacklightDemo(display, 0);
            } else if (value == 1 || value == 2) {
                ret |= mHWComposer->setSmartBacklight(display, 1);
                ret |= mHWComposer->setSmartBacklightDemo(display, value == 2);
            }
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

    *_aidl_return = ret;
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setMaxLuminance(int32_t display, int32_t maxLuminance, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::setSNRInfo(int32_t display, const SNRInfo& snr, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

::ndk::ScopedAStatus DrmDisplayConfig::setScreenMargin(int32_t display, const ScreenMargin& margin, int32_t* _aidl_return)
{
    *_aidl_return = mHWComposer->setMargin(display, margin.left, margin.right,
                                           margin.top, margin.bottom);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::supportedSNRSetting(int32_t display, bool* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }
::ndk::ScopedAStatus DrmDisplayConfig::updateEinkRegion(int32_t left, int32_t top, int32_t right, int32_t bottom, int32_t* _aidl_return) { return ::ndk::ScopedAStatus::ok(); }

::ndk::ScopedAStatus DrmDisplayConfig::setMode(
        int32_t display, const DrmModeInfo& mode, int32_t* _aidl_return)
{
    *_aidl_return = mHWComposer->setMode(display, mode.id, nullptr);
    return ::ndk::ScopedAStatus::ok();
}

/*
 * use UniqueNativeHandle to host the native_handle_t return by ::android::makeFromAidl
 * we just call native_handle_delete() without native_handle_close() when UniqueNativeHandle
 * destroy, because the native_handle_t return by ::android::makeFromAidl do not has the ownship of
 * the fds.
 */
struct native_handle_deleter {
    void operator()(native_handle_t* handle) { native_handle_delete(handle); }
};
using UniqueNativeHandle = std::unique_ptr<native_handle_t, native_handle_deleter>;

::ndk::ScopedAStatus DrmDisplayConfig::writeback(int32_t display, int32_t port,
        const ::aidl::android::hardware::common::NativeHandle& buffer, int32_t* _aidl_return)
{
    auto& mapper = ::android::GraphicBufferMapper::get();

    const native_handle_t* outBufferHandle = nullptr;
    UniqueNativeHandle rawHandle = nullptr;
    rawHandle.reset(::android::makeFromAidl(buffer));

    if (!rawHandle || (!rawHandle->numFds && !rawHandle->numInts)) {
        *_aidl_return = ::android::BAD_VALUE;
        return ::ndk::ScopedAStatus::ok();
    }

#if PLATFORM_SDK_VERSION <= 33
    int fence = -1;
    (void)mapper;
    (void)outBufferHandle;
    mHWComposer->writeback(display, rawHandle.get(), &fence);
    sync_wait(fence, 500);
    close(fence);
    *_aidl_return = 0;
#else
    ::android::status_t status = mapper.importBufferNoValidate(rawHandle.get(), &outBufferHandle);
    if (status == ::android::OK) {
        int fence = -1;
        mHWComposer->writeback(display, outBufferHandle, &fence);
        sync_wait(fence, 500);
        close(fence);
        mapper.freeBuffer(outBufferHandle);
        *_aidl_return = status;
    }
#endif

    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getConnectorPriority(std::vector<DrmPriorityInfo> *_aidl_return)
{
    std::vector<sunxi::DrmHwcProxy::DrmPriorityInfo> infos;
    mHWComposer->getConnectorPriority(infos);

    for (auto it = infos.begin(); it != infos.end(); it++) {
            DrmPriorityInfo info;
            info.connectorType = it->connectorType;
            info.connectorId = it->connectorId;
            info.priority = it->priority;
            _aidl_return->push_back(info);
    }
    std::sort(_aidl_return->begin(), _aidl_return->end(),
            [](DrmPriorityInfo a, DrmPriorityInfo b) { return a.priority > b.priority; });
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setConnectorPriority(const std::vector<DrmPriorityInfo>& info, int32_t* _aidl_return)
{
    /* The priority value must be unique. */
    std::set<int> priority;
    for (auto it = info.begin(); it != info.end(); it++) {
        if (priority.find(it->priority) != priority.end()) {
            DRM_CONFIG_LOG(ERROR) << "setConnectorPriority: type: " << it->connectorType << " id: " <<
                it->connectorId << " priorty: " << it->priority << " exists!!!" << std::endl;
            *_aidl_return = ::android::BAD_VALUE;
            return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
        priority.insert(it->priority);
    }

    std::vector<sunxi::DrmHwcProxy::DrmPriorityInfo> pinfo;
    for (auto it = info.begin(); it != info.end(); it++) {
            sunxi::DrmHwcProxy::DrmPriorityInfo tmp;
            tmp.connectorType = it->connectorType;
            tmp.connectorId = it->connectorId;
            tmp.priority = it->priority;
            pinfo.push_back(tmp);
#ifdef HWC_DISPPARAM_SUPPORTED
            sunxi::displayParameter::getMutableInstance().writeScreenParameter(
                    it->connectorType, it->connectorId,
                    [&](sunxi::ScreenParameter& screenParam){
                        screenParam.connector.priority = it->priority;
                    });
#endif
    }
    mHWComposer->setConnectorPriority(pinfo);

    *_aidl_return = mHWComposer->forceRefreshDisplay();
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::getDynamicLogoName(int32_t display, std::string* _aidl_return)
{
    *_aidl_return = mHWComposer->getDynamicLogoName(display);
    return ::ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus DrmDisplayConfig::setDynamicLogoName(int32_t display, const std::string& logo, int32_t *_aidl_return)
{
    DRM_CONFIG_LOG(INFO) << "set display: " << display << " logo: " << logo << std::endl;

    *_aidl_return = mHWComposer->setDynamicLogoName(display, logo);

#ifdef HWC_DISPPARAM_SUPPORTED
    sunxi::DrmPipeline::Info info;

    if (mHWComposer->getPipelineInfo(display, &info) != ::android::OK) {
        DRM_CONFIG_LOG(WARNING) << "getPipelineInfo failure!" << std::endl;
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }

    sunxi::displayParameter::getMutableInstance().writeScreenParameter(
            info.connectorType, info.hwId,
            [&](sunxi::ScreenParameter& screenParam){
                std::copy(logo.begin(),
                          logo.begin() + sizeof(screenParam.connector.logo) - 1,
                          screenParam.connector.logo);
            });
#endif
    return ::ndk::ScopedAStatus::ok();
}

} // namespace config
} // namespace display
} // namespace vendor
} // namespace aidl


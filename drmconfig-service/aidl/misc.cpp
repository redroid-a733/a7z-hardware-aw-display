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

#include "misc.h"
#include "log.h"

#include <drm_mode.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "hardware/sunxi_display2.h"

using ::aidl::vendor::display::config::DisplayPortType;
using ::aidl::vendor::display::config::PixelFormat;
using ::aidl::vendor::display::config::Dataspace;

namespace sunxi {

struct DrmConnectorTypeInfo {
    int connector;
    DisplayPortType dispPortType;
    const char* name;
};

#define _DRM_CONNECTOR_TYPE_INFO(connector_, type_) \
    { .connector = connector_, .dispPortType = type_, .name = #connector_, }

static const DrmConnectorTypeInfo drmconnectorTypeInfos[] = {
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_Unknown    , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_VGA        , DisplayPortType::DISPLAY_PORT_VGA ),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DVII       , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DVID       , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DVIA       , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_Composite  , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_SVIDEO     , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_LVDS       , DisplayPortType::DISPLAY_PORT_LCD ),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_Component  , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_9PinDIN    , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DisplayPort, DisplayPortType::DISPLAY_PORT_DP  ),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_HDMIA      , DisplayPortType::DISPLAY_PORT_HDMI),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_HDMIB      , DisplayPortType::DISPLAY_PORT_HDMI),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_TV         , DisplayPortType::DISPLAY_PORT_CVBS),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_eDP        , DisplayPortType::DISPLAY_PORT_EDP ),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_VIRTUAL    , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DSI        , DisplayPortType::DISPLAY_PORT_LCD ),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_DPI        , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_WRITEBACK  , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_SPI        , DisplayPortType::DISPLAY_PORT_NONE),
        _DRM_CONNECTOR_TYPE_INFO(DRM_MODE_CONNECTOR_USB        , DisplayPortType::DISPLAY_PORT_NONE),
};

DisplayPortType drmConnector2PortType(int type)
{
    for (size_t i = 0; i < ARRAY_SIZE(drmconnectorTypeInfos); i++) {
        if (drmconnectorTypeInfos[i].connector == type)
            return drmconnectorTypeInfos[i].dispPortType;
    }
    return DisplayPortType::DISPLAY_PORT_NONE;
}

struct DispModeInfo {
    int dispMode;
    uint16_t hdisplay;
    uint16_t vdisplay;
    uint32_t vrefresh;
    bool interlace;
    const char* name;
};

#define _DISP_MODE_INFO(dispMode_, hdisplay_, vdisplay_, vrefresh_, interlace_) \
    { .dispMode = dispMode_, .hdisplay = hdisplay_, .vdisplay = vdisplay_, \
      .vrefresh = vrefresh_, .interlace = interlace_, .name = #dispMode_, \
    }

static const DispModeInfo displayModeInfos[] = {
    _DISP_MODE_INFO(DISP_TV_MOD_480I            , 720, 480, 60, true),
    _DISP_MODE_INFO(DISP_TV_MOD_576I            , 720, 576, 50, true),
    _DISP_MODE_INFO(DISP_TV_MOD_480P            , 720, 480, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_576P            , 720, 576, 50, false),
    _DISP_MODE_INFO(DISP_TV_MOD_720P_50HZ       , 1280, 720, 50, false),
    _DISP_MODE_INFO(DISP_TV_MOD_720P_60HZ       , 1280, 720, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1080I_50HZ      , 1920, 1080, 50, true),
    _DISP_MODE_INFO(DISP_TV_MOD_1080I_60HZ      , 1920, 1080, 60, true),
    _DISP_MODE_INFO(DISP_TV_MOD_1080P_24HZ      , 1920, 1080, 24, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1080P_50HZ      , 1920, 1080, 50, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1080P_60HZ      , 1920, 1080, 60, false),
    // _DISP_MODE_INFO(DISP_TV_MOD_1080P_24HZ_3D_FP,),
    // _DISP_MODE_INFO(DISP_TV_MOD_720P_50HZ_3D_FP ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_720P_60HZ_3D_FP ,),
    _DISP_MODE_INFO(DISP_TV_MOD_1080P_25HZ      , 1920, 1080, 25, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1080P_30HZ      , 1920, 1080, 30, false),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL             ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL_SVIDEO      ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_NTSC            ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_NTSC_SVIDEO     ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL_M           ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL_M_SVIDEO    ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL_NC          ,),
    // _DISP_MODE_INFO(DISP_TV_MOD_PAL_NC_SVIDEO   ,),
    _DISP_MODE_INFO(DISP_TV_MOD_3840_2160P_30HZ , 3840, 2160, 30, false),
    _DISP_MODE_INFO(DISP_TV_MOD_3840_2160P_25HZ , 3840, 2160, 25, false),
    _DISP_MODE_INFO(DISP_TV_MOD_3840_2160P_24HZ , 3840, 2160, 24, false),
    _DISP_MODE_INFO(DISP_TV_MOD_4096_2160P_24HZ , 4096, 2160, 24, false),
    _DISP_MODE_INFO(DISP_TV_MOD_4096_2160P_25HZ , 4096, 2160, 25, false),
    _DISP_MODE_INFO(DISP_TV_MOD_4096_2160P_30HZ , 4096, 2160, 30, false),
    _DISP_MODE_INFO(DISP_TV_MOD_3840_2160P_60HZ , 3840, 2160, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_4096_2160P_60HZ , 4096, 2160, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_3840_2160P_50HZ , 3840, 2160, 50, false),
    _DISP_MODE_INFO(DISP_TV_MOD_4096_2160P_50HZ , 4096, 2160, 50, false),
    _DISP_MODE_INFO(DISP_TV_MOD_2560_1440P_60HZ , 2560, 1440, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1440_2560P_70HZ , 1440, 2560, 70, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1080_1920P_60HZ , 1080, 1920, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1280_1024P_60HZ , 1280, 1024, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1024_768P_60HZ  , 1024, 768, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_900_540P_60HZ   , 900, 540, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_1920_720P_60HZ  , 1920, 720, 60, false),
    _DISP_MODE_INFO(DISP_TV_MOD_2560_1600P_60HZ , 2560, 1600, 60, false),
};

int drmMode2DispMode(const DrmMode& mode)
{
    drmModeModeInfo modeInfo = mode.getModeInfo();

    for (size_t i = 0; i < ARRAY_SIZE(displayModeInfos); i++) {
        if (modeInfo.hdisplay == displayModeInfos[i].hdisplay &&
            modeInfo.vdisplay == displayModeInfos[i].vdisplay &&
            modeInfo.vrefresh == displayModeInfos[i].vrefresh &&
            !!(modeInfo.flags & DRM_MODE_FLAG_INTERLACE) == displayModeInfos[i].interlace)
            return displayModeInfos[i].dispMode;
    }

    DRM_CONFIG_LOG(WARNING) << "Unkonw drmMode: " << \
    " blobId: " << mode.getBlobId() << \
    " hdisplay: " << modeInfo.hdisplay << " vdisplay: " << modeInfo.vdisplay << \
    " vrefresh: " << modeInfo.vrefresh << " flags: " << modeInfo.flags << std::endl;
    return -1;
}

int drmMode2DispMode(const drmModeModeInfo& info)
{
    for (size_t i = 0; i < ARRAY_SIZE(displayModeInfos); i++) {
        if (info.hdisplay == displayModeInfos[i].hdisplay &&
            info.vdisplay == displayModeInfos[i].vdisplay &&
            info.vrefresh == displayModeInfos[i].vrefresh &&
            !!(info.flags & DRM_MODE_FLAG_INTERLACE) == displayModeInfos[i].interlace)
            return displayModeInfos[i].dispMode;
    }

    DRM_CONFIG_LOG(WARNING) << "Unkonw drmInfo: " << \
    " hdisplay: " << info.hdisplay << " vdisplay: " << info.vdisplay << \
    " vrefresh: " << info.vrefresh << " flags: " << info.flags << std::endl;
    return -1;
}

int dispModeMatchDrmMode(int dispMode, const DrmMode& mode)
{
    drmModeModeInfo modeInfo = mode.getModeInfo();

    for (size_t i = 0; i < ARRAY_SIZE(displayModeInfos); i++) {
        if (dispMode == displayModeInfos[i].dispMode &&
            modeInfo.hdisplay == displayModeInfos[i].hdisplay &&
            modeInfo.vdisplay == displayModeInfos[i].vdisplay &&
            modeInfo.vrefresh == displayModeInfos[i].vrefresh &&
            !!(modeInfo.flags & DRM_MODE_FLAG_INTERLACE) == displayModeInfos[i].interlace)
            return true;

    }
    return false;
}

int getMaxScreenSizeBlobId(std::vector<DrmMode>& modes)
{
    uint16_t hdisplay = 0;
    uint16_t vdisplay = 0;
    int blobId = 0;

    for (auto& mode : modes) {
        drmModeModeInfo modeInfo = mode.getModeInfo();
        if ((modeInfo.hdisplay > hdisplay && modeInfo.hdisplay <= 4096) ||
            (modeInfo.vdisplay > vdisplay && modeInfo.vdisplay <= 2160)) {
            hdisplay = modeInfo.hdisplay;
            vdisplay = modeInfo.vdisplay;
            blobId = mode.getBlobId();
        }
    }

    return blobId;
}

PixelFormat drmMaskName2PixelFormat(const std::string& name)
{
    if (name == "RGB888_8BITS")
        return PixelFormat::PIXEL_FORMAT_RGB888_8bit;
    else if (name == "YUV444_8BITS")
        return PixelFormat::PIXEL_FORMAT_YUV444_8bit;
    else if (name == "YUV422_12BITS")
        return PixelFormat::PIXEL_FORMAT_YUV422_12bit;
    else if (name == "YUV420_10BITS")
        return PixelFormat::PIXEL_FORMAT_YUV420_10bit;

    DRM_CONFIG_LOG(WARNING) << "drmMaskName2PixelFormat TODO Support: " << name << std::endl;
    return PixelFormat::PIXEL_FORMAT_AUTO;
}

const std::string PixelFormat2DrmMaskName(PixelFormat format)
{
    switch (format) {
        case PixelFormat::PIXEL_FORMAT_RGB888_8bit : return "RGB888_8BITS";
        case PixelFormat::PIXEL_FORMAT_YUV444_8bit : return "YUV444_8BITS";
        case PixelFormat::PIXEL_FORMAT_YUV422_12bit: return "YUV422_12BITS";
        case PixelFormat::PIXEL_FORMAT_YUV420_10bit: return "YUV420_10BITS";
        default:                                     return "";
    }
}

Dataspace drmMaskName2Dataspace(const std::string& name)
{
    if (name == "SDR")
        return Dataspace::DATASPACE_MODE_SDR;
    else if (name == "HDR10")
        return Dataspace::DATASPACE_MODE_HDR;

    DRM_CONFIG_LOG(WARNING) << "drmMaskName2Dataspace TODO Support: " << name << std::endl;
    return Dataspace::DATASPACE_MODE_AUTO;
}

const std::string dataspace2DrmMaskName(Dataspace mode)
{
    switch (mode) {
        case Dataspace::DATASPACE_MODE_SDR: return "SDR";
        case Dataspace::DATASPACE_MODE_HDR: return "HDR10";
        default:                            return "";
    }
}

} // namespac sunxi

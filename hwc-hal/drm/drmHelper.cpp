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

#include <drm_fourcc.h>
#include <drm_mode.h>
#include <hardware/graphics-sunxi.h>
#include <system/graphics.h>
#include <xf86drmMode.h>

#include "Debug.h"
#include "drmHelper.h"
#include "sunxi_drm_defs.h"

namespace sunxi {

uint32_t toDRMFourcc(int format)
{
    switch (format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
            return DRM_FORMAT_ABGR8888;
        case HAL_PIXEL_FORMAT_RGBX_8888:
            return DRM_FORMAT_XBGR8888;
        case HAL_PIXEL_FORMAT_BGRA_8888:
            return DRM_FORMAT_ARGB8888;
        case HAL_PIXEL_FORMAT_BGRX_8888:
            return DRM_FORMAT_XRGB8888;
        case HAL_PIXEL_FORMAT_RGBA_1010102:
            return DRM_FORMAT_ABGR2101010;
        case HAL_PIXEL_FORMAT_RGB_888:
            return DRM_FORMAT_BGR888;
        case HAL_PIXEL_FORMAT_RGB_565:
            return DRM_FORMAT_RGB565;
        case HAL_PIXEL_FORMAT_YV12:
            return DRM_FORMAT_YVU420;
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
            return DRM_FORMAT_NV21;
        case HAL_PIXEL_FORMAT_AW_NV12:
            return DRM_FORMAT_NV12;
        case HAL_PIXEL_FORMAT_AW_P010_UV:
            return DRM_FORMAT_P010;
        case HAL_PIXEL_FORMAT_AW_P010_VU:
            return DRM_FORMAT_P010;

        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
        default:
            DLOGE("unknow hal format: 0x%08x", format);
            return DRM_FORMAT_INVALID;
    }
}

bool drmFormatFilter(int format)
{
    switch(format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
        case HAL_PIXEL_FORMAT_RGBX_8888:
        case HAL_PIXEL_FORMAT_RGB_888:
        case HAL_PIXEL_FORMAT_RGB_565:
        case HAL_PIXEL_FORMAT_BGRA_8888:
        case HAL_PIXEL_FORMAT_BGRX_8888:
        case HAL_PIXEL_FORMAT_YV12:
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
            return true;
        default:
            return false;
    }
}

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

struct type_name {
    unsigned int type;
    const char* name;
};

static const char* util_lookup_type_name(unsigned int type, const struct type_name* table,
                                         unsigned int count)
{
    unsigned int i;

    for (i = 0; i < count; i++)
        if (table[i].type == type)
            return table[i].name;

    return NULL;
}

static const struct type_name connector_type_names[] = {
    { DRM_MODE_CONNECTOR_Unknown, "unknown" },
    { DRM_MODE_CONNECTOR_VGA, "VGA" },
    { DRM_MODE_CONNECTOR_DVII, "DVI-I" },
    { DRM_MODE_CONNECTOR_DVID, "DVI-D" },
    { DRM_MODE_CONNECTOR_DVIA, "DVI-A" },
    { DRM_MODE_CONNECTOR_Composite, "composite" },
    { DRM_MODE_CONNECTOR_SVIDEO, "s-video" },
    { DRM_MODE_CONNECTOR_LVDS, "LVDS" },
    { DRM_MODE_CONNECTOR_Component, "component" },
    { DRM_MODE_CONNECTOR_9PinDIN, "9-pin DIN" },
    { DRM_MODE_CONNECTOR_DisplayPort, "DP" },
    { DRM_MODE_CONNECTOR_HDMIA, "HDMI-A" },
    { DRM_MODE_CONNECTOR_HDMIB, "HDMI-B" },
    { DRM_MODE_CONNECTOR_TV, "TV" },
    { DRM_MODE_CONNECTOR_eDP, "eDP" },
    { DRM_MODE_CONNECTOR_VIRTUAL, "Virtual" },
    { DRM_MODE_CONNECTOR_DSI, "DSI" },
    { DRM_MODE_CONNECTOR_DPI, "DPI" },
};

const char* drmConnectorName(unsigned int type)
{
    return util_lookup_type_name(type, connector_type_names, ARRAY_SIZE(connector_type_names));
}

static const struct type_name connector_status_names[] = {
    { DRM_MODE_CONNECTED, "connected" },
    { DRM_MODE_DISCONNECTED, "disconnected" },
    { DRM_MODE_UNKNOWNCONNECTION, "unknown" },
};

const char* drmConnectionName(unsigned int status)
{
    return util_lookup_type_name(status, connector_status_names, ARRAY_SIZE(connector_status_names));
}

static const struct type_name encoder_type_names[] = {
    { DRM_MODE_ENCODER_NONE, "NONE" },
    { DRM_MODE_ENCODER_DAC, "DAC" },
    { DRM_MODE_ENCODER_TMDS, "TMDS" },
    { DRM_MODE_ENCODER_LVDS, "LVDS" },
    { DRM_MODE_ENCODER_TVDAC, "TVDAC" },
    { DRM_MODE_ENCODER_VIRTUAL, "virtual" },
    { DRM_MODE_ENCODER_DSI, "DSI" },
    { DRM_MODE_ENCODER_DPMST, "DPMST" },
    { DRM_MODE_ENCODER_DPI, "DPI" },
};

const char* drmEncoderName(unsigned int type)
{
    return util_lookup_type_name(type, encoder_type_names, ARRAY_SIZE(encoder_type_names));
}

std::string fourccToString(uint32_t fourcc)
{
    char tmp[8];
    snprintf(tmp, 8, " %c%c%c%c", fourcc, fourcc >> 8, fourcc >> 16, fourcc >> 24);
    return std::string{tmp};
}

std::string crtcFeatureToString(const de_disp_feature& feature)
{
    static const struct type_name de_feature_names[] = {
        {(1 << 0), "DEBAND"},
        {(1 << 1), "FMT"},
        {(1 << 2), "DITHER"},
        {(1 << 3), "SMBL"},
        {(1 << 4), "KSC"},
        {(1 << 5), "CRC"},
    };

    std::string str("DE.");
    str.append(std::to_string(feature.hw_id));
    for (size_t i = 0; i < ARRAY_SIZE(de_feature_names); ++i) {
        if (feature.support.v & (de_feature_names[i].type))
            str.append(" ").append(de_feature_names[i].name);
    }
    if (feature.feat.share_scaler)
        str.append(" ").append("SHARE-SCALER");

    return str;
}

struct hal_dataspace {
    unsigned int hal_type;
    unsigned int drm_type;
};

static unsigned int util_lookup_dataspace_type(
        unsigned int type, const struct hal_dataspace* table, unsigned int count)
{
    unsigned int i;

    for (i = 0; i < count; i++)
        if (table[i].hal_type == type)
            return table[i].drm_type;

    return table[0].drm_type;
}

static const struct hal_dataspace standard_type[] = {
        {HAL_DATASPACE_STANDARD_UNSPECIFIED, DE_COLOR_SPACE_BT709},
        {HAL_DATASPACE_STANDARD_BT709, DE_COLOR_SPACE_BT709},
        {HAL_DATASPACE_STANDARD_BT601_625, DE_COLOR_SPACE_BT470BG},
        {HAL_DATASPACE_STANDARD_BT601_625_UNADJUSTED, DE_COLOR_SPACE_BT470BG},
        {HAL_DATASPACE_STANDARD_BT601_525, DE_COLOR_SPACE_BT601},
        {HAL_DATASPACE_STANDARD_BT601_525_UNADJUSTED, DE_COLOR_SPACE_BT601},
        {HAL_DATASPACE_STANDARD_BT2020, DE_COLOR_SPACE_BT2020NC},
        {HAL_DATASPACE_STANDARD_BT2020_CONSTANT_LUMINANCE, DE_COLOR_SPACE_BT2020C},
        {HAL_DATASPACE_STANDARD_BT470M, DE_COLOR_SPACE_FCC},
        {HAL_DATASPACE_STANDARD_FILM, DE_COLOR_SPACE_BT709},
        {HAL_DATASPACE_STANDARD_DCI_P3, DE_COLOR_SPACE_BT709},
        {HAL_DATASPACE_STANDARD_ADOBE_RGB, DE_COLOR_SPACE_BT709},
};

static const struct hal_dataspace range_type[] = {
        {HAL_DATASPACE_RANGE_UNSPECIFIED, DE_COLOR_RANGE_DEFAULT},
        {HAL_DATASPACE_RANGE_FULL, DE_COLOR_RANGE_0_255},
        {HAL_DATASPACE_RANGE_LIMITED, DE_COLOR_RANGE_16_235},
        {HAL_DATASPACE_RANGE_EXTENDED, DE_COLOR_RANGE_16_235},
};

static const struct hal_dataspace transfer_type[] = {
        {HAL_DATASPACE_TRANSFER_UNSPECIFIED, DE_EOTF_UNDEF},
        {HAL_DATASPACE_TRANSFER_LINEAR, DE_EOTF_LINEAR},
        {HAL_DATASPACE_TRANSFER_SRGB, DE_EOTF_IEC61966_2_1},
        {HAL_DATASPACE_TRANSFER_SMPTE_170M, DE_EOTF_BT601},
        {HAL_DATASPACE_TRANSFER_GAMMA2_2, DE_EOTF_GAMMA22},
        {HAL_DATASPACE_TRANSFER_GAMMA2_6, DE_EOTF_GAMMA28},
        {HAL_DATASPACE_TRANSFER_GAMMA2_8, DE_EOTF_GAMMA28},
        {HAL_DATASPACE_TRANSFER_ST2084, DE_EOTF_SMPTE2084},
        {HAL_DATASPACE_TRANSFER_HLG, DE_EOTF_ARIB_STD_B67},
};

unsigned int drmColorSpaceType(unsigned int type)
{
    return util_lookup_dataspace_type(type, standard_type, ARRAY_SIZE(standard_type));
}

unsigned int drmColorRangeType(unsigned int type)
{
    return util_lookup_dataspace_type(type, range_type, ARRAY_SIZE(range_type));
}

unsigned int drmTransferType(unsigned int type)
{
    return util_lookup_dataspace_type(type, transfer_type, ARRAY_SIZE(transfer_type));
}

} // namespace sunxi


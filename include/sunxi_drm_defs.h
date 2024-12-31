/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright(c) 2020 - 2023 Allwinner Technology Co.,Ltd. All rights reserved. */
/*
 * Allwinner SoCs display driver.
 *
 * Copyright (C) 2023 Allwinner.
 *
 * This file is licensed under the terms of the GNU General Public
 * License version 2.  This program is licensed "as is" without any
 * warranty of any kind, whether express or implied.
 */

#ifndef _SUNXI_DRM_DEFS_H_
#define _SUNXI_DRM_DEFS_H_

enum de_eotf {
    DE_EOTF_RESERVED = 0x000,
    DE_EOTF_BT709 = 0x001,
    DE_EOTF_UNDEF = 0x002,
    DE_EOTF_GAMMA22 = 0x004, /* SDR */
    DE_EOTF_GAMMA28 = 0x005,
    DE_EOTF_BT601 = 0x006,
    DE_EOTF_SMPTE240M = 0x007,
    DE_EOTF_LINEAR = 0x008,
    DE_EOTF_LOG100 = 0x009,
    DE_EOTF_LOG100S10 = 0x00a,
    DE_EOTF_IEC61966_2_4 = 0x00b,
    DE_EOTF_BT1361 = 0x00c,
    DE_EOTF_IEC61966_2_1 = 0X00d,
    DE_EOTF_BT2020_0 = 0x00e,
    DE_EOTF_BT2020_1 = 0x00f,
    DE_EOTF_SMPTE2084 = 0x010, /* HDR10 */
    DE_EOTF_SMPTE428_1 = 0x011,
    DE_EOTF_ARIB_STD_B67 = 0x012, /* HLG */
};

enum de_color_space {
    DE_COLOR_SPACE_GBR = 0,
    DE_COLOR_SPACE_BT709 = 1,
    DE_COLOR_SPACE_FCC = 2,
    DE_COLOR_SPACE_BT470BG = 3,
    DE_COLOR_SPACE_BT601 = 4,
    DE_COLOR_SPACE_SMPTE240M = 5,
    DE_COLOR_SPACE_YCGCO = 6,
    DE_COLOR_SPACE_BT2020NC = 7,
    DE_COLOR_SPACE_BT2020C = 8,
};

enum de_color_range {
    DE_COLOR_RANGE_DEFAULT = 0, /*default*/
    DE_COLOR_RANGE_0_255 = 1,   /*full*/
    DE_COLOR_RANGE_16_235 = 2,  /*limited*/
};

enum de_yuv_sampling {
    DE_YUV444 = 0,
    DE_YUV422,
    DE_YUV420,
    DE_YUV411,
};

enum de_data_bits {
    DE_DATA_8BITS = 0,
    DE_DATA_10BITS = 1,
    DE_DATA_12BITS = 2,
    DE_DATA_16BITS = 3,
};

#endif

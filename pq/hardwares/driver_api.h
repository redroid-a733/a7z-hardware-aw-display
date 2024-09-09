/*
 * Copyright (C) 2022  Allwinnertech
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

#ifndef _pq_driver_api_h_
#define _pq_driver_api_h_

#include "sunxi_drm.h"

enum {
    DISP_RELOAD_LCD = 0x20,
    DISP_LCD_SET_GAMMA_TABLE = 0x10b,
    DISP_LCD_GAMMA_CORRECTION_ENABLE = 0x10c,
    DISP_LCD_GAMMA_CORRECTION_DISABLE = 0x10d,

    /* --- pq --- */
    DISP_PQ_PROC = 0x500,
    DISP_LCD_GET_GAMMA_TABLE = 0x501,
    DISP_LCD_SET_BLACK_EXTENSION = 0x504,
    DISP_LCD_GET_BLACK_EXTENSION = 0x505,
    DISP_CDC_SET_DAT = 0x508,
    DISP_CDC_GET_DAT = 0x509,
};

struct register_info {
    uint32_t offset;
    uint32_t value;
};

/*
 * gamma lut from userspace to kernel
 */
struct hw_gamma_lut {
    uint32_t x[256];
};

struct hw_gamma_lut_10bit {
    uint32_t x[1024];
};

/* DISP_PQ_PROC ioctl enhance data struct */
struct enhance_data {
    int cmd;
    int read;
    int contrast;
    int brightness;
    int saturation;
    int hue;
};

/*
 * matrix config from userspace to kernel driver
 */
struct matrix_user {
    int cmd;
    int read;
    int choice;
    struct matrix4x4 matrix;
};

struct cdc_dat {
    unsigned int cmd;
    unsigned int CDC_LUT0[729];
    unsigned int CDC_LUT1[648];
    unsigned int CDC_LUT2[648];
    unsigned int CDC_LUT3[576];
    unsigned int CDC_LUT4[648];
    unsigned int CDC_LUT5[576];
    unsigned int CDC_LUT6[576];
    unsigned int CDC_LUT7[512];
};

struct black_extension {
    int id;
    char percent_black;
    char percent_white;
}__attribute__ ((packed));

#endif

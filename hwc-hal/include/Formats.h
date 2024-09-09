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

#ifndef SUNXI_HWC3_FORMATS_H_
#define SUNXI_HWC3_FORMATS_H_

#include <stddef.h>
#include <stdint.h>
#include <hardware/graphics-sunxi.h>
#include <system/graphics.h>

typedef struct {
    int format;
    int plane_num;

    int bpp[3]; // bits per pixel
    int hsub;
    int vsub;
} hal_format_info_t;

const hal_format_info_t* hal_format_info(int format);
int hal_format_plane_pitches(int format, int w, int h, const int (*align)[3], int index);
int hal_format_plane_offsets(int format, int w, int h, const int (*align)[3], int index);

#endif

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

#include "Formats.h"
#include "Debug.h"

namespace sunxi {

static const hal_format_info_t formats_[] = {
    /* 16bit (A)RGB */
    { .format = HAL_PIXEL_FORMAT_RGB_565,       .plane_num = 1, .bpp = {16,  0, 0,}, .hsub = 0, .vsub = 0, },
    /* 24bit (A)RGB */
    { .format = HAL_PIXEL_FORMAT_RGB_888,       .plane_num = 1, .bpp = {24,  0, 0,}, .hsub = 0, .vsub = 0, },
    /* 32bit (A)RGB */
    { .format = HAL_PIXEL_FORMAT_RGBA_8888,     .plane_num = 1, .bpp = {32,  0, 0,}, .hsub = 0, .vsub = 0, },
    { .format = HAL_PIXEL_FORMAT_RGBX_8888,     .plane_num = 1, .bpp = {32,  0, 0,}, .hsub = 0, .vsub = 0, },
    { .format = HAL_PIXEL_FORMAT_BGRA_8888,     .plane_num = 1, .bpp = {32,  0, 0,}, .hsub = 0, .vsub = 0, },
    { .format = HAL_PIXEL_FORMAT_BGRX_8888,     .plane_num = 1, .bpp = {32,  0, 0,}, .hsub = 0, .vsub = 0, },
    { .format = HAL_PIXEL_FORMAT_RGBA_1010102,  .plane_num = 1, .bpp = {32,  0, 0,}, .hsub = 0, .vsub = 0, },

    /* YV12 */
    { .format = HAL_PIXEL_FORMAT_YV12,          .plane_num = 3, .bpp = { 8,  8, 8,}, .hsub = 2, .vsub = 2, },
    /* NV21 & NV12*/
    { .format = HAL_PIXEL_FORMAT_YCrCb_420_SP,  .plane_num = 2, .bpp = { 8, 16, 0,}, .hsub = 2, .vsub = 2, },
    { .format = HAL_PIXEL_FORMAT_AW_NV12,       .plane_num = 2, .bpp = { 8, 16, 0,}, .hsub = 2, .vsub = 2, },
    /* 10bit YUV */
    { .format = HAL_PIXEL_FORMAT_AW_P010_UV,    .plane_num = 2, .bpp = {16, 32, 0,}, .hsub = 2, .vsub = 2, },
    { .format = HAL_PIXEL_FORMAT_AW_P010_VU,    .plane_num = 2, .bpp = {16, 32, 0,}, .hsub = 2, .vsub = 2, },
};

static const size_t num_formats_ = sizeof(formats_) / sizeof(formats_[0]);

const hal_format_info_t* hal_format_info(int format)
{
    for (size_t i = 0; i < num_formats_; i++) {
        if (formats_[i].format == format)
            return &formats_[i];
    }
    return NULL;
}

#ifndef SUNXI_BUF_ALIGN
#define SUNXI_BUF_ALIGN(x, a) (((x) + (a)-1L) & ~((a)-1L))
#endif

int hal_format_plane_pitches(int format, int w, int h, const int (*align)[3], int index)
{
    const hal_format_info_t* info = hal_format_info(format);
    if (!info) {
        DLOGE("unknow hal format: %d, use default pitch", format);
        return w;
    }

    if (index > 0) {
        w /= info->hsub;
        /* h /= info->vsub; */
    }

    int lbytes = (w * info->bpp[index] / 8);
    return SUNXI_BUF_ALIGN(lbytes, (*align)[index]);
}

int hal_format_plane_offsets(int format, int w, int h, const int (*align)[3], int index)
{
    const hal_format_info_t* info = hal_format_info(format);
    if (!info) {
        DLOGE("unknow hal format: %d, use default offset", format);
        return 0;
    }

    if (index >= info->plane_num)
        return 0;

    int size = 0;
    for (int i = 0; i < info->plane_num && i < index; ++i) {
        if (i > 0) {
            w /= info->hsub;
            h /= info->vsub;
        }

        int lbytes = (w * info->bpp[i] / 8);
        int stride = SUNXI_BUF_ALIGN(lbytes, (*align)[i]);
        size += stride * h;
    }

    return size;
}

} // namespace sunxi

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

#include "pattern.h"

#define MAKE_RGBA(rgb, r, g, b, a)                                     \
    (shiftcolor8(&(rgb)->red, (r)) | shiftcolor8(&(rgb)->green, (g)) | \
     shiftcolor8(&(rgb)->blue, (b)) | shiftcolor8(&(rgb)->alpha, (a)))

/* This function takes 8-bit color values */
static inline uint32_t shiftcolor8(const struct color_component* comp, uint32_t value)
{
    value &= 0xff;
    /* Fill the low bits with the high bits. */
    value = (value << 8) | value;
    /* Shift down to remove unwanted low bits */
    value = value >> (16 - comp->length);
    /* Shift back up to where the value should be */
    return value << comp->offset;
}

void fill_smpte_rgb32(const struct rgb_info* rgb, void* mem, unsigned int width,
                      unsigned int height, unsigned int stride)
{
    const uint32_t colors_top[] = {
            MAKE_RGBA(rgb, 192, 192, 192, 255), /* grey */
            MAKE_RGBA(rgb, 192, 192, 0, 255),   /* yellow */
            MAKE_RGBA(rgb, 0, 192, 192, 255),   /* cyan */
            MAKE_RGBA(rgb, 0, 192, 0, 255),     /* green */
            MAKE_RGBA(rgb, 192, 0, 192, 255),   /* magenta */
            MAKE_RGBA(rgb, 192, 0, 0, 255),     /* red */
            MAKE_RGBA(rgb, 0, 0, 192, 255),     /* blue */
    };
    const uint32_t colors_middle[] = {
            MAKE_RGBA(rgb, 0, 0, 192, 127),     /* blue */
            MAKE_RGBA(rgb, 19, 19, 19, 127),    /* black */
            MAKE_RGBA(rgb, 192, 0, 192, 127),   /* magenta */
            MAKE_RGBA(rgb, 19, 19, 19, 127),    /* black */
            MAKE_RGBA(rgb, 0, 192, 192, 127),   /* cyan */
            MAKE_RGBA(rgb, 19, 19, 19, 127),    /* black */
            MAKE_RGBA(rgb, 192, 192, 192, 127), /* grey */
    };
    const uint32_t colors_bottom[] = {
            MAKE_RGBA(rgb, 0, 33, 76, 255),     /* in-phase */
            MAKE_RGBA(rgb, 255, 255, 255, 255), /* super white */
            MAKE_RGBA(rgb, 50, 0, 106, 255),    /* quadrature */
            MAKE_RGBA(rgb, 19, 19, 19, 255),    /* black */
            MAKE_RGBA(rgb, 9, 9, 9, 255),       /* 3.5% */
            MAKE_RGBA(rgb, 19, 19, 19, 255),    /* 7.5% */
            MAKE_RGBA(rgb, 29, 29, 29, 255),    /* 11.5% */
            MAKE_RGBA(rgb, 19, 19, 19, 255),    /* black */
    };
    unsigned int x;
    unsigned int y;

    for (y = 0; y < height * 6 / 9; ++y) {
        for (x = 0; x < width; ++x) ((uint32_t*)mem)[x] = colors_top[x * 7 / width];
        mem = (uint8_t*)mem + stride;
    }

    for (; y < height * 7 / 9; ++y) {
        for (x = 0; x < width; ++x) ((uint32_t*)mem)[x] = colors_middle[x * 7 / width];
        mem = (uint8_t*)mem + stride;
    }

    for (; y < height; ++y) {
        for (x = 0; x < width * 5 / 7; ++x)
            ((uint32_t*)mem)[x] = colors_bottom[x * 4 / (width * 5 / 7)];
        for (; x < width * 6 / 7; ++x)
            ((uint32_t*)mem)[x] = colors_bottom[(x - width * 5 / 7) * 3 / (width / 7) + 4];
        for (; x < width; ++x) ((uint32_t*)mem)[x] = colors_bottom[7];
        mem = (uint8_t*)mem + stride;
    }
}


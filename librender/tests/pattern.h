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

#ifndef SUNXI_DISPLAY_PATTERN_H_
#define SUNXI_DISPLAY_PATTERN_H_

#include <stdint.h>

struct color_component {
    unsigned int length;
    unsigned int offset;
};

struct rgb_info {
    struct color_component red;
    struct color_component green;
    struct color_component blue;
    struct color_component alpha;
};

void fill_smpte_rgb32(const struct rgb_info* rgb, void* mem, unsigned int width,
                      unsigned int height, unsigned int stride);

#endif

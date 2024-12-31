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

#include <drm_mode.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include "gamma-table.h"
#include "log.h"

namespace sunxi {

drm_color_lut* createGammaLutByColorTemperature(int size, int ct)
{
    drm_color_lut* lut = (drm_color_lut*)malloc(sizeof(drm_color_lut) * size);
    for (int i = 0; i < size; i++) {
        unsigned int v = i;
        lut[i].red = lut[i].green = lut[i].blue = v;
        lut[i].reserved = 0;
    }

    ct = std::min(ct, 150);
    ct = std::max(ct, -50);

    unsigned int mask = 0xff;
    unsigned int shift = 8;
    const unsigned int(*cur_warm)[2] = WARM_COLOR_8B;
    const unsigned int(*cur_cool)[2] = COOL_COLOR_8B;
    if (size == 1024) {
        mask = 0x3ff;
        shift = 6;
        cur_warm = WARM_COLOR_10B;
        cur_cool = COOL_COLOR_10B;
    }

    if (ct > 0) {
        /* warm color */
        drm_color_lut* plut = lut;
        for (int i = 0; i < size; i++) {
            unsigned int g = (plut->green * cur_warm[151 - ct - 1][0]) / size;
            unsigned int b = (plut->blue  * cur_warm[151 - ct - 1][1]) / size;
            plut->green = g & mask;
            plut->blue  = b & mask;
            plut++;
        }
    } else if (ct < 0) {
        /* cool color */
        drm_color_lut* plut = lut;
        for (int i = 0; i < size; i++) {
            ct = abs(ct);
            unsigned int r = (plut->red   * cur_cool[ct][0]) / size;
            unsigned int g = (plut->green * cur_cool[ct][1]) / size;
            plut->red   = r & mask;
            plut->green = g & mask;
            plut++;
        }
    }

    for (int i = 0; i < size; i++) {
        lut[i].red   = lut[i].red   << shift;
        lut[i].green = lut[i].green << shift;
        lut[i].blue  = lut[i].blue  << shift;
    }

    return lut;
}

} // namespace sunxi

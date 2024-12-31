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

#ifndef SUNXI_HWC_HARDWARE_FEATURE_H_
#define SUNXI_HWC_HARDWARE_FEATURE_H_

#include <stdint.h>

namespace sunxi {

typedef uint64_t FeatureMask;

typedef enum {
    ePlaneFeatureAlpha        = 0x00001,
    ePlaneFeatureCSC          = 0x00002,
    ePlaneFeatureCDC          = 0x00004,
    ePlaneFeatureAFBD_ROT     = 0x00080, /* afbc rotation supported */
    ePlaneFeatureAFBD         = 0x00100,
    ePlaneFeatureTFBD         = 0x00200,
    ePlaneFeatureLBC          = 0x00400,
    ePlaneFeatureVideo        = 0x01000,
    ePlaneFeatureLineBuffer2K = 0x10000,
    ePlaneFeatureLineBuffer4K = 0x20000,
} PlaneFeature;

#define COMPRESS_MASK (ePlaneFeatureLBC | ePlaneFeatureAFBD | ePlaneFeatureTFBD)

static inline const char* compress_feature_name(FeatureMask mask)
{
    mask &= COMPRESS_MASK;
    switch (mask) {
        case ePlaneFeatureAFBD: return "AFBC";
        case ePlaneFeatureTFBD: return "TFBC";
        case ePlaneFeatureLBC : return "LBC*";
        default: return "NONE";
    }
}

} // namespace sunxi

#endif

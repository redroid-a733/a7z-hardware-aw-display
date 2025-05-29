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

struct HardwareLimits {
    int maxYuvWidth;        /* maximum RGB input width, 0: not care, >0: input buffer width should not exceed this value */
    int maxRgbWidth;        /* maximum YUV input width, 0: not care, >0: input buffer width should not exceed this value */
    int compressedBufferStride; /* maximum stride of compressed buffer,  0: not care, >0: input buffer stride should not exceed this value */
    int afbcRotateHeight;   /* maximum height of rotated afbc buffer,  0: not care, >0: input buffer height should not exceed this value */
};

typedef uint64_t FeatureBits;

struct FeatureMask {
    FeatureBits mask;
    HardwareLimits limit;
};

static inline void initFeatureMask(FeatureMask& feature)
{
    feature.mask = 0;
    feature.limit.maxYuvWidth = 0;
    feature.limit.maxRgbWidth = 0;
    feature.limit.compressedBufferStride = 0;
    feature.limit.afbcRotateHeight = 0;
}

typedef enum {
    ePlaneFeatureAlpha        = 0x00001,
    ePlaneFeatureCSC          = 0x00002,
    ePlaneFeatureCDC          = 0x00004,
    ePlaneFeatureAFBD_ROT     = 0x00080, /* afbc rotation supported */
    ePlaneFeatureAFBD         = 0x00100,
    ePlaneFeatureTFBD         = 0x00200,
    ePlaneFeatureLBC          = 0x00400,
    ePlaneFeatureVideo        = 0x01000,
    ePlaneFeatureRGBA1010102  = 0x02000,
    ePlaneFeatureLineBuffer2K = 0x10000,
    ePlaneFeatureLineBuffer4K = 0x20000,
} PlaneFeature;

#define COMPRESS_MASK (ePlaneFeatureLBC | ePlaneFeatureAFBD | ePlaneFeatureTFBD)

static inline const char* compress_feature_name(FeatureBits mask)
{
    mask &= COMPRESS_MASK;
    switch (mask) {
        case ePlaneFeatureAFBD: return "AFBC";
        case ePlaneFeatureTFBD: return "TFBC";
        case ePlaneFeatureLBC : return "LBC*";
        default: return "NONE";
    }
}

static inline bool hardwareLimitSatisfy(const FeatureMask& cap, const FeatureMask& req)
{
#define F_LIMIT_CHECK(what_)                                                                  \
    ((req.limit.what_ > 0) ? ((cap.limit.what_ <= 0) || (cap.limit.what_ >= req.limit.what_)) \
                           : true)

    // check afbc rotate buffer height limit
    if ((req.mask & ePlaneFeatureAFBD) && (req.mask & ePlaneFeatureAFBD_ROT))
        if (!F_LIMIT_CHECK(afbcRotateHeight))
            return false;

    // check compressed buffer stride
    if ((req.mask & ePlaneFeatureAFBD) || (req.mask & ePlaneFeatureTFBD))
        if (!F_LIMIT_CHECK(compressedBufferStride)) return false;

    return F_LIMIT_CHECK(maxYuvWidth) && F_LIMIT_CHECK(maxRgbWidth);

#undef F_LIMIT_CHECK
}

static inline bool isCompressedFeatures(FeatureBits bits)
{
    return (bits & COMPRESS_MASK) != 0;
}

} // namespace sunxi

#endif

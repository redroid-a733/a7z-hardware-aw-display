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

#ifndef _SUNXI_DRM_PLANE_H_
#define _SUNXI_DRM_PLANE_H_

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "Feature.h"
#include "drmCrtc.h"
#include "drmProp.h"

namespace sunxi {

class DrmPlane
{
public:
    static std::unique_ptr<DrmPlane> create(::android::base::borrowed_fd drmFd, uint32_t planeId);
    ~DrmPlane() { };

    uint32_t getId() const { return mId; }

    bool isPrimary() const;
    bool isOverlay() const;

    bool isCompatibleWith(const DrmCrtc& crtc);
    bool supportFormat(uint32_t format);

    const DrmProp& getCrtcProperty       () const { return mCrtc;       }
    const DrmProp& getInFenceProperty    () const { return mInFenceFd;  }
    const DrmProp& getFbProperty         () const { return mFb;         }
    const DrmProp& getCrtcXProperty      () const { return mCrtcX;      }
    const DrmProp& getCrtcYProperty      () const { return mCrtcY;      }
    const DrmProp& getCrtcWProperty      () const { return mCrtcW;      }
    const DrmProp& getCrtcHProperty      () const { return mCrtcH;      }
    const DrmProp& getSrcXProperty       () const { return mSrcX;       }
    const DrmProp& getSrcYProperty       () const { return mSrcY;       }
    const DrmProp& getSrcWProperty       () const { return mSrcW;       }
    const DrmProp& getSrcHProperty       () const { return mSrcH;       }
    const DrmProp& getZorderProperty     () const { return mZorder;     }
    const DrmProp& getAlphaProperty      () const { return mAlpha;      }
    const DrmProp& getBlendModeProperty  () const { return mBlendMode;  }
    const DrmProp& getSolidColorProperty () const { return mSolidColor; }
    const DrmProp& getFrontendDataProperty() const { return mFrontendData; }
    const DrmProp& getRotationProperty() const { return mRotation; }
    const DrmProp& getColorSpaceProperty() const { return mColorSpace; }
    const DrmProp& getColorRangeProperty() const { return mColorRange; }
    const DrmProp& getEotfProperty() const { return mEotf; }
    const DrmProp& getCompressedImageCropProperty() const { return mCompressedImageCrop; }

    struct FeatureInfo {
        uint32_t planeId;
        FeatureMask mask;
    };

    FeatureInfo feature() const { return mFeature; }

    /*
     * OverlayProps: properies of channel layer
     */
    const OverlayProps* getOverlayProps(int index);
    int getOverlayCount() const { return mOverlayProps.size(); }
    std::string toString() const;

private:
    DrmPlane(uint32_t id);
    void initFeature();
    void initFormatModifiers();

    const uint32_t mId;

    uint32_t mPossibleCrtcsMask = 0;

    DrmProp mCrtc;
    DrmProp mInFenceFd;
    DrmProp mFb;
    DrmProp mCrtcX;
    DrmProp mCrtcY;
    DrmProp mCrtcW;
    DrmProp mCrtcH;
    DrmProp mSrcX;
    DrmProp mSrcY;
    DrmProp mSrcW;
    DrmProp mSrcH;
    DrmProp mType;
    DrmProp mInFormats;
    DrmProp mFeatures;
    DrmProp mRotation;

    DrmProp mZorder;
    DrmProp mAlpha;
    DrmProp mBlendMode;
    DrmProp mSolidColor;
    DrmProp mFrontendData;

    DrmProp mColorSpace;
    DrmProp mColorRange;
    DrmProp mEotf;

    DrmProp mCompressedImageCrop;

    /* sunxi de channel feature info */
    de_channel_feature mChannelFeature;
    de_channel_linebuf_feature mLineBufferFeature;

    std::vector<OverlayProps> mOverlayProps;

    std::vector<uint32_t> mFormats;
    std::set<uint64_t> mModifiers;
    FeatureInfo mFeature;
};

} // namespace sunxi

#endif

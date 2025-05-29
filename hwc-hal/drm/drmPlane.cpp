/*
 * Copyright 2022 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <android-base/stringprintf.h>
#include <drm_fourcc.h>

#include "Debug.h"
#include "drmHelper.h"
#include "drmProp.h"
#include "drmPlane.h"

using android::base::StringPrintf;

namespace sunxi {

DrmPlane::DrmPlane(uint32_t id) : mId(id)
{
    memset(&mChannelFeature, 0, sizeof(mChannelFeature));
    memset(&mLineBufferFeature, 0, sizeof(mLineBufferFeature));
}

std::unique_ptr<DrmPlane> DrmPlane::create(::android::base::borrowed_fd drmFd, uint32_t planeId)
{
    std::unique_ptr<DrmPlane> plane(new DrmPlane(planeId));

    DrmPropertyMap propMap = {
        {"CRTC_ID",     &plane->mCrtc      },
        {"CRTC_X",      &plane->mCrtcX     },
        {"CRTC_Y",      &plane->mCrtcY     },
        {"CRTC_W",      &plane->mCrtcW     },
        {"CRTC_H",      &plane->mCrtcH     },
        {"FB_ID",       &plane->mFb        },
        {"IN_FENCE_FD", &plane->mInFenceFd },
        {"SRC_X",       &plane->mSrcX      },
        {"SRC_Y",       &plane->mSrcY      },
        {"SRC_W",       &plane->mSrcW      },
        {"SRC_H",       &plane->mSrcH      },
        {"type",        &plane->mType      },
        {"zpos",        &plane->mZorder    },
        {"alpha",       &plane->mAlpha     },
        {"IN_FORMATS",  &plane->mInFormats },
        {"FEATURE",     &plane->mFeatures  },
        {"pixel blend mode", &plane->mBlendMode},
        {"rotation",    &plane->mRotation  },

        // vendor properties
        {"COLOR",       &plane->mSolidColor},
        {"FRONTEND_DATA",&plane->mFrontendData},

        {"COLOR_SPACE",  &plane->mColorSpace},
        {"COLOR_RANGE",  &plane->mColorRange},
        {"EOTF",         &plane->mEotf},
        {"compressed_image_crop", &plane->mCompressedImageCrop},
    };

    PropertyCallback callback = [&](const char* name, uint64_t value) {
        if (std::string("IN_FORMATS").compare(name) == 0) {
            drmModeFormatModifierIterator iter = {0, 0, 0, 0};
            drmModePropertyBlobPtr blob;

            blob = drmModeGetPropertyBlob(drmFd.get(), value);
            if (!blob) {
                DLOGE("drmModeGetPropertyBlob %s failed!", name);
                return;
            }

            while (drmModeFormatModifierBlobIterNext(blob, &iter)) {
                plane->mModifiers.insert(iter.mod);
                DLOGD_IF(kTagDRMKMS, "  supported modifier: 0x%016llx", iter.mod);
            }

            drmModeFreePropertyBlob(blob);
        }

        if (std::string("FEATURE").compare(name) == 0) {
            drmModePropertyBlobPtr blob = drmModeGetPropertyBlob(drmFd.get(), value);
            if (!blob) {
                DLOGE("drmModeGetPropertyBlob %s failed!", name);
                return;
            }

            if (blob->length >= sizeof(de_channel_feature)) {
                memcpy(&plane->mChannelFeature, blob->data, sizeof(plane->mChannelFeature));
                if (plane->mChannelFeature.feature_cnt >= 1)
                    memcpy(&plane->mLineBufferFeature,
                            ((char*)blob->data) + sizeof(plane->mChannelFeature),
                            sizeof(plane->mLineBufferFeature));

                DLOGD_IF(kTagDRMKMS,
                        " getLayerFeature chn_hw%d supportMask: 0x%x featureCnt: %d layerCnt: %d\n",
                        plane->mChannelFeature.hw_id, plane->mChannelFeature.support,
                        plane->mChannelFeature.feature_cnt, plane->mChannelFeature.layer_cnt);
                if (plane->mChannelFeature.feature_cnt >= 1)
                    DLOGD_IF(kTagDRMKMS,
                            "getLbufferFeature scalerLbuf(yuv rgb yuved)(%d %d %d) afbcRotate "
                            "support: %d limitHeight: %d\n",
                            plane->mLineBufferFeature.scaler_lbuffer_yuv,
                            plane->mLineBufferFeature.scaler_lbuffer_rgb,
                            plane->mLineBufferFeature.scaler_lbuffer_yuv_ed,
                            plane->mLineBufferFeature.afbc_rotate_support,
                            plane->mLineBufferFeature.limit_afbc_rotate_height);
            } else {
                DLOGE("de_channel_feature Blob version not match! maybe you should update the "
                      "'sunxi_drm.h'");
            }

            drmModeFreePropertyBlob(blob);
        }
    };

    DLOGD_IF(kTagDRMKMS, "Loading properties for DRM plane: %" PRIu32, planeId);
    if (!loadDrmProperties(drmFd, planeId, DRM_MODE_OBJECT_PLANE, propMap, callback)) {
        DLOGE("Failed to load plane properties.");
        return nullptr;
    }

    // try load vendor props
    loadSunxiOverlayProperties(drmFd, planeId, DRM_MODE_OBJECT_PLANE, plane->mOverlayProps);

    drmModePlanePtr drmPlane = drmModeGetPlane(drmFd.get(), planeId);
    plane->mPossibleCrtcsMask = drmPlane->possible_crtcs;
    plane->mFormats = {drmPlane->formats, drmPlane->formats + drmPlane->count_formats};

    plane->initFeature();
    drmModeFreePlane(drmPlane);

    return plane;
}

bool DrmPlane::isPrimary() const { return mType.getValue() == DRM_PLANE_TYPE_PRIMARY; }
bool DrmPlane::isOverlay() const { return mType.getValue() == DRM_PLANE_TYPE_OVERLAY; }

bool DrmPlane::isCompatibleWith(const DrmCrtc& crtc)
{
    return ((0x1 << crtc.mIndexInResourcesArray) & mPossibleCrtcsMask);
}

bool DrmPlane::supportFormat(uint32_t format)
{
    auto planeIt = std::find_if(mFormats.begin(), mFormats.end(),
                                [&](const uint32_t& f) { return (f == format); });
    return planeIt != mFormats.end();
}

void DrmPlane::initFeature()
{
    FeatureBits mask = ePlaneFeatureAlpha;

    if (supportFormat(DRM_FORMAT_NV21))
        mask |= ePlaneFeatureVideo;

    for (const auto& modifier : mModifiers) {
        if (DRM_BIT_MASK_EQ(modifier, DRM_FORMAT_MOD_ARM_AFBC(0))) {
            mask |= ePlaneFeatureAFBD;
            if (mRotation.isValid())
                mask |= ePlaneFeatureAFBD_ROT;
        }
        if (DRM_BIT_MASK_EQ(modifier, DRM_FORMAT_MOD_PVR_FBCDC(0))) {
            mask |= ePlaneFeatureTFBD;
        }
    }

    initFeatureMask(mFeature.mask);
    mFeature.planeId = mId;
    mFeature.mask.mask = mask;

    if (mLineBufferFeature.limit_afbc_rotate_height > 0)
        mFeature.mask.limit.afbcRotateHeight = mLineBufferFeature.limit_afbc_rotate_height;
    if (mLineBufferFeature.scaler_lbuffer_yuv > 0)
        mFeature.mask.limit.maxYuvWidth = mLineBufferFeature.scaler_lbuffer_yuv;
    if (mLineBufferFeature.scaler_lbuffer_rgb > 0) {
        mFeature.mask.limit.maxRgbWidth = mLineBufferFeature.scaler_lbuffer_rgb;
        mFeature.mask.limit.compressedBufferStride = mLineBufferFeature.scaler_lbuffer_rgb;
    }
}

const OverlayProps* DrmPlane::getOverlayProps(int index)
{
    if (mOverlayProps.size() <= index)
        return nullptr;
    return &mOverlayProps[index];
}

std::string DrmPlane::toString() const
{
    std::string out;
    out += StringPrintf("\t\t    [%02d] ID %4d mask 0x%016" PRIx64 " LineBuffer YUV:%4d RGB:%4d\n",
            mChannelFeature.hw_id, mFeature.planeId, mFeature.mask.mask,
            mLineBufferFeature.scaler_lbuffer_yuv, mLineBufferFeature.scaler_lbuffer_rgb);
    out += StringPrintf("\t\t         MOD:");
    for (const auto& modifier : mModifiers) {
        out += StringPrintf(" 0x%016" PRIx64, modifier);
    }
    out += StringPrintf("\n");

    return out;
}

} // namespace sunxi

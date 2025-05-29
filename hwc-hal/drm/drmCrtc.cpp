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

#include "drmCrtc.h"
#include "drmClient.h"
#include "drmHelper.h"
#include "drmProp.h"

namespace sunxi {

std::unique_ptr<DrmCrtc> DrmCrtc::create(
        ::android::base::borrowed_fd drmFd, uint32_t crtcId, uint32_t crtcIndexInResourcesArray)
{
    std::unique_ptr<DrmCrtc> crtc(new DrmCrtc(crtcId, crtcIndexInResourcesArray));

    DrmPropertyMap propMap = {
        {"ACTIVE", &crtc->mActive},
        {"MODE_ID", &crtc->mMode},
        {"OUT_FENCE_PTR", &crtc->mOutFence},
        {"GAMMA_LUT", &crtc->mGammaLut},
        {"GAMMA_LUT_SIZE", &crtc->mGammaLutSize},
        {"BACKEND_DATA", &crtc->mBackendData},
        {"brightness", &crtc->mBrightness},
        {"contrast", &crtc->mContrast},
        {"saturation", &crtc->mSaturation},
        {"hue", &crtc->mHue},
        {"SUNXI_CTM", &crtc->mColorMatrix},
        {"FEATURE", &crtc->mFeatureBlob},
        {"FRAME_RATE_CHANGE", &crtc->mFrameRateChange},
        {"SMC_MASTER_ENABLED", &crtc->mSmcMasterEnable},
    };

    PropertyCallback callback = [&](const char* name, uint64_t value) {
        if (std::string("FEATURE").compare(name) == 0) {
            drmModePropertyBlobPtr blob = drmModeGetPropertyBlob(drmFd.get(), value);
            if (!blob) {
                DLOGE("drmModeGetPropertyBlob %s failed!", name);
                return;
            }

            if (blob->length == sizeof(de_disp_feature)) {
                memcpy(&crtc->mFeature, blob->data, sizeof(crtc->mFeature));
            } else {
                memset(&crtc->mFeature, 0, sizeof(crtc->mFeature));
                DLOGE("de_disp_feature Blob version not match! maybe you should update the "
                      "'sunxi_drm.h'");
            }
            drmModeFreePropertyBlob(blob);
        }
    };

    DLOGD_IF(kTagDRMKMS, "Loading properties for crtc: %" PRIu32, crtcId);
    if (!loadDrmProperties(drmFd, crtcId, DRM_MODE_OBJECT_CRTC, propMap, callback)) {
        DLOGE("%s: Failed to load crtc properties.", __FUNCTION__);
        return nullptr;
    }

    // load the bootmode as the default mode
    drmModeCrtcPtr c;
    c = drmModeGetCrtc(drmFd.get(), crtcId);
    if (c) {
        if (c->mode_valid) {
            auto mode = DrmMode::create(drmFd, c->mode);
            if (mode) {
                crtc->mDefaultMode = std::move(mode);
                DLOGI("CRTC: %s", crtc->mDefaultMode->toString().c_str());
            }
        }
        drmModeFreeCrtc(c);
    } else {
        DLOGE("%s: Could not get crtc %u: %s", __FUNCTION__, crtcId, strerror(errno));
    }

    return crtc;
}

std::string DrmCrtc::toString() const
{
    return crtcFeatureToString(mFeature);
}

} // namespace sunxi

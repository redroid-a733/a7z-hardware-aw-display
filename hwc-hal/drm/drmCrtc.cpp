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
    };

    DLOGD_IF(kTagDRMKMS, "Loading properties for crtc: %" PRIu32, crtcId);
    if (!loadDrmProperties(drmFd, crtcId, DRM_MODE_OBJECT_CRTC, propMap)) {
        DLOGE("%s: Failed to load crtc properties.", __FUNCTION__);
        return nullptr;
    }

    return crtc;
}

} // namespace sunxi

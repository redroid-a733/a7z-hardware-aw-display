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

#ifndef _SUNXI_DRM_CRTC_
#define _SUNXI_DRM_CRTC_

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "drmProp.h"

namespace sunxi {

class DrmCrtc {
public:
    static std::unique_ptr<DrmCrtc> create(
        ::android::base::borrowed_fd drmFd, uint32_t crtcId, uint32_t crtcIndexInResourcesArray);

    ~DrmCrtc() { }

    uint32_t getId() const { return mId; }

    const DrmProp& getActiveProperty() const { return mActive; }
    const DrmProp& getModeProperty() const { return mMode; }
    const DrmProp& getOutFenceProperty() const { return mOutFence; }
    const DrmProp& getBrightnessProperty() const { return mBrightness; }
    const DrmProp& getContrastProperty() const { return mContrast; }
    const DrmProp& getSaturationProperty() const { return mSaturation; }
    const DrmProp& getHueProperty() const { return mHue; }
    const DrmProp& getBackendDataProperty() const { return mBackendData; }
    const DrmProp& getGammaLutProperty() const { return mGammaLut; }
    const DrmProp& getGammaLutSizeProperty() const { return mGammaLutSize; }
    const DrmProp& getColorMatrixProperty() const { return mColorMatrix; }
    uint32_t getIndexInResourcesArray() const { return mIndexInResourcesArray; }

private:
    DrmCrtc(uint32_t id, uint32_t index) : mId(id), mIndexInResourcesArray(index) { }

    friend class DrmPlane;

    const uint32_t mId = -1;
    const uint32_t mIndexInResourcesArray = -1;

    DrmProp mActive;
    DrmProp mMode;
    DrmProp mOutFence;

    DrmProp mBackendData;
    DrmProp mBrightness;
    DrmProp mContrast;
    DrmProp mSaturation;
    DrmProp mHue;
    DrmProp mGammaLut;
    DrmProp mGammaLutSize;
    DrmProp mColorMatrix;
};

} // namespace sunxi

#endif // !_SUNXI_DRM_CRTC_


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

#ifndef _SUNXI_DRM_CONNECTOR_
#define _SUNXI_DRM_CONNECTOR_

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "drmMode.h"
#include "drmProp.h"

namespace sunxi {

class DrmCrtc;

class DrmEncoder {
public:
    static std::unique_ptr<DrmEncoder> create(
        uint32_t id, uint32_t type, DrmCrtc* current, uint32_t possibleCrtc);

    uint32_t mId;
    uint32_t mEncoderType;
    uint32_t mPossibleCrtcsMask;
    DrmCrtc* mCurrentCrtc;

private:
    DrmEncoder(uint32_t id, uint32_t type, DrmCrtc* current, uint32_t possibleCrtc)
        : mId(id), mEncoderType(type), mPossibleCrtcsMask(possibleCrtc), mCurrentCrtc(current)
    { }
};

class DrmConnector {
public:
    static std::unique_ptr<DrmConnector> create(
        ::android::base::borrowed_fd drmFd, uint32_t connectorId);

    ~DrmConnector() { }

    uint32_t getId() const { return mId; }

    int priority() const;
    drmModeConnection connection() const { return mStatus; }
    uint32_t type() const { return mType; }
    uint32_t width() const;
    uint32_t height() const;
    float getRefreshRate() const;
    bool internal() const;
    bool compatible(const DrmCrtc* crtc);
    int setEncoder(std::vector<std::unique_ptr<DrmEncoder>>& encoders);
    int initBootstrpMode(const DrmMode* mode);
    void setActiveMode(uint32_t modeBlobId);
    std::string encoderInfoString() const;

    const DrmProp& getCrtcProperty() const { return mCrtc; }
    const DrmMode* getDefaultMode() const { return mModes[0].get(); }
    uint32_t getActiveModeId() const;
    std::vector<DrmMode> getSupportedModes() const;

    friend class DrmPipeline;
private:
    DrmConnector(uint32_t id) : mId(id) { }
    int syncFromHardware(::android::base::borrowed_fd drmFd);

    friend class DrmPlane;

    const uint32_t mId = -1;
    DrmProp mCrtc;
    DrmProp mEdidProp;
    std::optional<std::vector<uint8_t>> mEdid;

    mutable std::mutex mLock;
    uint32_t mType = DRM_MODE_CONNECTOR_Unknown;
    drmModeConnection mStatus = DRM_MODE_UNKNOWNCONNECTION;
    std::vector<std::unique_ptr<DrmMode>> mModes;
    std::unique_ptr<DrmMode> mActiveMode;

    std::vector<uint32_t> mSupportedEncoders;
    std::unique_ptr<DrmEncoder> mEncoder;
};

} // namespace sunxi

#endif // !_SUNXI_DRM_CONNECTOR_


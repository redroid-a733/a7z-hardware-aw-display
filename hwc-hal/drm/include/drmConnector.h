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
#include <map>

#include "drmHelper.h"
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

class DrmConnector : public Usage {
public:
    static std::unique_ptr<DrmConnector> create(
        ::android::base::borrowed_fd drmFd, uint32_t connectorId);

    ~DrmConnector() { }

    uint32_t getId() const { return mId; }
    uint32_t hwId() const { return (int)mHWIdProp.getValue() < 0 ? 0 : mHWIdProp.getValue(); }

    int priority() const;
    void setPriority(int priority) { mPriority = priority; }
    int bestCrtc() const;
    int node_path(std::string* str) const;
    void setBestCrtc(int bestCrtc) { mBestCrtc = bestCrtc; }
    drmModeConnection connection() const { return mStatus; }
    uint32_t type() const { return mType; }
    uint32_t width() const;
    uint32_t height() const;
    float getRefreshRate() const;
    bool internal() const;
    bool lcd() const;
    bool compatible(const DrmCrtc* crtc);
    int setEncoder(std::vector<std::unique_ptr<DrmEncoder>>& encoders);
    int initBootstrpMode(const DrmMode* mode);
    int setActiveMode(uint32_t modeBlobId);
    std::string encoderInfoString() const;

    const DrmProp& getCrtcProperty() const { return mCrtc; }
    const DrmProp& getPixelFormatProperty() const { return mPixelFormatProp; }
    const DrmProp& getDynamicRangeProperty() const { return mDynamicRangeProp; }
    const DrmMode* getDefaultMode() const;
    uint32_t getActiveModeId() const;
    std::vector<DrmMode> getSupportedModes() const;
    int getPixelFormatBitMasks(std::map<std::string, uint64_t>& bitmask) const;
    int getSupportedPixelFormats() const;
    int getPixelFormat() const;
    int getDynamicRangeBitMasks(std::map<std::string, uint64_t>& bitmask) const;
    int getSupportedDynamicRange() const;
    int getDynamicRange() const;

    // retrieve connection from underlay driver
    void retrieveConnectionFromDriver(::android::base::borrowed_fd drmFd);

    int syncFromHardware(::android::base::borrowed_fd drmFd);

    friend class DrmPipeline;
private:
    DrmConnector(::android::base::borrowed_fd drmFd_, uint32_t id)
        : drmFd(dup(drmFd_.get())), mId(id) { }

    friend class DrmPlane;

    ::android::base::unique_fd drmFd;
    const uint32_t mId = -1;
    DrmProp mCrtc;
    DrmProp mEdidProp;
    std::optional<std::vector<uint8_t>> mEdid;

    DrmProp mPixelFormatCapProp;
    DrmProp mPixelFormatProp;
    DrmProp mDynamicRangeCapProp;
    DrmProp mDynamicRangeProp;
    DrmProp mHWIdProp;
    DrmProp mPriorityProp;
    DrmProp mBestCrtcProp;
    DrmProp mNodePathProp;

    mutable std::mutex mLock;
    uint32_t mType = DRM_MODE_CONNECTOR_Unknown;
    drmModeConnection mStatus = DRM_MODE_UNKNOWNCONNECTION;
    std::vector<std::unique_ptr<DrmMode>> mModes;
    std::unique_ptr<DrmMode> mActiveMode;
    uint32_t mPhysicalWidth = 0;
    uint32_t mPhysicalHeight = 0;
    int32_t mPriority = -1;
    int32_t mBestCrtc = -1;
    char mDtsNodePath[256];

    std::vector<uint32_t> mSupportedEncoders;
    std::unique_ptr<DrmEncoder> mEncoder;
};

} // namespace sunxi

#endif // !_SUNXI_DRM_CONNECTOR_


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

#ifndef _SUNXI_DRM_MODE_H_
#define _SUNXI_DRM_MODE_H_

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <memory>
#include <string>
#include <math.h>

namespace sunxi {

class DrmMode {
public:
    static std::unique_ptr<DrmMode> create(
        ::android::base::borrowed_fd drmFd, const drmModeModeInfo& info);

    DrmMode();
    explicit DrmMode(const DrmMode& rhs);
    ~DrmMode();

    uint32_t getBlobId() const { return mBlobId; }
    const drmModeModeInfo getModeInfo() const { return mModeInfo; }
    std::string toString() const;

    bool equal(const DrmMode& rhs);
    bool equal(const drmModeModeInfo& info);

    static float refreshRate(const DrmMode* m) {
        const drmModeModeInfo info = m->getModeInfo();
        if (info.flags & DRM_MODE_FLAG_INTERLACE)
            return round(1000.0f * info.clock * 2 / ((float)info.vtotal * (float)info.htotal));
        else
            return round(1000.0f * info.clock / ((float)info.vtotal * (float)info.htotal));
    }
    static int64_t periodNanos(const DrmMode* m) { return 1000000000ULL / DrmMode::refreshRate(m); }

private:
    DrmMode(const drmModeModeInfo& info, uint32_t blobId)
          : mModeInfo(info),
            mBlobId(blobId)
    { }

    const drmModeModeInfo mModeInfo;
    const uint32_t mBlobId;
};

} // namespace sunxi

#endif

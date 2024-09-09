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

    const uint32_t clock;
    const uint16_t hdisplay;
    const uint16_t hsync_start;
    const uint16_t hsync_end;
    const uint16_t htotal;
    const uint16_t hskew;
    const uint16_t vdisplay;
    const uint16_t vsync_start;
    const uint16_t vsync_end;
    const uint16_t vtotal;
    const uint16_t vscan;
    const uint32_t vrefresh;
    const uint32_t flags;
    const uint32_t type;
    const std::string name;

    uint32_t getBlobId() const { return mBlobId; }
    std::string toString() const;

    static float refreshRate(const DrmMode* m) {
        return ceil(1000.0f * m->clock / ((float)m->vtotal * (float)m->htotal));
    }

    static int64_t periodNanos(const DrmMode* m) { return 1000000000ULL / DrmMode::refreshRate(m); }

private:
    DrmMode(const drmModeModeInfo& info, uint32_t blobId)
          : clock(info.clock),
            hdisplay(info.hdisplay),
            hsync_start(info.hsync_start),
            hsync_end(info.hsync_end),
            htotal(info.htotal),
            hskew(info.hskew),
            vdisplay(info.vdisplay),
            vsync_start(info.vsync_start),
            vsync_end(info.vsync_end),
            vtotal(info.vtotal),
            vscan(info.vscan),
            vrefresh(info.vrefresh),
            flags(info.flags),
            type(info.type),
            name(info.name),
            mBlobId(blobId)
    { }

    const uint32_t mBlobId;
};

} // namespace sunxi

#endif

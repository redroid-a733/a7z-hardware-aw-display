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

#include "drmMode.h"
#include "Debug.h"

namespace sunxi {

std::unique_ptr<DrmMode> DrmMode::create(
        ::android::base::borrowed_fd drmFd, const drmModeModeInfo& info)
{
    uint32_t blobId = 0;

    int ret = drmModeCreatePropertyBlob(drmFd.get(), &info, sizeof(info), &blobId);
    if (ret != 0) {
        DLOGE("%s: Failed to create mode blob: %s.", __FUNCTION__, strerror(errno));
        return nullptr;
    }

    return std::unique_ptr<DrmMode>(new DrmMode(info, blobId));
}

DrmMode::DrmMode()
    : clock(0),
      hdisplay(0),
      hsync_start(0),
      hsync_end(0),
      htotal(0),
      hskew(0),
      vdisplay(0),
      vsync_start(0),
      vsync_end(0),
      vtotal(0),
      vscan(0),
      vrefresh(0),
      flags(0),
      type(0),
      name(0),
      mBlobId(0)
{
}

DrmMode::DrmMode(const DrmMode& rhs)
    : clock(rhs.clock),
      hdisplay(rhs.hdisplay),
      hsync_start(rhs.hsync_start),
      hsync_end(rhs.hsync_end),
      htotal(rhs.htotal),
      hskew(rhs.hskew),
      vdisplay(rhs.vdisplay),
      vsync_start(rhs.vsync_start),
      vsync_end(rhs.vsync_end),
      vtotal(rhs.vtotal),
      vscan(rhs.vscan),
      vrefresh(rhs.vrefresh),
      flags(rhs.flags),
      type(rhs.type),
      name(rhs.name),
      mBlobId(rhs.getBlobId())
{
}

DrmMode::~DrmMode()
{
    // TODO: don't leak the blob.
}

std::string DrmMode::toString() const
{
    char str[64];
    snprintf(str, sizeof(str), "%dx%d@%.2fHz", hdisplay, vdisplay, DrmMode::refreshRate(this));
    return std::string(str);
}

} // namespace sunxi

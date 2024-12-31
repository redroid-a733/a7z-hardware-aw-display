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
    : mModeInfo({}),
      mBlobId(0)
{
}

DrmMode::DrmMode(const DrmMode& rhs)
    : mModeInfo(rhs.getModeInfo()),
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
    snprintf(str, sizeof(str), "%dx%d%c@%.2fHz",
             mModeInfo.hdisplay, mModeInfo.vdisplay,
             mModeInfo.flags & DRM_MODE_FLAG_INTERLACE ? 'I' : 'P',
             DrmMode::refreshRate(this));
    return std::string(str);
}

bool DrmMode::equal(const DrmMode& rhs)
{
    drmModeModeInfo modeInfo = rhs.getModeInfo();
    return !!!memcmp(&modeInfo, &mModeInfo, sizeof(mModeInfo));
}

bool DrmMode::equal(const drmModeModeInfo& info)
{
    return !!!memcmp(&info, &mModeInfo, sizeof(mModeInfo));
}

} // namespace sunxi

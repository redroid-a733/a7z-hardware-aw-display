/*
 * Copyright (C) 2023  Allwinnertech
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

#pragma once

#include <xf86drm.h>
#include <xf86drmMode.h>

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <ui/GraphicBuffer.h>

#include "OutputBuffer.h"
#include "Rect.h"
#include "drmClient.h"
#include "private_handle.h"

namespace sunxi {

/*
 * A RAII object that will clear a drm framebuffer upon destruction.
 */
class DrmBuffer
{
public:
    ~DrmBuffer() {
        mDrmClient.destroyDrmFramebuffer(this);
    }

    DrmBuffer(const DrmBuffer&) = delete;
    DrmBuffer& operator=(const DrmBuffer&) = delete;

    DrmBuffer(DrmBuffer&&) = delete;
    DrmBuffer& operator=(DrmBuffer&&) = delete;

    int init(uint32_t primeHandle, const private_handle_t* phandle);
    int init(uint32_t primeHandle, const OutputBuffer_t* buf);
    bool hasAfbcModifier() const;

private:
    friend class DrmClient;
    friend class DrmDisplay;
    friend class DrmPipeline;
    friend class DrmWriteback;

    DrmBuffer(DrmClient& drmClient) : mDrmClient(drmClient) {}
    int setupModifier(const private_handle_t* phandle);

    DrmClient& mDrmClient;

    uint32_t mWidth = 0;
    uint32_t mHeight = 0;
    uint32_t mDrmFormat = 0;
    uint32_t mPlaneFds[4] = {0, 0, 0, 0};
    uint32_t mPlaneHandles[4] = {0, 0, 0, 0};
    uint32_t mPlanePitches[4] = {0, 0, 0, 0};
    uint32_t mPlaneOffsets[4] = {0, 0, 0, 0};
    uint64_t mModifiers[4] = {0, 0, 0, 0};
    std::optional<uint32_t> mDrmFramebuffer;
};

class DrmBufferHelper {
public:
    static DrmBufferHelper& getInstance() {
        static DrmBufferHelper instance_;
        return instance_;
    }

    buffer_handle_t getDummyDrmBuffer();
    Rect getDummyBufferBounds() const;

private:
    DrmBufferHelper();
    android::sp<android::GraphicBuffer> mDummyBuffer;
};

} // namespace sunxi

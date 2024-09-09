/*
 * Copyright 2021 Allwinnertech
 * Author: yajianz <yajianz@allwinnertech.com>
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef __SUNXI_GRAPHIC_BUFFER_POOL__
#define __SUNXI_GRAPHIC_BUFFER_POOL__

#include <android-base/unique_fd.h>
#include <cutils/native_handle.h>
#include <utils/RefBase.h>

#include <ui/GraphicBuffer.h>
#include <ui/Fence.h>

namespace sunxi {

const int defaultGraphicBufferPoolDepth = 8;

using GraphicBuffer = android::GraphicBuffer;
using Fence = android::Fence;
using PixelFormat = android::PixelFormat;

class GraphicBufferPool {
public:
    GraphicBufferPool(int depth = defaultGraphicBufferPoolDepth);
    ~GraphicBufferPool();

    android::sp<GraphicBuffer> acquire(uint32_t width, uint32_t height, PixelFormat format,
                                       uint64_t usage);
    void release(const android::sp<GraphicBuffer>&, int fence);

private:
    inline void initBufferSlots();
    static inline bool needReallocate(const android::sp<GraphicBuffer>& buffer, uint32_t width,
                                      uint32_t height, PixelFormat format, uint64_t usage);

    struct BufferItem {
        uint64_t id;
        android::sp<GraphicBuffer> buffer;
        android::sp<Fence> fence;
        bool free;
    };

    static const int mMaxBufferItem = 8;
    const int mDepth;

    BufferItem mSlots[mMaxBufferItem];
    int mNextSlot;
};

} // namespace sunxi

#endif

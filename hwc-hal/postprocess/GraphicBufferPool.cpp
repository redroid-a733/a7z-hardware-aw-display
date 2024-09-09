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

#include "Debug.h"
#include "GraphicBufferPool.h"

namespace sunxi {

GraphicBufferPool::GraphicBufferPool(int depth):
    mDepth(depth),
    mNextSlot(0)
{
    initBufferSlots();
}

GraphicBufferPool::~GraphicBufferPool()
{
    initBufferSlots();
}

void GraphicBufferPool::initBufferSlots()
{
    for (int i = 0; i < mMaxBufferItem; i++) {
        mSlots[i].id = 0;
        mSlots[i].buffer = nullptr;
        mSlots[i].fence = nullptr;
        mSlots[i].free = true;
    }
}

android::sp<GraphicBuffer> GraphicBufferPool::acquire(uint32_t width, uint32_t height,
                                                      PixelFormat format, uint64_t usage)
{
    DTRACE_FUNC();

    BufferItem& item = mSlots[mNextSlot];

    // update next available buffer slot
    mNextSlot = (mNextSlot + 1) % mDepth;

    bool realloc = (item.buffer == nullptr)
            ? true
            : needReallocate(item.buffer, width, height, format, usage);

    if (realloc) {
        DTRACE_SCOPED("new GraphicBuffer");
        item.free = true;
        item.fence = Fence::NO_FENCE;
        item.buffer = new GraphicBuffer(width, height, format, usage);
        item.id = item.buffer->getId();
    } else if (!item.free) {
        /* should not got here */
        DLOGE("gpu-scaler operation out of sequence ???");
    }

    item.fence->waitForever("dec-release");
    item.free = false;

    return item.buffer;
}

void GraphicBufferPool::release(const android::sp<GraphicBuffer>& buffer, int fencefd)
{
    android::sp<Fence> fence = new Fence(fencefd);

    for (int i = 0; i < mDepth; i++) {
        BufferItem& item = mSlots[i];

        if (item.id == buffer->getId()) {
            item.free = true;
            item.fence = fence;
            break;
        }
    }
}

bool GraphicBufferPool::needReallocate(const android::sp<GraphicBuffer>& buffer, uint32_t width,
                                       uint32_t height, PixelFormat format, uint64_t usage)
{
    if ((buffer->getWidth() != width) || (buffer->getHeight() != height) ||
        (buffer->getPixelFormat() != format) || (buffer->getUsage() != usage)) {
        return true;
    }

    return false;
}

} // namespace sunxi

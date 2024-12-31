/*
 * Copyright (C) 2024  Allwinnertech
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

#include <algorithm>
#include <functional>
#include <limits>
#include <ostream>

#include <android/native_window.h>
#include <binder/IPCThreadState.h>
#include <binder/ProcessState.h>
#include <gui/BLASTBufferQueue.h>
#include <gui/ISurfaceComposer.h>
#include <gui/LayerState.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <private/gui/ComposerService.h>
#include <ui/Rect.h>
#include <utils/String8.h>

#include <math.h>
#include <math/vec3.h>
#include <stdlib.h>

#include "SimpleRender.h"

using namespace android;
using Transaction = SurfaceComposerClient::Transaction;

struct Options {
    int width;
    int height;
    int format;
};

static Options opts_{320, 240, HAL_PIXEL_FORMAT_YCRCB_420_SP /*HAL_PIXEL_FORMAT_RGBA_8888*/};

class CountProducerListener : public BnProducerListener {
public:
    void onBufferReleased() override {
        std::scoped_lock<std::mutex> lock(mMutex);
        mNumReleased++;
        mReleaseCallback.notify_one();
    }

    void waitOnNumberReleased(int32_t expectedNumReleased) {
        std::unique_lock<std::mutex> lock(mMutex);
        while (mNumReleased < expectedNumReleased) {
            if (mReleaseCallback.wait_for(lock, std::chrono::seconds(3)) == std::cv_status::timeout)
                printf("did not receive release !!!\n");
        }
    }

private:
    std::mutex mMutex;
    std::condition_variable mReleaseCallback;
    int32_t mNumReleased GUARDED_BY(mMutex) = 0;
};

class BBQSurfaceTest {
public:
    void setup() {
        mComposerClient = new SurfaceComposerClient;

        mContainerSurface =
                mComposerClient->createSurface(String8("yuvgl-container"), opts_.width, opts_.height,
                                               opts_.format,
                                               ISurfaceComposerClient::eFXSurfaceContainer,
                                               nullptr);
        Transaction t;
        t.setLayerStack(mContainerSurface, ui::DEFAULT_LAYER_STACK)
                .setLayer(mContainerSurface, std::numeric_limits<int32_t>::max())
                .setPosition(mContainerSurface, 100, 100)
                .show(mContainerSurface)
                .apply();

        mSurfaceControl =
                mComposerClient->createSurface(String8("yuvgl-surface"), opts_.width, opts_.height,
                                               opts_.format,
                                               ISurfaceComposerClient::eFXSurfaceBufferState,
                                               mContainerSurface->getHandle());

        t.clear();
        t.setLayerStack(mSurfaceControl, ui::DEFAULT_LAYER_STACK)
                .setLayer(mSurfaceControl, std::numeric_limits<int32_t>::max())
                .show(mSurfaceControl)
                .setDataspace(mSurfaceControl, ui::Dataspace::V0_BT709)
                .apply();

        mBlastBufferQueue = new BLASTBufferQueue("yuvgl-test", mSurfaceControl, opts_.width, opts_.height, opts_.format);
        mProducerListener = new CountProducerListener();

        mIProducer = mBlastBufferQueue->getIGraphicBufferProducer();

        mIProducer->setMaxDequeuedBufferCount(12);
        IGraphicBufferProducer::QueueBufferOutput qbOutput;
        mIProducer->connect(mProducerListener, NATIVE_WINDOW_API_MEDIA, false, &qbOutput);

        // Debug mode, just for test ...
        // mBlastBufferQueue->videoTunnelDebugEnable();

        int miniUndequeuedCount = 0;
        mIProducer->query(NATIVE_WINDOW_MIN_UNDEQUEUED_BUFFERS, &miniUndequeuedCount);
        printf("miniUndequeuedCount: %d\n", miniUndequeuedCount);

        initGraphicsBuffer(miniUndequeuedCount + 12);
    } 

    void initGraphicsBuffer(int bufferCount) {
        for (int i = 0; i < BufferQueueDefs::NUM_BUFFER_SLOTS; i++) {
            mSlots[i] = nullptr;
        }

        for (int i = 0; i < bufferCount; i++) {
            int slot;
            sp<Fence> fence;
            sp<GraphicBuffer> buf;
            auto ret = mIProducer->dequeueBuffer(&slot, &fence, opts_.width, opts_.height,
                                                 opts_.format, GRALLOC_USAGE_SW_WRITE_OFTEN,
                                                 nullptr, nullptr);
            if (ret == IGraphicBufferProducer::BUFFER_NEEDS_REALLOCATION) {
                mIProducer->requestBuffer(slot, &buf);
                mSlots[i] = buf;
                printf("init buffer slot: %02d\n", i);
            }
        }

        // cancel all
        sp<Fence> fake = new Fence(-1);
        for (int i = 0; i < BufferQueueDefs::NUM_BUFFER_SLOTS; i++) {
            if (mSlots[i] != nullptr) {
                status_t ret = mIProducer->cancelBuffer(i, fake);
                printf("cancel buffer slot: %02d, ret=%d\n", i, ret);
            }
        }
    }

    void fillBuffer(uint32_t* bufData, Rect rect, uint32_t stride, uint8_t r, uint8_t g,
                    uint8_t b) {
        for (uint32_t row = rect.top; row < rect.bottom; row++) {
            for (uint32_t col = rect.left; col < rect.right; col++) {
                uint8_t* pixel = (uint8_t*)(bufData + (row * stride) + col);
                *pixel = r;
                *(pixel + 1) = g;
                *(pixel + 2) = b;
                *(pixel + 3) = 255;
            }
        }
    }

    void swapBuffer(unsigned char red) {
        int slot;
        sp<Fence> fence;
        sp<GraphicBuffer> buf;
        auto ret = mIProducer->dequeueBuffer(&slot, &fence, opts_.width, opts_.height, opts_.format,
                                             GRALLOC_USAGE_SW_WRITE_OFTEN, nullptr, nullptr);

        if (ret == IGraphicBufferProducer::BUFFER_NEEDS_REALLOCATION) {
            mIProducer->requestBuffer(slot, &buf);
            mSlots[slot] = buf;
        } else {
            buf = mSlots[slot];
        }

        uint32_t* bufData;
        buf->lock(static_cast<uint32_t>(GraphicBuffer::USAGE_SW_WRITE_OFTEN),
                  reinterpret_cast<void**>(&bufData));
        fillBuffer(bufData, Rect(buf->getWidth(), buf->getHeight()), buf->getStride(), red, 30, 40);
        buf->unlock();

        IGraphicBufferProducer::QueueBufferOutput qbOutput;
        IGraphicBufferProducer::QueueBufferInput input(systemTime(), true /* autotimestamp */,
                                                       HAL_DATASPACE_UNKNOWN,
                                                       Rect(opts_.width, opts_.height),
                                                       NATIVE_WINDOW_SCALING_MODE_FREEZE, 0,
                                                       Fence::NO_FENCE);
        mIProducer->queueBuffer(slot, input, &qbOutput);
    }

    void swapBuffer(const std::function<void(android::sp<android::GraphicBuffer>&)>& drawFunc)
    {
        int slot;
        sp<Fence> fence;
        sp<GraphicBuffer> buf;
        auto ret = mIProducer->dequeueBuffer(&slot, &fence, opts_.width, opts_.height, opts_.format,
                GRALLOC_USAGE_SW_WRITE_OFTEN, nullptr, nullptr);

        if (ret == IGraphicBufferProducer::BUFFER_NEEDS_REALLOCATION) {
            mIProducer->requestBuffer(slot, &buf);
            mSlots[slot] = buf;
        } else {
            buf = mSlots[slot];
        }

        drawFunc(buf);

        IGraphicBufferProducer::QueueBufferOutput qbOutput;
        IGraphicBufferProducer::QueueBufferInput input(systemTime(), true /* autotimestamp */,
                opts_.format == HAL_PIXEL_FORMAT_RGBA_8888 ? HAL_DATASPACE_UNKNOWN
                                                           : HAL_DATASPACE_STANDARD_BT709,
                Rect(opts_.width, opts_.height), NATIVE_WINDOW_SCALING_MODE_FREEZE, 0,
                Fence::NO_FENCE);
        mIProducer->queueBuffer(slot, input, &qbOutput);
    }

private:
    sp<SurfaceComposerClient> mComposerClient;
    sp<SurfaceControl> mContainerSurface;
    sp<SurfaceControl> mSurfaceControl;

    sp<BLASTBufferQueue> mBlastBufferQueue;
    sp<IGraphicBufferProducer> mIProducer;
    sp<CountProducerListener> mProducerListener;

    sp<GraphicBuffer> mSlots[BufferQueueDefs::NUM_BUFFER_SLOTS];
};

int main(int /*argc*/, char** /*argv*/)
{
    ProcessState::self()->setThreadPoolMaxThreadCount(4);
    ProcessState::self()->startThreadPool();

    std::unique_ptr<BBQSurfaceTest> bbq = std::make_unique<BBQSurfaceTest>();
    bbq->setup();

    SimpleRender* render = new SimpleRender();
    render->init();

    while (true) {
        bbq->swapBuffer([&](android::sp<android::GraphicBuffer>& buf) { render->draw(buf); });
        usleep(1000 * 16);
    }

    IPCThreadState::self()->joinThreadPool();
    return 0;
}


/*
 * Copyright (C) 2024  Allwinnertech
 * Author: AW-SWC-GTD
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

#include <android-base/stringprintf.h>
#include <thread>
#include "GraphicBufferPool.h"
#include "ui/GraphicBuffer.h"

#include <Debug.h>
#include <syncfence.h>
#include "PostProcessManager.h"
#include "private_handle.h"
#include "utils.h"

using android::base::StringPrintf;

namespace sunxi {

std::unique_ptr<PostProcessManager> PostProcessManager::create(PostProcess::PPType type)
{
    android::base::unique_fd sync(initSwsyncTimeline());
    if (sync < 0) {
        DLOGE("initSwsyncTimeline failure: %s", strerror(errno));
        return nullptr;
    }

    auto pcore = PostProcess::create(type);
    if (pcore) {
        std::unique_ptr<PostProcessManager> mgr(
                new PostProcessManager(type, sync.release(), pcore));
        DLOGI("sunxi postprocess: %d", type);
        return mgr;
    }

    return nullptr;
}

PostProcessManager::PostProcessManager(
        PostProcess::PPType type, int swsyncfd, std::unique_ptr<PostProcess>& core)
    : mType(type), mSwsyncTimeline(swsyncfd), mCore(std::move(core)), mThreadStop(false)
{
    mSignaledPtValue = mTimelineValue = 0;
    mBufferPool = std::make_unique<GraphicBufferPool>(3);

    mPPThread = std::thread(&PostProcessManager::threadLoop, this);
    pthread_setname_np(mPPThread.native_handle(), "pp-thread");
}

PostProcessManager::~PostProcessManager()
{
    {
        std::lock_guard<std::mutex> lock(mTaskLock);
        mThreadStop = true;
        mCondition.notify_all();
    }
    mPPThread.join();
}

int PostProcessManager::tryPostProcess(const std::shared_ptr<Layer>& layer, Rect viewport)
{
    PostProcess::Output output;
    PostProcess::Input input;

    input.source = layer->bufferHandle();
    input.format = static_cast<android_pixel_format_t>(getLayerPixelFormat(layer));
    input.crop = layer->sourceCrop();
    input.displayFrame = layer->displayFrame();
    input.transform = static_cast<hwc_transform_t>(layer->transform());

    const private_handle_t* phandle = from(layer->bufferHandle());
    input.width = getAllocWidth(phandle);
    input.height = getAllocHeight(phandle);
    input.viewport = viewport;

    if (mCore->capable(input, output)) {
        const uint64_t OutputBufferUsage = android::GraphicBuffer::USAGE_HW_TEXTURE |
                                           android::GraphicBuffer::USAGE_SW_WRITE_RARELY |
                                           android::GraphicBuffer::USAGE_HW_2D;
        android::sp<android::GraphicBuffer> outBuf = mBufferPool->acquire(
                output.width, output.height, (PixelFormat)output.format, OutputBufferUsage);
        if (outBuf) {
            android::base::unique_fd fence(dup(layer->acquireFence()));
            return enqueueTask(input, fence, outBuf);
        }
        DLOGE("acquire postprocess buffer failure!");
    }

    mDebugInfo.active = false;
    return -EINVAL;
}

class PostProcessManager::AsyncTask {
public:
    static std::shared_ptr<AsyncTask> create(
            const PostProcess::Input& input, android::sp<GraphicBuffer>& outBuf)
    {
        auto& mapper = android::GraphicBufferMapper::get();
        const native_handle_t* rawHandle = input.source;
        const native_handle_t* newHandle = nullptr;

        if (!rawHandle || (!rawHandle->numFds && !rawHandle->numInts)) {
            return nullptr;
        }

        // we import and use the new buffer_handle_t
#if PLATFORM_SDK_VERSION <= 33
        const uint64_t OutputBufferUsage = android::GraphicBuffer::USAGE_HW_TEXTURE;
        // TODO: the importBuffer stride maybe wrong !!!
        android::status_t status = mapper.importBuffer(rawHandle, input.width, input.height, 1, input.format, OutputBufferUsage, input.width, &newHandle);
#else
        android::status_t status = mapper.importBufferNoValidate(rawHandle, &newHandle);
#endif
        if (status == android::OK) {
            PostProcess::Input data{newHandle, input.format, input.width, input.height, input.crop, input.displayFrame, input.transform, input.viewport};
            return std::shared_ptr<AsyncTask>(new AsyncTask(mapper, data, outBuf));
        }
        return nullptr;
    }

    ~AsyncTask()
    {
        if (mInput.source) {
            mMapper.freeBuffer(mInput.source);
            mInput.source = nullptr;
        }
    }

    friend class PostProcessManager;

private:
    AsyncTask(android::GraphicBufferMapper& mapper, const PostProcess::Input& data,
            android::sp<GraphicBuffer>& outBuf)
        : mTaskId(mNextTaskId++), mMapper(mapper), mInput(data), mOutputBuffer(outBuf)
    {
    }

private:
    static std::atomic<int> mNextTaskId;

    const int mTaskId;
    android::GraphicBufferMapper& mMapper;

    PostProcess::Input mInput;
    android::sp<GraphicBuffer> mOutputBuffer;

    // mOutputBuffer can't be accessed until the acquireFence has been signal
    android::base::unique_fd mAcquireFence;
    android::base::unique_fd mInputBufferFence;

    unsigned int mSyncFencePt = 0;
};

std::atomic<int> PostProcessManager::AsyncTask::mNextTaskId = 0;

int PostProcessManager::enqueueTask(const PostProcess::Input& input,
        android::base::unique_fd& fence, android::sp<android::GraphicBuffer>& outBuf)
{
    std::lock_guard<std::mutex> lock(mTaskLock);

    if (mCurrent) {
        DLOGW("PostProcess AsyncTask not post yet!");
        terminateTask(mCurrent);
    }

    std::shared_ptr<AsyncTask> task = AsyncTask::create(input, outBuf);
    if (!task) {
        return -EINVAL;
    }

    task->mSyncFencePt = (++mTimelineValue);
    int fencefd = fence_create(mSwsyncTimeline.get(), "pp.fence", task->mSyncFencePt);
    if (fencefd < 0) {
        DLOGE("fence create failed: %s", strerror(errno));
        fencefd = -1;
    }
    task->mAcquireFence.reset(fencefd);
    task->mInputBufferFence = std::move(fence);

    mPendingTasks.push(task);
    mCondition.notify_all();

    mCurrent = task;

    mDebugInfo.active = true;
    mDebugInfo.frameCount++;
    mDebugInfo.crop = input.crop;
    mDebugInfo.output[0] = outBuf->getWidth();
    mDebugInfo.output[1] = outBuf->getHeight();

    return 0;
}

void PostProcessManager::terminateTask(std::shared_ptr<AsyncTask>& task, int releaseFence)
{
    mBufferPool->release(task->mOutputBuffer, releaseFence);
    task.reset();
}

int PostProcessManager::getPostProcessOutput(PostProcess::Output& output)
{
    std::lock_guard<std::mutex> lock(mTaskLock);
    if (mCurrent) {
        output.format =
                static_cast<android_pixel_format_t>(mCurrent->mOutputBuffer->getPixelFormat());
        output.width = mCurrent->mOutputBuffer->getWidth();
        output.height = mCurrent->mOutputBuffer->getHeight();
        output.outbuf = mCurrent->mOutputBuffer->getNativeBuffer()->handle;
        output.fence = mCurrent->mAcquireFence.release();
        return 0;
    }
    return -EINVAL;
}

void PostProcessManager::onDisplayed(int releaseFenceFd)
{
    std::lock_guard<std::mutex> lock(mTaskLock);
    if (mCurrent) {
        terminateTask(mCurrent, releaseFenceFd);
    } else {
        close(releaseFenceFd);
    }
}

void PostProcessManager::onDisable()
{
    mCore->disable();
    mDebugInfo.active = false;
}

void PostProcessManager::threadLoop()
{
    DLOGI("PostProcess thread start.");

    mCore->initialize();

    while (!mThreadStop) {
        std::queue<std::shared_ptr<AsyncTask>> pendingTasks;
        { // scope of mTaskLock
            std::unique_lock<std::mutex> lock(mTaskLock);
            if (mPendingTasks.empty() && !mThreadStop) {
                mCondition.wait(lock);
            }
            pendingTasks.swap(mPendingTasks);
        }

        while (!pendingTasks.empty()) {
            const int defaultFenceTimeOutMs = 3000;
            const std::shared_ptr<AsyncTask>& task = pendingTasks.front();
            {
                DTRACE_SCOPED("wait-src-fence");
                sync_wait(task->mInputBufferFence.get(), defaultFenceTimeOutMs);
            }

            DTRACE_SCOPED("postprocess");
            int err = mCore->perform(task->mInput, task->mOutputBuffer->getNativeBuffer());
            if (err != 0) {
                DLOGW("PostProcess return error !");
            }
            onTaskFinished(task);
            dumpPostProcessBuffer(task.get());
            pendingTasks.pop();
        }
    }

    mCore->terminated();
}

void PostProcessManager::dumpPostProcessBuffer(const AsyncTask* task)
{
    if (CC_LIKELY(!DumpBufferRequest::get().requestDump(
                DumpBufferRequest::eHardwarePostProcessBuffer))) {
        return;
    }

    char path[128] = {0};
    sprintf(path, "/data/pp_out_dump_%s_%dx%d_%u.dat",
            getHalPixelFormatString(task->mOutputBuffer->getPixelFormat()),
            task->mOutputBuffer->getWidth(), task->mOutputBuffer->getHeight(), mTimelineValue);
    dumpBuffer(task->mOutputBuffer->getNativeBuffer()->handle, path);

    sprintf(path, "/data/pp_in_dump_%s_%dx%d_%u.dat", getHalPixelFormatString(task->mInput.format),
            task->mInput.width, task->mInput.height, mTimelineValue);
    dumpBuffer(task->mInput.source, path);
}

void PostProcessManager::onTaskFinished(const std::shared_ptr<AsyncTask>& task)
{
    std::lock_guard<std::mutex> lock(mTaskLock);

    ++mSignaledPtValue;
    if (mSignaledPtValue != task->mSyncFencePt) {
        DLOGW("fence timeline corruption, mTimelineValue=%d mSignaledPtValue=%d mSyncFencePt=%d",
                mTimelineValue, mSignaledPtValue, task->mSyncFencePt);
    }
    fence_timeline_inc(mSwsyncTimeline.get(), 1);
}

int PostProcessManager::initSwsyncTimeline()
{
    int fd = fence_timeline_create();
    if (fd < 0) {
        DLOGE("sw sync timeline create failed: %s", strerror(errno));
        return -EINVAL;
    }
    return fd;
}

void PostProcessManager::dump(std::string& out)
{
    std::lock_guard<std::mutex> lock(mTaskLock);
    out += StringPrintf("\nPostprocess type: %d\n", mType);
    out += StringPrintf("\t%s\n", mDebugInfo.active ? "ENABLE" : "DISABLE");

    if (mDebugInfo.active) {
        out += StringPrintf("\tframe count: %" PRId64 "\n", mDebugInfo.frameCount);
        out += StringPrintf("\tsource crop: [%d %d %d %d] --> %dx%d\n", mDebugInfo.crop.left,
                mDebugInfo.crop.top, mDebugInfo.crop.right, mDebugInfo.crop.bottom,
                mDebugInfo.output[0], mDebugInfo.output[1]);
    }
}

} // namespace sunxi

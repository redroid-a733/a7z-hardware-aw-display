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

#ifndef SUNXI_HWC_POST_PROCESS_MANAGER_H_
#define SUNXI_HWC_POST_PROCESS_MANAGER_H_

#include <mutex>
#include <queue>
#include <thread>

#include <Layer.h>
#include <android-base/unique_fd.h>
#include "GraphicBufferPool.h"
#include "postprocess/postprocess.h"

namespace sunxi {

class PostProcessManager {
public:
    static std::unique_ptr<PostProcessManager> create(
            PostProcess::PPType = PostProcess::POST_PROCESS_DUMMY);

    ~PostProcessManager();
    int tryPostProcess(const std::shared_ptr<Layer>& layer, Rect viewport);
    int getPostProcessOutput(PostProcess::Output& output);
    void onDisplayed(int releaseFenceFd);
    void onDisable();
    void dump(std::string& out);

private:
    static int initSwsyncTimeline();

    class AsyncTask;

    PostProcessManager(PostProcess::PPType type, int swsyncfd, std::unique_ptr<PostProcess>& core);
    void threadLoop();
    int enqueueTask(const PostProcess::Input& input, android::base::unique_fd& fence,
            android::sp<android::GraphicBuffer>& outBuf);
    void onTaskFinished(const std::shared_ptr<AsyncTask>& task);
    void terminateTask(std::shared_ptr<AsyncTask>& task, int releaseFence = -1);
    void dumpPostProcessBuffer(const AsyncTask* task);

private:
    PostProcess::PPType mType;
    android::base::unique_fd mSwsyncTimeline;
    unsigned int mTimelineValue;
    unsigned int mSignaledPtValue;

    std::unique_ptr<GraphicBufferPool> mBufferPool;
    std::unique_ptr<PostProcess> mCore;

    bool mThreadStop;
    std::condition_variable mCondition;
    std::thread mPPThread;

    mutable std::mutex mTaskLock;
    std::shared_ptr<AsyncTask> mCurrent;
    std::queue<std::shared_ptr<AsyncTask>> mPendingTasks;

    // debug data for postprocess tracing
    struct DebugInfo {
        bool active = 0;
        uint64_t frameCount = 0;
        hwc_rect_t crop;
        int output[2];
    };
    DebugInfo mDebugInfo;
};

} // namespace sunxi
#endif // !SUNXI_HWC_POST_PROCESS_MANAGER_H_


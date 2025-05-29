/*
 * Copyright (C) 2016 The Android Open Source Project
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

#ifndef _DISP2_COMPOSITOR_H_
#define _DISP2_COMPOSITOR_H_

#include <memory>
#include <optional>
#include <thread>
#include <queue>
#include <future>

#ifdef HWC_USE_STRATEGY_NEXT
#include "ChannelConfig.h"
#include "planner.h"
#else
#include "LayerPlanner.h"
#include "deperf.h"
#define HWC_DE_PERF_ENABLED (1)
#endif

#include "FramerateAuditor.h"
#include "PerfMonitor.h"
#include "ScreenTransform.h"
#include "hardware/sunxi_display2.h"
#include "scope_lock.h"

namespace sunxi {

#ifdef HWC_USE_STRATEGY_NEXT
using PlanConstraint = DisplayConstraint;
#endif

class Compositor;

// Separate thread to handle commit task
class CommitThread {
public:
    explicit CommitThread(Compositor& c);
   ~CommitThread();

    struct Frame;
    void start(const char* name);
    void stop();
    void queueFrame(std::unique_ptr<Frame> newframe);
    static std::unique_ptr<Frame> createFrame(int layerCount);
    void dump(std::string& out) const;

    //for sync commit
    void waitForCommitFinish();
    void commitFinish();

private:
    void threadLoop();
    void commitFrame(Frame* frame);

private:
    static const int mMaxQueuedFrame = 32;
    Compositor& mCompositor;
    std::string mName;
    std::thread mThread;
    std::atomic<bool> mRunning;
    mutable std::mutex mLock;
    mutable std::condition_variable mCondition;
    std::queue<std::unique_ptr<Frame>> mPendingFrames;
    std::unique_ptr<Frame> mPrevFrame;
    PerfMonitor mPerf;

    // for sync commit
    mutable std::mutex mSyncCommitLock;
    mutable std::condition_variable mSyncCommitCondition;
};

class CompositionEngine;
class RotatorManager;
using Frame = CommitThread::Frame;
using RefreshCallback = std::function<void()>;
class PostProcessManager;

typedef struct OutputBuffer OutputBuffer_t;

class Compositor : public FramerateAuditor::OutputFreezedHandler {
public:
    Compositor();
   ~Compositor();

    void setScreenSize(int width, int height);
    void setFramebufferSize(int width, int height);
    void setContentMargin(int l, int r, int t, int b);
    void setDataSpace(int dataspace);
    void setMaxLuminance(int maxLuminance);
    void setDisplaydCb(void* cb);
    void set3DMode(int mode);
    void setCompositionEngine(const std::shared_ptr<CompositionEngine>& engine);
    void setRotatorManager(const std::shared_ptr<RotatorManager>& rotator);
    void tryChangeDataSpace(CompositionContext *ctx, std::unique_ptr<PlanConstraint>& constraint);
    void prepare(CompositionContext *ctx);
    void commit(CompositionContext *ctx);
    void debugFreezeCheck(CompositionContext* ctx);
    void blank(bool enabled);
    void setTraceNameSuffix(const char *suffix);
    void skipFrameEnable(bool enabled);
    void setPrimary(bool isPrimary);
    void setColorTransform(const float *matrix, int32_t hint);
    void setRefreshCallback(RefreshCallback cb);
    void setForceClientCompositionOnFreezed(bool enable);
    void setCompositionStrategy(int strategy);
    int setPostprocess(bool enable);
    int freeze(bool freeze);
    void dump(std::string& out);

    friend class CommitThread;
private:
    std::unique_ptr<PlanConstraint> createPlanConstraint();
    int setupFrame(unsigned int frameNumber);
    void dumpInputBuffer(CompositionContext* ctx);
    int setupLayerConfig(const std::shared_ptr<ChannelConfig>& cfg, int slotIndex,
            disp_layer_config2 *hwlayer, unsigned int frameNumber);
    int setupColorModeLayer(
            const std::shared_ptr<Layer>& layer, disp_layer_config2* hwlayer);
    void onOutputFreezed(bool freezed);
    unsigned int getIonMetadataFlag(buffer_handle_t handle);
    void parseMetadata(buffer_handle_t buf, int layer_dataspace);
    void setupMetadata(buffer_handle_t buf, disp_layer_info2 *layer_info);
    void setup3dUiLayer(disp_layer_info2 *layer_info);
    void setup3dVideoLayer(disp_layer_info2 *layer_info);
    StrategyType pickCompositionStrategy() const;
    const Layer* postprocess(CompositionContext* ctx, std::vector<std::shared_ptr<ChannelConfig>>& configs);
    void computeRotatedBufferCrop(const Layer* layer, const OutputBuffer_t* rotatedBuf, hwc_rect_t& outcrop);

    std::string mDebugName;
    std::shared_ptr<CompositionEngine> mDisplayEngine;
    std::shared_ptr<RotatorManager> mRotator;

    // PostProcess for video layers
    std::unique_ptr<PostProcessManager> mPostProcess;
    // mShadowLayer: hosting postprocess output buffer and request mRotator
    //  for further buffer transform, when the ppBuffer need to rotate.
    std::shared_ptr<Layer> mShadowLayer = nullptr;
    bool mRequestDestroy = false;
    std::packaged_task<void()> mDestroyPostProcessTask;

    bool mOutput3D;
    // when mBlankOutput == true, not any frame will send to driver
    bool mBlankOutput;

    bool mFreezeContent;
    // use to exit current freezed state and freeze next frame
    // increase when user repeatedly request freeze
    unsigned int mFreezeCount;

#ifdef HWC_USE_STRATEGY_NEXT
    LayerPlanner mLayerPlanner;
    std::unique_ptr<PlanningResult> mAssignment;
    // Hook for format/scaler/rotate capabilities detect
    std::shared_ptr<DisplayConstraint::IHWLayerDetector> mLayerDetector;
#else
    LayerPlanner mLayerPlanner;
    std::unique_ptr<PlanningOutput> mAssignment;
    // Hook for format/scaler/rotate capabilities detect
    std::shared_ptr<PlanConstraint::IHWLayerDetector> mLayerDetector;
#endif

    // Framebuffer to screen transform
    ScreenTransform mTransform;

    // commit thread
    std::unique_ptr<Frame> mCurrentFrame;
    std::unique_ptr<CommitThread> mCommitThread;

    // mutex to protect commit process
    std::mutex mLock;
    ScopeLock mCompositionLock;
    uniquefd mPreviousPresentFence;
    std::string mTraceNameSuffix;

    // when external display 's vsync frequency is slow then primary display,
    // the queued frame will block on commit thread,
    // so that we should enable skip frame feature for external display.
    bool mSkipFrameEnabled;
    unsigned int mLastDropFrameNumber{0};

    // color transform which will be applied after composition.
    android_color_transform_t mColorTransform;
    float mColorMatrix[16];

    // When Android stops committing for a period of time, use GPU composition to save power:
    // 1. set composition strategy as eGPUOnly
    // 2. callback into composer service for requesting a whole screen refresh.
    bool mCommitIdle;
    bool mCommitVideo;
    bool mForceClientCompositionOnOutputFreezed;
    bool mPrimary;
    bool mDramServiceAvailable;
    FramerateAuditor mFrameRateAuditor;
    RefreshCallback mRefreshCallback;
    int mDataspace;
    int mMaxLuminance;
    void* mDisplaydCb;
    enum display_3d_mode m3Dmode;

    // Override composition strategy for debug purpose
    std::optional<StrategyType> mUserSpecifiedStrategy{std::nullopt};

#ifdef HWC_DE_PERF_ENABLED
    std::unique_ptr<DePerf> mDePerf;
#endif
    int mCompressType;
};

} // namespace sunxi

#endif

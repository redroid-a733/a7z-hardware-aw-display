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

#ifndef _SUNXI_DRM_COMPOSITOR_H_
#define _SUNXI_DRM_COMPOSITOR_H_

#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <thread>

#include "FramerateAuditor.h"
#include "ScreenTransform.h"
#include "drmPipeline.h"
#include "planner.h"

namespace sunxi {

using RefreshCallback = std::function<void()>;

struct OutputBuffer;
class RotatorManager;
class PostProcessManager;
class DePerf;

class Compositor : public FramerateAuditor::OutputFreezedHandler {
public:
    Compositor(DrmPipeline& pipeline);
   ~Compositor();

    void planning(CompositionContext* ctx, std::vector<LayerData>& composition);
    void postCommit(CompositionContext* ctx);

    void setTraceNameSuffix(const char* suffix);
    void setScreenSize(int width, int height);
    void setFramebufferSize(int width, int height);
    void setContentMargin(int l, int r, int t, int b);
    void setForceClientCompositionOnFreezed(bool enable);
    void setCompositionStrategy(int strategy);
    void setRefreshCallback(RefreshCallback cb);
    const ScreenTransform* getScreenTransform() const { return &mTransform; }

    int setPostprocess(bool enabled);
    int freeze(bool freeze);
    void dump(std::string& out);

private:
    std::shared_ptr<DisplayConstraint> createPlanConstraint(const DrmPipeline::Info& info);
    void onOutputFreezed(bool freezed);
    StrategyType pickCompositionStrategy(bool videopresent) const;

    #ifdef LEGACY_STRATEGY
    // compute score by channel attr, we will use the score to pick a
    // drm plane to host this channel layer.
    int channelAttrToFeatureScore(const std::shared_ptr<ChannelConfig>& ch);
    std::tuple<int, DrmPlane::FeatureInfo> getDrmPlaneByFeatureScore(
            std::vector<DrmPlane::FeatureInfo>& features, int score);

    bool GaleShapleyMatching(const std::vector<std::shared_ptr<ChannelConfig>>& channels,
                             DrmPipeline::Info& pipelineInfo, std::vector<LayerData>& composition);
    #endif

    void computeRotatedBufferCrop(const Layer* layer, const OutputBuffer* rotatedBuf, hwc_rect_t& crop);
    const Layer* postprocess(CompositionContext* ctx, std::vector<LayerData>& composition);
    int getConnectorModeMaxfps(DrmPipeline& pipeline);

    std::string& dumpLayerPlannerResult();
    void dumpInputBuffer(CompositionContext* ctx);
    void debugFreezeCheck(CompositionContext* ctx);

    std::mutex mLock;
    std::string mDebugName;
    std::string mTraceNameSuffix;
    // LayerPlanner and drm plane debug info
    std::string mDebugInfo;

    DrmPipeline& mPipeline;
    LayerPlanner mLayerPlanner;
    std::unique_ptr<PlanningResult> mAssignment;
    bool mPresentVideo = false;

    // Framebuffer compress type: None(0) / AFBC(1) / TFBC(2)
    int mCompressType;

    // Framebuffer to screen transform
    ScreenTransform mTransform;

    // Hardware Rotator for rotated layer buffer
    std::unique_ptr<RotatorManager> mRotator;

    // PostProcess for video layers
    std::unique_ptr<PostProcessManager> mPostProcess;
    // mShadowLayer: hosting postprocess output buffer and request mRotator
    //  for further buffer transform, when the ppBuffer need to rotate.
    std::shared_ptr<Layer> mShadowLayer = nullptr;
    bool mRequestDestroy = false;
    std::packaged_task<void()> mDestroyPostProcessTask;

    // Hook for format/scaler/rotate capabilities detect
    std::shared_ptr<DisplayConstraint::IHWLayerDetector> mLayerDetector;

    int mMaxDevicefps;

    bool mFreezeContent;
    // use to exit current freezed state and freeze next frame
    // increase when user repeatedly request freeze
    unsigned int mFreezeCount;
    bool mForceClientCompositionOnOutputFreezed;
    bool mCommitIdle;

    FramerateAuditor mFrameRateAuditor;
    RefreshCallback mRefreshCallback;

    // Override composition strategy for debug purpose
    std::optional<StrategyType> mUserSpecifiedStrategy{std::nullopt};

    std::unique_ptr<DePerf> mDePerf;
};

} // namespace sunxi

#endif

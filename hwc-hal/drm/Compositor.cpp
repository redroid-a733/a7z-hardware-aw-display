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

#include <queue>
#include <thread>

#include <android-base/stringprintf.h>
#include <cutils/properties.h>
#include <processgroup/sched_policy.h>
#include <sync/sync.h>
#include <sys/resource.h>

#include "Compositor.h"
#include "ConfigManager.h"
#include "Debug.h"
#include "Display.h"
#include "DramDfsService.h"
#include "FramerateAuditor.h"
#include "HardwareRotator.h"
#include "OutputBuffer.h"
#include "RotatorManager.h"
#include "drmHelper.h"
#include "drmPerf.h"
#include "drmPipeline.h"
#include "errorcode.h"
#include "private_handle.h"
#include "utils.h"
#include "PostProcessManager.h"

using android::base::StringPrintf;

namespace sunxi {

class LayerDetector : public DisplayConstraint::IHWLayerDetector {
public:
    LayerDetector(ScreenTransform& transform, RotatorManager* rotator, int maxfps)
        : mTransform(transform), mRotator(rotator), mMaxfps(maxfps)
    { }
    int capable(const std::shared_ptr<Layer>& layer);

private:
    bool afbcBufferScaleCheck(int defreq, const ScreenTransform& transform,
                              const hwc_rect_t& crop, const hwc_rect_t& frame);
    const ScreenTransform& mTransform;
    RotatorManager* mRotator;
    int mMaxfps;
};

/*
 * check if de can handle ui scale.
 *
 * input params:
 * ovlw, ovlh : source size
 * outw, outh : frame size
 * lcdw, lcdh : screen size
 * lcd_fps : frame rate in Hz
 * de_freq : de clock freqence in Hz
 *
 * return:
 * 1 -- can use de scale
 * 0 -- can NOT use de scale
 */
#define max(a,b) ((a) > (b) ? (a) : (b))
#define min(a,b) ((a) < (b) ? (a) : (b))
static int de_scale_capability_detect(
        unsigned int ovlw, unsigned int ovlh,
        unsigned int outw, unsigned int outh,
        unsigned long long lcdw,
        unsigned long long lcdh,
        unsigned long long lcd_fps,
        unsigned long long de_freq)
{
    unsigned long long de_freq_req;
    unsigned long long lcd_freq;
    unsigned long long layer_cycle_num;
    unsigned int dram_efficience = 95;

    /*
     *  ovlh > outh : vertical scale down
     *  ovlh < outh : vertical scale up
     */
    if (ovlh > outh)
        layer_cycle_num = max(ovlw, outw) + max((ovlh - outh) * ovlw / outh, lcdw - outw);
    else
        layer_cycle_num = max(ovlw, outw) + (lcdw - outw);

    lcd_freq = (lcdh) * (lcdw) * (lcd_fps) * 10 / 9;
    de_freq_req = lcd_freq * layer_cycle_num * 100 / dram_efficience;
    de_freq_req = de_freq_req / lcdw;

    DLOGI_IF(kTagScaler, "de_freq_req %d lcd_fps %d lcd_freq %d layer_cycle_num %d", de_freq_req, lcd_fps, lcd_freq, layer_cycle_num);

    if (de_freq > de_freq_req)
        return 1;
    else
        return 0;
}

bool LayerDetector::afbcBufferScaleCheck(int defreq, const ScreenTransform& transform,
                                         const hwc_rect_t& crop, const hwc_rect_t& frame)
{
    Rect sourceCrop(crop);
    Rect displayFrame(frame);
    const Rect& screenBounds = transform.getScreenSize();
    const Rect& framebufferBounds = transform.getFramebufferSize();
    float uiScaleX = ((float)screenBounds.width() ) / ((float)framebufferBounds.width() );
    float uiScaleY = ((float)screenBounds.height()) / ((float)framebufferBounds.height());
    float outputScaleX, outputScaleY;
    transform.getScale(&outputScaleX, &outputScaleY);

    int src_w = sourceCrop.width();
    int src_h = sourceCrop.height();
    int out_w = displayFrame.width();
    int out_h = displayFrame.height();

    // If the input size is the same as the output size, return directly.
    if (src_w == out_w && src_h == out_h)
        return true;

    out_w = out_w * uiScaleX * outputScaleX;
    out_h = out_h * uiScaleY * outputScaleY;

    out_w = out_w == 0 ? 1 : out_w;
    out_h = out_h == 0 ? 1 : out_h;

/* FIXME */
#if defined(_board_saturn_)
    const int kLinebufferLimit = 2048;
    if (src_w > kLinebufferLimit)
        return false;
#endif

    DLOGI_IF(kTagScaler, "src %d %d out %d %d lcd %d %d defreq %d uiScale %f %f outputScale %f %f",
             src_w, src_h, out_w, out_h, screenBounds.width(), screenBounds.height(), defreq, uiScaleX, uiScaleY, outputScaleX, outputScaleY);
    return de_scale_capability_detect(src_w, src_h, out_w, out_h,
            screenBounds.width(), screenBounds.height(), mMaxfps, defreq);
}


int LayerDetector::capable(const std::shared_ptr<Layer>& layer)
{
    if (!layer) {
        DLOGW("nullptr layer");
        return eNullBufferHandle;
    }

    hwc_rect_t dispFrame = layer->displayFrame();
    ::Rect Frame{dispFrame};
    if (Frame.width() < 8 || Frame.height() < 8) {
        return eScaleError;
    }

    // SoildLayer corp is 0, return
    if (isSoildLayer(layer))
        return 0;

    hwc_rect_t sourceCrop = layer->sourceCrop();
    ::Rect crop{sourceCrop};
    if (crop.width() < 16 || crop.height() < 16) {
        return eScaleError;
    }

    if (!layer->bufferHandle()) {
        DLOGW("nullptr buffer");
        return eNullBufferHandle;
    }

    // buffer fromat filter
    if (!drmFormatFilter(getLayerPixelFormat(layer)))
        return eNotSupportFormat;

    if (isCompressedFeatures(layer->featureMask().mask)) {
        // TODO: support acquisition DE frequency.
        bool supported = afbcBufferScaleCheck(450000000,
                mTransform, layer->sourceCrop(), layer->displayFrame());
        if (!supported) {
            return eScaleError;
        }

        if (isPremultLayer(layer) && layer->alpha() < 1.0f) {
            /*
             * DE blender supported 2 modes: premult alpha mode(1) and non premult alpha mode(0)
             *   Source RGBA = (rgb, PixelAlpha), global alpha = g
             *
             *   0 - non premult:  out color = (1 - g * PixelAlpha) * dst + rgb * g * PixelAlpha
             *   1 -     premult:  out color = (1 - g * PixelAlpha) * dst + rgb
             *
             *   When Source RGBA is premult, and the global alpha < 1.0f,
             *   Then the blender can't not work correctly!!!
             *
             *   the correctly formula should be: out color = (1 - g * PixelAlpha) * dst + rgb * g
             *
             *   To make this work correctly, DE overlay use 'LAY_PREMUL_CTL' to unify pre-multiply
             *   data to blender, BUT, the AFBD path DO NOT support 'LAY_PREMUL_CTL' yet!
             *
             *   so, mark this case as GPU composition now !
             */
            DLOGW_IF(kTagStrategy, "Premult AFBC/TFBC layer can't has global alpha value !!!");
            return ePremultAlpha;
        }
    }

    if (layer->transform() != HWC2::Transform::None) {
        if (mRotator == nullptr || (mRotator->tryUsingHardwareRotator(layer) != 0))
            return eTransformError;
    }

    return 0;
}

Compositor::Compositor(DrmPipeline& pipeline)
    : mPipeline(pipeline),
      mLayerDetector(nullptr),
      mFreezeContent(false),
      mFreezeCount(0),
      mForceClientCompositionOnOutputFreezed(false),
      mCommitIdle(false),
      mRefreshCallback(nullptr)
{
    mLayerPlanner.setStrategy(eHardwareFirst);
    mFrameRateAuditor.setOutputFreezedHandler(this);
    mMaxDevicefps = getConnectorModeMaxfps(pipeline);

    mRotator = std::make_unique<RotatorManager>();
    mLayerDetector = std::make_unique<LayerDetector>(mTransform, mRotator.get(), mMaxDevicefps);
    mDePerf = std::make_unique<DePerf>();

    mCompressType = property_get_int32("persist.vendor.ui_compress", 0);
}

Compositor::~Compositor() {
    mFrameRateAuditor.stopMonitorThread();
}

void Compositor::setScreenSize(int width, int height)
{
    mTransform.setScreenSize(width, height);
}

void Compositor::setFramebufferSize(int width, int height)
{
    mTransform.setFramebufferSize(width, height);
}

void Compositor::setContentMargin(int l, int r, int t, int b)
{
    // We only support margin-left and margin-right has the same percentage,
    // also the margin-top and margin-bottom.
    float x = (float)l / 100.f;
    float y = (float)t / 100.f;
    mTransform.setContentScale(x, y);
}

int Compositor::getConnectorModeMaxfps(DrmPipeline& pipeline)
{
    const DrmConnector* connector = pipeline.connector();
    std::vector<DrmMode> modes = connector->getSupportedModes();
    int maxfps = 0;

    std::for_each(modes.begin(), modes.end(), [&](const DrmMode& m) {
        maxfps = maxfps > m.getModeInfo().vrefresh ? maxfps : m.getModeInfo().vrefresh;
    });

    return maxfps <= 0 ? 60 : maxfps;
}

std::shared_ptr<DisplayConstraint> Compositor::createPlanConstraint(const DrmPipeline::Info& info)
{
    DTRACE_FUNC();
    std::shared_ptr<DisplayConstraint> c(new DisplayConstraint);

    mTransform.update();
    c->ScreenTransformMatrix = &mTransform;
    c->Output3D              = false;
    c->Dataspace             = 0;
    c->Detector              = mLayerDetector;
    c->MaxBandwidth          = DramDfsService::getInstance().getDeAvailableBandwidth(true);
    c->MaxSlotPerChannel     = info.MaxSlotPerChannel;
    c->FramebufferCompress   = mCompressType ? (mCompressType == 1 ? ePlaneFeatureAFBD : ePlaneFeatureTFBD) : 0;
    c->SharedScaler          = info.shareScaler;

    // TODO: get hardware info from drm plane
    std::for_each(info.planeFeatures.cbegin(), info.planeFeatures.cend(),
            [&](const DrmPlane::FeatureInfo& feature) {
                c->HardwarePlanes.emplace_back(feature.planeId, feature.mask);
            });
    return c;
}

#ifdef LEGACY_STRATEGY
#define COMPATIBLE(a, b) ((a & b) == b)

bool Compositor::GaleShapleyMatching(const std::vector<std::shared_ptr<ChannelConfig>>& channels,
                                     DrmPipeline::Info& pipelineInfo,
                                     std::vector<LayerData>& composition)
{
    struct ChannelSnapshot {
        ChannelConfig* channel; // channel from std::vector<std::shared_ptr<ChannelConfig>>
        int score;              // channel score
        int matching;           // matching plane index of channelList
    };

    struct PlaneSnapshot {
        DrmPlane::FeatureInfo info;
        int prefer; // matching channel index of std::vector<ChannelSnapshot>
    };

    std::vector<ChannelSnapshot> channelList;
    // filter out the channels need to assign with a plane
    std::for_each(mAssignment->Configs.cbegin(), mAssignment->Configs.cend(),
                  [&](const std::shared_ptr<ChannelConfig>& ch) {
                      if (ch->Slots[0].Enable) {
                          struct ChannelSnapshot c { ch.get(), channelAttrToFeatureScore(ch), -1 };
                          channelList.push_back(c);
                      }
                  });

    // init planeList with planeFeatures
    std::vector<PlaneSnapshot> planeList;
    std::for_each(pipelineInfo.planeFeatures.cbegin(), pipelineInfo.planeFeatures.cend(),
                  [&](const DrmPlane::FeatureInfo& feature) {
                      struct PlaneSnapshot p { feature, -1 };
                      planeList.push_back(p);
                  });

    if (channelList.size() > planeList.size()) {
        DLOGE("too many channels to matching with plane: channel count %d plane count %d",
              channelList.size(), planeList.size());
        return false;
    }

    std::queue<int> unmatching;
    for (int i = 0; i < channelList.size(); i++) unmatching.push(i);
    std::vector<int> planePointer(channelList.size(), 0);

    while (!unmatching.empty()) {
        int ch = unmatching.front();
        int pt = planePointer[ch];

        if (pt >= planeList.size()) {
            DLOGE("can not find a matching for every channel, LayerPlanner error !?");
            return false;
        }

        // next planeIndex if we failed on this matching.
        planePointer[ch]++;

        ChannelSnapshot& channel = channelList[ch];
        PlaneSnapshot& plane = planeList[pt];

        if (COMPATIBLE(plane.info.mask, channel.score)) {
            if (plane.prefer == -1) {
                unmatching.pop();
                plane.prefer = ch;
                channel.matching = pt;
            } else {
                // if this plane prefers [channel] to her current matching channel (the oldman)
                ChannelSnapshot& oldman = channelList[plane.prefer];
                if ((plane.info.mask - channel.score) < (plane.info.mask - oldman.score)) {
                    unmatching.pop();
                    unmatching.push(plane.prefer);
                    plane.prefer = ch;
                    channel.matching = pt;
                }
            }
        }
    }

    if (DEBUG_ENABLE(kTagStrategy)) {
        for (int i = 0; i < channelList.size(); i++) {
            ChannelSnapshot& cs = channelList[i];
            DrmPlane::FeatureInfo info{0x0, 0xffffffff}; // invalid plane
            if (cs.matching >= 0 && cs.matching < planeList.size()) {
                info = planeList[cs.matching].info;
            }
            DLOGD("[%d] score: %08x --> planeFeature: %08x (plane: %4d)", i, cs.score, info.mask, info.planeId);
        }
    }

    for (int i = 0; i < channelList.size(); i++) {
        ChannelSnapshot& cs = channelList[i];
        if (cs.matching >= 0 && cs.matching < planeList.size()) {
            LayerData x;
            x.planeId = planeList[cs.matching].info.planeId;
            x.zorder = cs.channel->Slots[0].Z;
            x.layer = cs.channel->Slots[0].InputLayer;
            composition.push_back(std::move(x));
        } else {
            DLOGE("can not find match plane, feature score: 0x%08x!", cs.score);
        }
    }

    return true;
}
#endif

void Compositor::planning(CompositionContext* ctx, std::vector<LayerData>& composition)
{
    DTRACE_FUNC();
    std::lock_guard<std::mutex> lock(mLock);

    if (mAssignment != nullptr) {
        DLOGW("validate but not present, just drop last frame");
        mAssignment = nullptr;
    }

    DrmPipeline::Info pipelineInfo = mPipeline.getPipelineInfo();
    if (DEBUG_ENABLE(kTagStrategy)) {
        DLOGD("available drm planes(%z):", pipelineInfo.planeFeatures.size());
        std::for_each(pipelineInfo.planeFeatures.cbegin(), pipelineInfo.planeFeatures.cend(),
                [&](const DrmPlane::FeatureInfo& info) {
                    DLOGD(" - ID: %3d Feature Mask: 0x%08x", info.planeId, info.mask.mask);
                });
    }

    DLOGD_IF(kTagDRMKMS, "createPlanConstraint");
    auto constraint = createPlanConstraint(pipelineInfo);
    mAssignment = std::make_unique<PlanningResult>();
    mLayerPlanner.setStrategy(pickCompositionStrategy(mPresentVideo));
    mLayerPlanner.advanceFrame(*constraint, ctx, mAssignment.get());
    mPresentVideo = mAssignment->PresentVideo;

    DLOGD_IF(kTagDRMKMS, "mapping....");

#ifdef LEGACY_STRATEGY
    // mapping devcie composition layer to drm plane with [Gale-Shapley Algorithm]
    GaleShapleyMatching(mAssignment->Configs, pipelineInfo, composition);
#else
    int zpos = 0;
    std::for_each(mAssignment->PlaneDatas.cbegin(), mAssignment->PlaneDatas.cend(),
            [&](const std::shared_ptr<PlaneData>& data) {
                LayerData x;
                x.planeId = data->Id;
                x.zorder = zpos++;
                x.split = data->SplitMode;
                for (auto& in : data->InputLayers) {
                    std::unique_ptr<OutputImage> image = std::make_unique<OutputImage>(in);
                    x.images.push_back(std::move(image));
                }
                composition.push_back(std::move(x));
            });
#endif

    // do video PostProcess before post rotate task,
    // we will handle buffer transform with ppBuffer but not the raw buffer.
    const Layer* pplayer = postprocess(ctx, composition);

    // post rotate task after validate finished
    if (mRotator != nullptr) {
        for (const std::shared_ptr<Layer>& layer : ctx->InputLayers) {
            if (layer->transform() != HWC2::Transform::None &&
                    layer->compositionFromValidated() == HWC2::Composition::Device &&
                    layer.get() != pplayer)
                mRotator->postRotateTask(layer->id());
        }
    }

    // prepare rotated buffer
    for (auto& layerData : composition) {
        for (const auto& image : layerData.images) {
            if (image->layer.get() != pplayer &&
                    image->layer->transform() != HWC2::Transform::None &&
                    !(image->layer->featureMask().mask & ePlaneFeatureAFBD_ROT)) {
                RotatedBuffer buf;
                int fence = -1;
                if (mRotator->getRotatedBuffer(image->layer, &buf.buffer, &fence) == 0) {
                    buf.fence = android::base::unique_fd(fence);
                    computeRotatedBufferCrop(image->layer.get(), buf.buffer, buf.crop);
                    image->rotBuffer = std::move(buf);
                }
            }
        }
    }

    // record the display engine perf data
    mDePerf->addSample(mAssignment.get());
}

static void initShadowLayerFromPostprocessBuffer(const std::shared_ptr<Layer>& shadow,
        const std::shared_ptr<Layer>& src, PostProcess::Output& ppbuf)
{
    shadow->setLayerBuffer(ppbuf.outbuf, dup(ppbuf.fence));
    shadow->setLayerSourceCrop(hwc_frect_t{0.0, 0.0, static_cast<float>(ppbuf.width), static_cast<float>(ppbuf.height)});
    shadow->setLayerTransform(static_cast<int>(src->transform()));

    hwc_rect_t r = {0, 0, ppbuf.width, ppbuf.height};
    hwc_region_t damage = {1, &r};
    shadow->setLayerSurfaceDamage(damage);
}

const Layer* Compositor::postprocess(CompositionContext* ctx, std::vector<LayerData>& composition)
{
    static bool sPostprocessState = false;

    if (!mPostProcess)
        return nullptr;

    // prepare rotated buffer
    for (auto& layerData : composition) {
        if (layerData.images.size() == 1 && isYuvFormat(layerData.images[0]->layer) &&
                !isCompressedLayer(layerData.images[0]->layer) && layerData.split == SPLIT_NONE) {
            const std::shared_ptr<Layer>& pplayer = layerData.images[0]->layer;
            if (mPostProcess->tryPostProcess(pplayer, ctx->Viewport) != 0)
                continue;

            PostProcess::Output output;
            if (mPostProcess->getPostProcessOutput(output) == 0) {
                if (pplayer->transform() != HWC2::Transform::None) {
                    initShadowLayerFromPostprocessBuffer(mShadowLayer, pplayer, output);
                    // the ppBuffer fence should close here, we will not use it any more!
                    close(output.fence);

                    if (mRotator->tryUsingHardwareRotator(mShadowLayer) != 0) {
                        DLOGW("can not transform the ppBuffer, just continue !");
                        continue;
                    }
                    mRotator->postRotateTask(mShadowLayer->id());

                    RotatedBuffer buf;
                    int fence = -1;
                    mRotator->getRotatedBuffer(mShadowLayer, &buf.buffer, &fence);
                    buf.fence = android::base::unique_fd(fence);
                    computeRotatedBufferCrop(mShadowLayer.get(), buf.buffer, buf.crop);
                    DLOGD_IF(kTagPostProcess, "pp buffer size: %dx%d rotated buffer size: %dx%d", output.width, output.height, buf.buffer->width, buf.buffer->height);
                    DLOGD_IF(kTagPostProcess, "buf crop(LTRB): [%d %d %d %d]", buf.crop.left, buf.crop.top, buf.crop.right, buf.crop.bottom);
                    layerData.images[0]->rotBuffer = std::move(buf);
                    sPostprocessState = true;
                    return pplayer.get();
                } else {
                    PostProcessBuffer buf;
                    buf.buffer = output.outbuf;
                    buf.width = output.width;
                    buf.height = output.height;
                    buf.fence = android::base::unique_fd(output.fence);
                    layerData.images[0]->ppBuffer = std::move(buf);
                    sPostprocessState = true;
                    return pplayer.get();
                }
            }
        }
    }

    if (sPostprocessState && mPostProcess) {
        mPostProcess->onDisable();
        sPostprocessState = false;
    }

    return nullptr;
}

void Compositor::computeRotatedBufferCrop(const Layer* layer, const OutputBuffer* rotatedBuf, hwc_rect_t& outcrop)
{
    private_handle_t* handle = (private_handle_t*)layer->bufferHandle();

    int32_t transform = static_cast<int32_t>(layer->transform());
    hwc_rect_t crop = layer->sourceCrop();
    hwc_rect_t tmp = crop;

    switch (transform) {
        case HAL_TRANSFORM_FLIP_V:
            crop.top = handle->height - tmp.bottom;
            crop.bottom = handle->height - tmp.top;
            break;
        case HAL_TRANSFORM_FLIP_H:
            crop.left = rotatedBuf->width - tmp.right;
            crop.right = rotatedBuf->width - tmp.left;
            break;
        case HAL_TRANSFORM_ROT_90:
            // After rotate 90 degree, the last line of source buffer has been place
            // at the first column of rotated buffer.
            // crop.left   = (rotatedBuf->width - tmp.bottom) - (rotatedBuf->width -
            // handle->height); crop.right  = (rotatedBuf->width - tmp.top)    - (rotatedBuf->width
            // - handle->height);
            crop.left = handle->height - tmp.bottom;
            crop.right = handle->height - tmp.top;
            crop.top = tmp.left;
            crop.bottom = tmp.right;
            break;
        case HAL_TRANSFORM_ROT_180:
            crop.left = rotatedBuf->width - tmp.right;
            crop.right = rotatedBuf->width - tmp.left;
            crop.top = handle->height - tmp.bottom;
            crop.bottom = handle->height - tmp.top;
            break;
        case HAL_TRANSFORM_ROT_270:
            crop.left = tmp.top;
            crop.right = tmp.bottom;
            crop.top = rotatedBuf->height - tmp.right;
            crop.bottom = rotatedBuf->height - tmp.left;
            break;
        case HWC_TRANSFORM_FLIP_H_ROT_90:
            crop.left = handle->height - tmp.bottom;
            crop.right = handle->height - tmp.top;
            crop.top = handle->width - tmp.right;
            crop.bottom = handle->width - tmp.left;
            break;
        case HWC_TRANSFORM_FLIP_V_ROT_90:
            crop.left = tmp.top;
            crop.right = tmp.bottom;
            crop.top = tmp.left;
            crop.bottom = tmp.right;
            break;
    }

    outcrop = crop;
}

#ifdef LEGACY_STRATEGY
int Compositor::channelAttrToFeatureScore(const std::shared_ptr<ChannelConfig>& ch)
{
    int score = ePlaneFeatureAlpha;
    if (ch->AFBDChannel)  score |= ePlaneFeatureAFBD;
    if (ch->VideoChannel) score |= ePlaneFeatureVideo;

    return score;
}

std::tuple<int, DrmPlane::FeatureInfo> Compositor::getDrmPlaneByFeatureScore(
        std::vector<DrmPlane::FeatureInfo>& features, int score)
{
    auto find = features.cend();
    for (auto iter = features.cbegin(); iter != features.cend(); ++iter) {
        if ((iter->mask & score) == score) {
            if (find == features.cend())
                find = iter;
            else if (find->mask > iter->mask)
                find = iter;
        }
    }

    if (find == features.cend())
        return std::make_tuple<int, DrmPlane::FeatureInfo>(-1, {});

    DrmPlane::FeatureInfo info = *find;
    features.erase(find);

    return std::make_tuple<int, DrmPlane::FeatureInfo>(0, std::move(info));
}
#endif

void Compositor::postCommit(CompositionContext* ctx)
{
    mFrameRateAuditor.onFramePresent();

    mAssignment = nullptr;
    mLayerPlanner.postCommit();

    // release hardware rotate task
    if (mRotator) {
        mRotator->postCommit(ctx->RetireFence.dup());
    }

    // release postprocess task
    if (mPostProcess) {
        mPostProcess->onDisplayed(ctx->RetireFence.dup());

        // destroy postprocess only after we had finish present this frame
        std::unique_lock<std::mutex> lock(mLock);
        if (mRequestDestroy) {
            mDestroyPostProcessTask();
            mRequestDestroy = false;
        }
    }

    debugFreezeCheck(ctx);
}

void Compositor::setTraceNameSuffix(const char* suffix)
{
    mTraceNameSuffix = std::string("queueFrame.");
    mTraceNameSuffix.append(suffix);
    mDebugName = std::string(suffix);
}

void Compositor::setRefreshCallback(RefreshCallback cb)
{
    mRefreshCallback = cb;
}

void Compositor::setForceClientCompositionOnFreezed(bool enable)
{
    mForceClientCompositionOnOutputFreezed = enable;

    if (enable) {
        mFrameRateAuditor.startMonitorThread();
    } else {
        mFrameRateAuditor.stopMonitorThread();
    }
}

void Compositor::setCompositionStrategy(int strategy)
{
    mUserSpecifiedStrategy = static_cast<StrategyType>(strategy);
}

int Compositor::setPostprocess(bool enabled)
{
    if (enabled) {
        std::unique_lock<std::mutex> lock(mLock);
        if (mPostProcess)
            return 0;

        mPostProcess = PostProcessManager::create(static_cast<PostProcess::PPType>(
                ConfigManager::getInstance().getPostProcessType()));
        // shadow layer to hosting the postprocess output and do buffer transform
        mShadowLayer = std::make_shared<Layer>();
    } else {
        { // auto lock_guard
            std::unique_lock<std::mutex> lock(mLock);
            if (!mPostProcess) {
                DLOGW("postprocess not enable yet!");
                return -EINVAL;
            }
            mDestroyPostProcessTask = std::packaged_task<void()>([&] {
                mPostProcess = nullptr;
                mShadowLayer = nullptr;
            });
            mRequestDestroy = true;
        }
        auto waitfuture = mDestroyPostProcessTask.get_future();
        waitfuture.get();
    }

    return 0;
}

void Compositor::onOutputFreezed(bool freezed)
{
    if (mForceClientCompositionOnOutputFreezed) {
        mCommitIdle = freezed;
        if (mCommitIdle && mRefreshCallback != nullptr) {
            // Request a whole screen refresh.
            mRefreshCallback();
        }
    } else {
        mCommitIdle = false;
    }
}

int Compositor::freeze(bool freeze)
{
    std::unique_lock<std::mutex> lock(mLock);

    mFreezeContent = freeze;
    mFreezeCount = mFreezeContent ? (mFreezeCount + 1) : 0;
    DLOGD("enable: %d count %d", mFreezeContent, mFreezeCount);
    return 0;
}

void Compositor::debugFreezeCheck(CompositionContext* ctx)
{
    unsigned int freezeCount = 0;
    bool dump = false;

    { // scope of mLock
        std::scoped_lock<std::mutex> lock(mLock);
        freezeCount = mFreezeCount;
        if (!mFreezeContent)
            return;
    }

    while (true) {
        { // scope of mLock
            std::scoped_lock<std::mutex> lock(mLock);
            dump = !mFreezeCount;
            if (freezeCount != mFreezeCount || !mFreezeContent) {
                break;
            }
        }
        usleep(10 * 1000);
    }

    if (dump)
        dumpInputBuffer(ctx);
}

void Compositor::dumpInputBuffer(CompositionContext* ctx)
{
    private_handle_t* handle = nullptr;
    int zorder = 0;
    char path[128] = {0};
    auto dumpLayer = [](char* path, private_handle_t* handle, int acquireFence) {
        if (handle == nullptr) {
            return;
        }
        sync_wait(acquireFence, 1000);
        dumpBuffer((buffer_handle_t)handle, path);
        DLOGD("dump input buffer: %s", path);
    };

    for (auto& layer : ctx->InputLayers) {
        handle = (private_handle_t*)layer->bufferHandle();
        if (handle != nullptr) {
            sprintf(path, "/data/dump_%s_%dx%d_z%d.dat", getHalPixelFormatString(handle->format),
                    sunxi::getAllocWidth(handle), sunxi::getAllocHeight(handle), zorder);
            dumpLayer(path, handle, layer->acquireFence());
        }
        zorder++;
    }

    handle = (private_handle_t*)ctx->FramebufferTarget->bufferHandle();
    if (handle == nullptr)
        return;

    sprintf(path, "/data/dump_%s_%dx%d_client_target.dat", getHalPixelFormatString(handle->format),
            sunxi::getAllocWidth(handle), sunxi::getAllocHeight(handle));
    dumpLayer(path, handle, ctx->FramebufferTarget->acquireFence());
}

StrategyType Compositor::pickCompositionStrategy(bool videopresent) const
{
    if (mUserSpecifiedStrategy)
        return mUserSpecifiedStrategy.value();

    if (mCommitIdle && !videopresent
        && mFrameRateAuditor.isNeedGPUComposiLastFrame()) {
        return eGPUOnly;
    }
    return eHardwareFirst;
}

std::string& Compositor::dumpLayerPlannerResult()
{
    mDebugInfo.clear();
    mLayerPlanner.dump(mDebugInfo);

    // plane info header
    mDebugInfo += StringPrintf("\nDRM Planes:\n");
    mDebugInfo += StringPrintf("  Zpos|   buffer_handle_t  |Plane ID| Feature Masks\n");
    mDebugInfo += StringPrintf("  ----+--------------------+--------+--------------\n");

    return mDebugInfo;
}

void Compositor::dump(std::string& out)
{
    std::lock_guard<std::mutex> lock(mLock);

    out += std::string("\tScreen Transform: ") + mTransform.toString();
    out += std::string("\nLayer:\n");
    out += dumpLayerPlannerResult();

    if (mRotator) {
        out += std::string("\nG2D:\n");
        mRotator->dump(out);
    }

    if (mPostProcess)
        mPostProcess->dump(out);

    mDePerf->dump(out);
}

} // namespace sunxi

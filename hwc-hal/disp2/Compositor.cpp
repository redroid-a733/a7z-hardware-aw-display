
#include <queue>
#include <thread>

#include <android-base/stringprintf.h>
#include <cutils/properties.h>
#include <processgroup/sched_policy.h>
#include <sync/sync.h>
#include <sys/resource.h>

#include "Debug.h"
#include "Compositor.h"
#include "CompositionEngine.h"
#include "errorcode.h"
#include "disputils.h"
#include "helper.h"
#include "private_handle.h"
#include "RotatorManager.h"
#include "HardwareRotator.h"
#include "syncfence.h"
#include "IHWCPrivateService.h"
#include "hdr10pInterface.h"
#include "PerformanceBoostControler.h"
#include "DramDfsService.h"
#include "helper.h"
#include "hdrvividInterface.h"
#include "utils.h"
#include "PostProcessManager.h"
#include "ConfigManager.h"
#include "ChannelConfig.h"
#include "Display.h"

using android::base::StringPrintf;

namespace sunxi {

#define MAX_LAYER_COUNT 24
// default fence timeout in ms
#define DEFAULT_FENCE_TIMEOUT 3000

struct CommitThread::Frame {
    const int layerCount;
    disp_layer_config2 layerConfigs[MAX_LAYER_COUNT];
    // deferBufferFds refer to the graphic buffers pending to display,
    // We should close those buffer fds only after we had finish reading from it.
    std::vector<uniquefd> deferBufferFds;

    // deferMetadataFds refer to the sunxi metadata dma-buf pending to display,
    // We should close those dma-buf fds only after we had finish reading from it.
    std::vector<uniquefd> deferMetadataFds;

    // all layers's acquire fence will merge into this acquireFence,
    // wait it to be signal before committing to driver.
    uniquefd acquireFence;
    // fence will signal when this frame had finish present to display
    uniquefd releaseFence;

    // sync frame number for dev_composer
    unsigned int frameNumber;

    std::size_t totalHWLayerBandwidth;
    std::string debugTag;

    explicit Frame(int count)
        : layerCount(count), deferBufferFds(), deferMetadataFds(),
        acquireFence(-1), releaseFence(-1),
        frameNumber(0), totalHWLayerBandwidth(0) {
            memset(layerConfigs, 0, sizeof(disp_layer_config2) * MAX_LAYER_COUNT);
    }
};

using Frame = CommitThread::Frame;

#ifdef HWC_USE_STRATEGY_NEXT
class LayerDetector : public DisplayConstraint::IHWLayerDetector {
#else
class LayerDetector : public PlanConstraint::IHWLayerDetector {
#endif
public:
    LayerDetector(const ScreenTransform& transform,
            CompositionEngine* engine, RotatorManager* rotator)
        : mTransform(transform),
          mEngine(engine),
          mRotator(rotator) { }

    int capable(const std::shared_ptr<Layer>& layer) override {
        int error = mEngine->capable(mTransform, layer);
        if (!error && layer->transform() != HWC2::Transform::None) {
            if (mRotator == nullptr
                    || (mRotator->tryUsingHardwareRotator(layer) != 0))
                return eTransformError;
        }
        return error;
    }

private:
    const ScreenTransform& mTransform;
    CompositionEngine* mEngine;
    RotatorManager* mRotator;
};

CommitThread::CommitThread(Compositor& c)
  : mCompositor(c),
    mThread(),
    mRunning(false),
    mPendingFrames()
{

    DLOGW(" ---> %s", __FUNCTION__);
    if (!mCompositor.mDramServiceAvailable)
        PerformanceBoostControler::getInstance().loadBandwidthConfig();
    DLOGW(" ---> %s", __FUNCTION__);
}

CommitThread::~CommitThread() = default;

void CommitThread::start(const char * name)
{
    mRunning.store(true);
    mThread = std::thread(&CommitThread::threadLoop, this);
    pthread_setname_np(mThread.native_handle(), name);
    mName = std::string(name);
}

void CommitThread::stop()
{
    mRunning.store(false);
    mCondition.notify_all();
    mThread.join();
    DLOGI("thread: %s terminating", mName.c_str());
}

std::unique_ptr<Frame> CommitThread::createFrame(int layerCount)
{
    std::unique_ptr<Frame> frame = std::make_unique<Frame>(layerCount);
    return frame;
}

void CommitThread::queueFrame(std::unique_ptr<Frame> newframe)
{
    DTRACE_FUNC();
    std::lock_guard<std::mutex> l(mLock);
    if (mCompositor.mSkipFrameEnabled) {
        int pendingFrameCount = mPendingFrames.size();
        if (pendingFrameCount > 0) {
            char tag[32] = {0};
            sprintf(tag, "skipFrame.%d", pendingFrameCount);
            DTRACE_SCOPED(tag);
#ifdef DROP_ALL_LEGACY_FRAMES
            std::queue<std::unique_ptr<Frame>> empty;
            std::swap(mPendingFrames, empty);
#else

            /*
             * For the second display device, avoid performing consecutive frame drops.
             * Otherwise, the following situations may occur.
             *
             * Assuming we have the following frame delivery sequence:
             *
             * N   (FramebufferSurface#0)
             * N+1 (FramebufferSurface#1)  *drop*
             * N+2 (FramebufferSurface#2)  *drop*
             * N+3 (FramebufferSurface#0)
             *
             * If frame drops occur for both N+1 and N+2,
             * Then N+3 needs to wait for the previous frame (i.e., the Nth frame)
             * to be presented before being composited by SurfaceFlinger.
             *
             * However, the present fence for the Nth frame needs to wait for the N+3 frame
             * to be delivered to the driver before signaling.
             * This would indeed lead to a deadlock situation or an infinite loop.
             */
            if ((mCompositor.mLastDropFrameNumber+1) != mPendingFrames.front()->frameNumber) {
                std::unique_ptr<Frame> frame = std::move(mPendingFrames.front());
                mPendingFrames.pop();
                mCompositor.mLastDropFrameNumber = frame->frameNumber;
            }
#endif
        }
    }

    if (mPendingFrames.size() >= mMaxQueuedFrame) {
        DLOGE("too many queued frames, skip to the newest frame!");
        std::queue<std::unique_ptr<Frame>> empty;
        std::swap(mPendingFrames, empty);
    }

    mPendingFrames.push(std::move(newframe));
    mCondition.notify_all();
    DTRACE_INT(mCompositor.mTraceNameSuffix.c_str(), mPendingFrames.size());
}

void CommitThread::commitFrame(Frame* frame)
{

    DTRACE_SCOPED(frame->debugTag.c_str());
    DTRACE_FUNC();
    {
        DTRACE_SCOPED("wait-acquire-fence");
        mPerf.addSample(kSampleTagWaitAcquireFence);
        sync_wait(frame->acquireFence, DEFAULT_FENCE_TIMEOUT);
    }
    mPerf.addSample(kSampleTagHardwareSubmit);

    { // scope of mLock
        std::scoped_lock<std::mutex> lock(mLock);
        // notify boost controller to adjust dram freq according DE bandwidth usage.
        if (mCompositor.mDramServiceAvailable)
            DramDfsService::getInstance().updateRequirement(frame->totalHWLayerBandwidth, mCompositor.mPrimary);
        else
            PerformanceBoostControler::getInstance().update(frame->totalHWLayerBandwidth);
    }

    mCompositor.mDisplayEngine->submitLayer(
            frame->frameNumber, frame->layerConfigs, frame->layerCount);

    mCompositor.mFrameRateAuditor.onFramePresent();
}

void CommitThread::threadLoop()
{
    DLOGI("set CommitThread priority as HAL_PRIORITY_URGENT_DISPLAY");
    setpriority(PRIO_PROCESS, 0, HAL_PRIORITY_URGENT_DISPLAY);
    set_sched_policy(0, SP_FOREGROUND);
    struct sched_param param = {0};
    param.sched_priority = 3;
    if (sched_setscheduler(0, SCHED_FIFO, &param) != 0) {
        DLOGE("Couldn't set SCHED_FIFO");
    }

    while (true) {
        std::unique_ptr<Frame> frame;
        { // scope of mLock
            std::unique_lock<std::mutex> lock(mLock);
            if (mPendingFrames.empty()) {
                DTRACE_SCOPED("wait-frame");
                // CommitThread will not exit until we have finished commit all pending frame
                if (mRunning.load() == false)
                    break;

                FramerateAuditor& auditor = mCompositor.mFrameRateAuditor;
                std::chrono::milliseconds timeout(auditor.getFrameTimeoutDuration());
                if (mCondition.wait_for(lock, timeout) == std::cv_status::timeout) {
                    auditor.onFrameTimeout();
                    if (!mCompositor.mDramServiceAvailable)
                        PerformanceBoostControler::getInstance().onFrameTimeout(auditor.isOutputFreezed());
                }
            }

            if (mPendingFrames.empty())
                continue;

            frame = std::move(mPendingFrames.front());
            mPendingFrames.pop();
            DTRACE_INT(mCompositor.mTraceNameSuffix.c_str(), mPendingFrames.size());

            if (frame.get() == nullptr)
                continue;
        }

        mPerf.addSample(kSampleTagCommitBegin);
        commitFrame(frame.get());
        commitFinish();

        mPerf.addSample(kSampleTagWaitReleaseFence);
#ifndef HWC_USE_STRATEGY_NEXT
        if (mPrevFrame != nullptr) {
            if (mPrevFrame->releaseFence.get() >= 0) {
                DTRACE_SCOPED("wait-prev-fence");
                sync_wait(mPrevFrame->releaseFence.get(), DEFAULT_FENCE_TIMEOUT);
            }
        }
#endif
        mPrevFrame = std::move(frame);

        mPerf.addSample(kSampleTagCommitEnd);
        mPerf.checkPerformance();
    }
}

void CommitThread::dump(std::string& out) const
{
    std::unique_lock<std::mutex> lock(mLock);
    out += StringPrintf("pending frame: %zd\n", mPendingFrames.size());
    mPerf.dump(out);
}

#ifdef HWC_USE_STRATEGY_NEXT
void CommitThread::waitForCommitFinish() {
    std::unique_lock<std::mutex> lock(mSyncCommitLock);

    std::chrono::milliseconds timeout(3000);
    if (mSyncCommitCondition.wait_for(lock, timeout) ==
        std::cv_status::timeout) {
        DLOGE("Couldn't set waitForCommitFinish");
    }
}

void CommitThread::commitFinish() {
    std::lock_guard<std::mutex> l(mSyncCommitLock);
    mSyncCommitCondition.notify_all();
}
#else
void CommitThread::waitForCommitFinish() {}
void CommitThread::commitFinish() {}
#endif

Compositor::Compositor()
  : mDisplayEngine(),
    mOutput3D(false),
    mBlankOutput(true),
    mFreezeContent(false),
    mLayerDetector(nullptr),
    mSkipFrameEnabled(false),
    mColorTransform(HAL_COLOR_TRANSFORM_IDENTITY),
    mCommitIdle(false),
    mCommitVideo(false),
    mForceClientCompositionOnOutputFreezed(false),
    mPrimary(false),
    mRefreshCallback(nullptr)
{
    mLayerPlanner.setStrategy(eHardwareFirst);
    mFrameRateAuditor.setOutputFreezedHandler(this);
    mDramServiceAvailable = DramDfsService::getInstance().isAvailable();
    mCommitThread = std::make_unique<CommitThread>(*this);
    mCommitThread->start("CommitThread");
    m3Dmode = DISPLAY_2D_ORIGINAL;
    mDataspace = IHWCPrivateService::eDataspaceSdr;

#ifdef HWC_DE_PERF_ENABLED
    mDePerf = std::make_unique<DePerf>();
#endif
    mCompressType = property_get_int32("persist.vendor.ui_compress", 0);
}

Compositor::~Compositor() {
    if (mCommitThread)
        mCommitThread->stop();
}

void Compositor::setCompositionEngine(const std::shared_ptr<CompositionEngine>& engine)
{
    if (engine.get() == nullptr) {
        DLOGE("CompositionEngine is null");
        return;
    }
    mDisplayEngine = engine;
}

void Compositor::setRotatorManager(const std::shared_ptr<RotatorManager>& rotator)
{
    mRotator = rotator;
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

void Compositor::setDataSpace(int dataspace)
{
    //DLOGI("get mDataspace =%d", dataspace);
    mDataspace = dataspace;
}

void Compositor::setMaxLuminance(int maxLuminance)
{
    mMaxLuminance = maxLuminance;
}

void Compositor::setDisplaydCb(void* cb)
{
    //DLOGI("get mDisplaydCb =0x%p", cb);
    mDisplaydCb = cb;
}

void Compositor::set3DMode(int mode)
{
    //DLOGI("get m3Dmode =%d", mode);
    m3Dmode = (enum display_3d_mode)mode;
    if (m3Dmode == DISPLAY_3D_LEFT_RIGHT_HDMI
        || m3Dmode == DISPLAY_3D_TOP_BOTTOM_HDMI
        || m3Dmode == DISPLAY_3D_DUAL_STREAM)
        mOutput3D = true;
    else
        mOutput3D = false;
}

#ifdef HWC_USE_STRATEGY_NEXT
std::unique_ptr<DisplayConstraint> Compositor::createPlanConstraint()
{
    if (!mLayerDetector) {
        mLayerDetector =
                std::make_shared<LayerDetector>(mTransform, mDisplayEngine.get(), mRotator.get());
    }

    std::unique_ptr<DisplayConstraint> c(new DisplayConstraint);
    const CompositionEngine::Attribute& attr = mDisplayEngine->getAttribute();
    std::vector<PlaneInfo>& planeInfos = mDisplayEngine->getHardwarePlaneInfos();

    mTransform.update();
    c->ScreenTransformMatrix = &mTransform;
    c->Output3D              = false;
    c->Dataspace             = 0;
    c->Detector              = mLayerDetector;
    c->MaxBandwidth          = attr.maxBandwidth;
    c->MaxSlotPerChannel     = 4;
    c->FramebufferCompress   = mCompressType ? (mCompressType == 1 ? ePlaneFeatureAFBD : ePlaneFeatureTFBD) : 0;
    c->SharedScaler          = 0;

    std::for_each(planeInfos.cbegin(), planeInfos.cend(),
            [&](const PlaneInfo& info) { c->HardwarePlanes.emplace_back(info.id, info.features); });
    return c;
}
#else
std::unique_ptr<PlanConstraint> Compositor::createPlanConstraint()
{
    DTRACE_FUNC();
    std::unique_ptr<PlanConstraint> c(new PlanConstraint);
    const CompositionEngine::Attribute& attr = mDisplayEngine->getAttribute();

    if (!mLayerDetector) {
        mLayerDetector = std::make_shared<LayerDetector>(mTransform,
                mDisplayEngine.get(), mRotator.get());
    }

    c->MaxBandwidth = attr.maxBandwidth;
    c->MaxHybridChannel = attr.maxHybridChannelCount;
    c->MaxRGBChannel = attr.maxRGBChannelCount;
    c->MaxHdrHybridChannel = attr.maxHdrHybridCount;
    c->MaxHdrRGBChannel = attr.maxHdrRGBCount;
    c->usingHdr = false;
    c->MaxAFBDHybridChannel = attr.maxAFBDHybridCount;
    c->MaxAFBDRGBChannel = attr.maxAFBDRGBCount;
    c->totalChannelCount = c->MaxHybridChannel + c->MaxRGBChannel;
    c->HybridChannelWithAlpha =
        (attr.featureMask & CompositionEngine::eHybridChannelWithAlpha) != 0;
    c->Output3D = mOutput3D;
    c->Detector = mLayerDetector;
    c->SlotPerChannel = SLOT_PER_CHANNEL;

    mTransform.update();
    c->ScreenTransform = &mTransform;

    assert(MAX_LAYER_COUNT >=
            (c->MaxHybridChannel + c->MaxRGBChannel) * SLOT_PER_CHANNEL);

    return c;
}
#endif

void Compositor::tryChangeDataSpace(CompositionContext *ctx, std::unique_ptr<PlanConstraint>& constraint)
{
    static int lastOutputDataspaceFromLayerList = IHWCPrivateService::eDataspaceSdr;
    int dataspace = IHWCPrivateService::eDataspaceSdr;

    for (const std::shared_ptr<Layer>& layer : ctx->InputLayers) {
        if (layer->dataspace() == HAL_DATASPACE_UNKNOWN) {
            break;
        } else {
            int transfer = layer->dataspace() & HAL_DATASPACE_TRANSFER_MASK;
            int standard = layer->dataspace() & HAL_DATASPACE_STANDARD_MASK;

            if (isYuvFormat(layer) && !constraint->Detector->capable(layer)) {
                /* YUV hdr */
                dataspace = getHdrType(layer->bufferHandle());

                /* when hlg, force to process it using hdrvivid methods
                 * whether if it has sunxi_metadata or not
                 */
                if (dataspace == IHWCPrivateService::eDataspaceSdr
                      && transfer == HAL_DATASPACE_TRANSFER_HLG) {
#ifdef HDR_SUPPORTED
                    setMetaDataFlag(layer->bufferHandle(), SUNXI_METADATA_FLAG_HDRVIVID_HEADER);
                    dataspace = IHWCPrivateService::eDataspaceHdrvivid;
#endif
                    break;
                } else if(dataspace != IHWCPrivateService::eDataspaceSdr) {
                    break;
                } else {
                    continue;
                }

            } else if (transfer == HAL_DATASPACE_TRANSFER_ST2084
                       || transfer == HAL_DATASPACE_TRANSFER_HLG) {
                /* RGB hdr */
                dataspace = IHWCPrivateService::eDataspaceHdr;
                break;
            } else if (standard == HAL_DATASPACE_STANDARD_BT2020) {
                /* RGB hdr */
                dataspace = IHWCPrivateService::eDataspaceWcg;
                break;
            } else
                continue;

        }
    }

    // only notify displayd when dataspace changed!
    if (dataspace != lastOutputDataspaceFromLayerList) {
        lastOutputDataspaceFromLayerList = dataspace;
        if (mDisplaydCb != nullptr)
            ((IHWCPrivateService::EventCallback*)mDisplaydCb)->onDataspaceChanged(dataspace);
    }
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

const Layer* Compositor::postprocess(CompositionContext* ctx, std::vector<std::shared_ptr<ChannelConfig>>& configs)
{
    static bool sPostprocessState = false;

    if (!mPostProcess)
        return nullptr;

    // prepare rotated buffer
    for (auto iter = configs.begin(); iter != configs.end(); ++iter) {

        int slotSize = 0;
        std::shared_ptr<Layer> pplayer;

        for (int i = 0; i < SLOT_PER_CHANNEL; ++i) {
            if ((*iter)->Slots[i].Enable) {
                slotSize++;
                pplayer = (*iter)->Slots[i].InputLayer;
            }
        }
        if (slotSize != 1)
            continue;

        if (isYuvFormat(pplayer) && !isAfbcBuffer(pplayer)) {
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
                    (*iter)->Slots[0].rotBuffer = std::move(buf);
                    sPostprocessState = true;
                    return pplayer.get();
                } else {
                    PostProcessBuffer buf;
                    buf.buffer = output.outbuf;
                    buf.width = output.width;
                    buf.height = output.height;
                    buf.fence = android::base::unique_fd(output.fence);
                    DLOGD_IF(kTagPostProcess, "pp buffer size: %dx%d", output.width, output.height);
                    (*iter)->Slots[0].ppBuffer = std::move(buf);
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

void Compositor::computeRotatedBufferCrop(const Layer* layer, const OutputBuffer_t* rotatedBuf, hwc_rect_t& outcrop)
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

void Compositor::prepare(CompositionContext *ctx)
{
    DTRACE_FUNC();
    std::scoped_lock<std::mutex> lock(mLock);
    mCompositionLock.acquire();

    if (mAssignment != nullptr) {
        DLOGW("validate but not present, just drop last frame");
        mAssignment = nullptr;
    }

    if (mBlankOutput) {
        DLOGW("refresh after blank!");
        return;
    }

#ifdef HWC_USE_STRATEGY_NEXT
    auto constraint = createPlanConstraint();
    mAssignment = std::make_unique<PlanningResult>();
    mLayerPlanner.setStrategy(pickCompositionStrategy());
    mLayerPlanner.advanceFrame(*constraint, ctx, mAssignment.get());
#else
    std::unique_ptr<PlanConstraint> constraint = createPlanConstraint();
    if (constraint->MaxHdrHybridChannel || constraint->MaxHdrRGBChannel) {
        tryChangeDataSpace(ctx, constraint);
        if (mDataspace != IHWCPrivateService::eDataspaceSdr) {
            constraint->MaxHybridChannel = constraint->MaxHdrHybridChannel;
            constraint->MaxRGBChannel = constraint->MaxHdrRGBChannel;
            if (constraint->MaxAFBDHybridChannel > constraint->MaxHybridChannel)
                constraint->MaxAFBDHybridChannel = constraint->MaxHybridChannel;
            if (constraint->MaxAFBDRGBChannel > constraint->MaxRGBChannel)
                constraint->MaxAFBDRGBChannel = constraint->MaxRGBChannel;
            constraint->usingHdr = true;
        }
    }

    mAssignment = std::make_unique<PlanningOutput>();
    mLayerPlanner.setStrategy(pickCompositionStrategy());
    mLayerPlanner.advanceFrame(*constraint, ctx, mAssignment.get());

    // The PlanningOutput::Configs is sort by zorder,
    // We need to rearrange to match the hardware order.
    mDisplayEngine->rearrangeChannel(mAssignment->Configs);
#endif

    const Layer* pplayer = postprocess(ctx, mAssignment->Configs);

    // post rotate task after validate finished
    if(mRotator != nullptr) {
        for (const std::shared_ptr<Layer>& layer : ctx->InputLayers) {
            if (layer->transform() != HWC2::Transform::None
                    && layer->compositionFromValidated() == HWC2::Composition::Device
                    && layer.get() != pplayer)
                mRotator->postRotateTask(layer->id());
        }
    }
}

void Compositor::dumpInputBuffer(CompositionContext* ctx)
{
    private_handle_t* handle = nullptr;
    int zorder = 0;
    char path[128] = {0};
    auto dumpLayer = [](char *path, private_handle_t* handle, int acquireFence) {
            if (handle == nullptr) {
                return;
            }
            sync_wait(acquireFence, 1000);
            dumpBuffer((buffer_handle_t)handle, path);
            DLOGD("dump input buffer: %s", path);
    };

    for (auto& layer : ctx->InputLayers) {
        handle = (private_handle_t *)layer->bufferHandle();
        if (handle != nullptr) {
            sprintf(path, "/data/dump_%s_%dx%d_z%d.dat",
                    getHalPixelFormatString(handle->format),
                    sunxi::getAllocWidth(handle),
                    sunxi::getAllocHeight(handle),
                    zorder);
            dumpLayer(path, handle, layer->acquireFence());
        }
        zorder++;
    }

    handle = (private_handle_t *)ctx->FramebufferTarget->bufferHandle();
    if (handle == nullptr)
        return;

    sprintf(path, "/data/dump_%s_%dx%d_client_target.dat",
                getHalPixelFormatString(handle->format),
                sunxi::getAllocWidth(handle),
                sunxi::getAllocHeight(handle));
    dumpLayer(path, handle, ctx->FramebufferTarget->acquireFence());

}

void Compositor::debugFreezeCheck(CompositionContext* ctx)
{
    unsigned int freezeCount;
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
        usleep(10*1000);
    }

    if (dump)
        dumpInputBuffer(ctx);
}

void Compositor::commit(CompositionContext* ctx)
{
    DTRACE_FUNC();
    { // scope of mLock
        std::scoped_lock<std::mutex> lock(mLock);

        // mCompositionLock.release() will be called be when we exiting from this scope
        auto deferReleaseFunc = [](ScopeLock* s){ s->release(); };
        std::unique_ptr<ScopeLock, std::function<void(ScopeLock *)>> scopeLockRelease(
            &mCompositionLock, deferReleaseFunc);

        if (mAssignment == nullptr) {
            DLOGE("not validateDisplay before commit!");
            return;
        }

#ifdef HWC_USE_STRATEGY_NEXT
        std::vector<PlaneInfo>& planeInfos = mDisplayEngine->getHardwarePlaneInfos();
        int layerCount = planeInfos.size() * SLOT_PER_CHANNEL;
#else
        int layerCount = mAssignment->Configs.size() * SLOT_PER_CHANNEL;
#endif
        mCurrentFrame = CommitThread::createFrame(layerCount);
        if (mCurrentFrame == nullptr) {
            DLOGE("alloc Frame error, out of memory");
            return;
        }

        syncinfo syncpt;
        if (mDisplayEngine->createSyncpt(&syncpt)) {
            DLOGW("create sync point failed");
            syncpt.fd = -1;
            syncpt.count = 0;
        }
        uniquefd fence(syncpt.fd);
        mCurrentFrame->frameNumber = syncpt.count;
        mCurrentFrame->releaseFence = uniquefd(fence.dup());

        if (CC_UNLIKELY(atrace_is_tag_enabled(ATRACE_TAG_GRAPHICS))) {
            char tag[64];
            snprintf(tag, 64, "%s#%d", mDebugName.c_str(), mCurrentFrame->frameNumber);
            mCurrentFrame->debugTag = std::string(tag);
        }
        DTRACE_SCOPED(mCurrentFrame->debugTag.c_str());

        setupFrame(syncpt.count);
        mCommitThread->queueFrame(std::move(mCurrentFrame));
        mCommitThread->waitForCommitFinish();
        mCommitVideo = false;
        for (auto& layer : ctx->InputLayers) {
            /*
             * Add release fence to every layers(even the client composition layer),
             * or the release fence will be invalid when the layer switch from device to client composition.
             */
            layer->setReleaseFence(fence.dup());
            if (isYuvFormat(layer))
                mCommitVideo = true;
        }
        ctx->RetireFence = uniquefd(fence.dup());

        if(mRotator != nullptr) {
            mRotator->postCommit(fence.dup());
        }

        // release postprocess task
        if (mPostProcess) {
            mPostProcess->onDisplayed(fence.dup());

            // destroy postprocess only after we had finish present this frame
            if (mRequestDestroy) {
                mDestroyPostProcessTask();
                mRequestDestroy = false;
            }
        }

        // clean up
        mPreviousPresentFence = std::move(fence);
#ifdef HWC_DE_PERF_ENABLED
        mDePerf->addSample(mAssignment.get());
#endif
        mAssignment = nullptr;
        mLayerPlanner.postCommit();
    }
    debugFreezeCheck(ctx);
}

#ifdef HWC_USE_STRATEGY_NEXT
int Compositor::setupFrame(unsigned int frameNumber)
{
    DTRACE_FUNC();

    std::vector<PlaneInfo>& planeInfos = mDisplayEngine->getHardwarePlaneInfos();
    std::vector<std::shared_ptr<ChannelConfig>> channels;
    for (int i = 0; i < planeInfos.size(); ++i) {
        auto config = std::make_shared<ChannelConfig>();
        config->Index = i;
        channels.push_back(config);
    }

    int zpos = 0;
    std::for_each(mAssignment->PlaneDatas.cbegin(), mAssignment->PlaneDatas.cend(),
            [&](const std::shared_ptr<PlaneData>& data) {
                uint32_t ch = data->Id;
                if (ch >= channels.size()) {
                    DLOGE("invalid channel: %d", ch);
                    return;
                }
                auto& cfg = channels[ch];
                cfg->Index = ch;
                cfg->VideoChannel = false;
                cfg->AFBDChannel = false;
                cfg->ScaleX = 1.0f;
                cfg->ScaleY = 1.0f;
                cfg->SplitMode = data->SplitMode;

                int slot = 0;
                for (auto& in : data->InputLayers) {
                    cfg->Slots[slot].Enable = true;
                    cfg->Slots[slot].DimLayer = isSoildLayer(in);
                    cfg->Slots[slot].Z = zpos;
                    cfg->Slots[slot].InputLayer = in;
                    slot++;
                }
                zpos++;
            });

    for (int i = 0; i < channels.size(); i++) {
        const std::shared_ptr<ChannelConfig>& cfg = channels[i];
        for (int s = 0; s < SLOT_PER_CHANNEL; s++) {
            int index = i * SLOT_PER_CHANNEL + s;
            disp_layer_config2* hwlayer = &(mCurrentFrame->layerConfigs[index]);
            setupLayerConfig(cfg, s, hwlayer, frameNumber);
        }
    }
    mCurrentFrame->totalHWLayerBandwidth = mAssignment->TotalBandwidthConsume;
    return 0;
}
#else
int Compositor::setupFrame(unsigned int frameNumber)
{
    DTRACE_FUNC();
    auto& configs = mAssignment->Configs;
    for (int i = 0; i < configs.size(); i++) {
        const std::shared_ptr<ChannelConfig>& cfg = configs[i];
        for (int s = 0; s < SLOT_PER_CHANNEL; s++) {
            int index = i * SLOT_PER_CHANNEL + s;
            disp_layer_config2* hwlayer = &(mCurrentFrame->layerConfigs[index]);
            setupLayerConfig(cfg, s, hwlayer, frameNumber);
        }
    }
    mCurrentFrame->totalHWLayerBandwidth = mAssignment->TotalHWLayerBandwidth;
    return 0;
}
#endif


void Compositor::parseMetadata(buffer_handle_t handle, int layer_dataspace)
{
#ifdef HDR_SUPPORTED
    if (handle == nullptr)
        return;

    private_handle_t *hdl = (private_handle_t *)handle;
    int ret = 0;
    void *map_ptr = NULL;
    int map_fd = hdl->metadata_fd;
    int input_mode;

    /* when hlg, force to process it using hdrvivid methods
     * whether if it has sunxi_metadata or not */
    if (layer_dataspace != HAL_DATASPACE_UNKNOWN) {
        int transfer = layer_dataspace & HAL_DATASPACE_TRANSFER_MASK;
        if (transfer == HAL_DATASPACE_TRANSFER_ST2084) {
            input_mode = 0;
        } else if (transfer == HAL_DATASPACE_TRANSFER_HLG) {
            input_mode = 1;
        }
    }

    if (0 == hdl->ion_metadata_size) {
        DLOGW("ion_metadata_size is 0");
        return;
    }
    map_ptr = mmap(NULL, hdl->ion_metadata_size, PROT_READ | PROT_WRITE,
                   MAP_SHARED, map_fd, 0);
    if (map_ptr == MAP_FAILED) {
        DLOGE("ion_map failed, map_fd=%d\n", map_fd);
        return;
    }
    struct sunxi_metadata *ptr = (struct sunxi_metadata *)map_ptr;

    if (ptr->flag == SUNXI_METADATA_FLAG_UNINITIALIZED)
        goto unmap;

    if (ptr->flag & SUNXI_METADATA_FLAG_HDR10P_HEADER) {
        processHdr10p(ptr);
    } else if (ptr->flag & SUNXI_METADATA_FLAG_HDRVIVID_HEADER) {
        if(mDataspace == IHWCPrivateService::eDataspaceSdr)
            processHdrvivid(0, input_mode, 100, ptr);
        else
            processHdrvivid(1, input_mode, 500, ptr);
    }
unmap:
    ret = munmap(map_ptr, hdl->ion_metadata_size);
    if (0 != ret) {
        DLOGD("munmap sunxi metadata failed ! ret=%d", ret);
    }
#endif
}

unsigned int Compositor::getIonMetadataFlag(buffer_handle_t handle)
{
    if (NULL != handle) {
        private_handle_t *hdl = (private_handle_t *)handle;
        int ret = 0;
        void *map_ptr = NULL;
        int map_fd = hdl->metadata_fd;
        unsigned int flag = 0;

        if (0 == hdl->ion_metadata_size) {
            DLOGW("ion_metadata_size is 0");
            return 0;
        }

        map_ptr = mmap(NULL, hdl->ion_metadata_size, PROT_READ, MAP_SHARED, map_fd, 0);
        if (map_ptr == MAP_FAILED) {
            DLOGE("ion_map failed, map_fd=%d\n", map_fd);
            return 0;
        }
        struct sunxi_metadata *ptr = (struct sunxi_metadata *)map_ptr;
        flag = ptr->flag;

        if (CC_UNLIKELY(Debug::get().enable(kTagStrategy))) {
            struct afbc_header *p = &(ptr->afbc_head);
            DLOGD("AFBC File Header:");
            DLOGD("  signature: %u, filehdr size: %u, version: %u, body size: %u", p->signature, p->filehdr_size, p->version, p->body_size);
            DLOGD("  components: %u, header layout: %u, yuv transform: %u, block split: %u", p->ncomponents, p->header_layout, p->yuv_transform, p->block_split);
            DLOGD("  inputbits: [%u, %u, %u, %u]", p->inputbits[0], p->inputbits[1], p->inputbits[2], p->inputbits[3]);
            DLOGD("  block size: %ux%u, buffer size: %ux%u", p->block_width, p->block_height, p->width, p->height);
            DLOGD("  left_crop: %u, top_crop: %u, block layout: %u", p->left_crop, p->top_crop, p->block_layout);
        }

        ret = munmap(map_ptr, hdl->ion_metadata_size);
        if (0 != ret) {
            DLOGD("munmap sunxi metadata failed ! ret=%d", ret);
        }
        return flag;
    } else {
        DLOGE("%s,%d", __FUNCTION__, __LINE__);
    }
    return 0;
}


void Compositor::setupMetadata(buffer_handle_t buf, disp_layer_info2 *layer_info) {
#ifdef GRALLOC_SUNXI_METADATA_BUF
    if (buf != nullptr) {
        private_handle_t *handle = (private_handle_t *)buf;
        int metadata_fd = handle->metadata_fd;
        unsigned int flag = handle->ion_metadata_flag;

#ifdef HDR_SUPPORTED
        if ((0 <= metadata_fd)
            && (flag & (SUNXI_METADATA_FLAG_AFBC_HEADER
                        | SUNXI_METADATA_FLAG_HDR10P_HEADER
                        | SUNXI_METADATA_FLAG_HDRVIVID_HEADER))) {
            handle->ion_metadata_flag = getIonMetadataFlag((buffer_handle_t)handle);
            layer_info->fb.metadata_flag = handle->ion_metadata_flag;
            layer_info->fb.metadata_size = handle->ion_metadata_size;
#else
        if ((0 <= metadata_fd) && (flag & SUNXI_METADATA_FLAG_AFBC_HEADER)) {
            handle->ion_metadata_flag = getIonMetadataFlag((buffer_handle_t)handle);
            layer_info->fb.metadata_flag = handle->ion_metadata_flag;
            layer_info->fb.metadata_size = handle->ion_metadata_size;
#endif

            uniquefd metadata(dup(handle->metadata_fd));
            layer_info->fb.metadata_fd = metadata.get();
            if (handle->ion_metadata_flag & SUNXI_METADATA_FLAG_AFBC_HEADER)
                layer_info->fb.fbd_en = 1;
            mCurrentFrame->deferMetadataFds.push_back(std::move(metadata));
        }
    }
#endif
}

void Compositor::setup3dUiLayer(disp_layer_info2 *info)
{
    if (info == nullptr) {
        DLOGW("info = null %s,%d", __FUNCTION__, __LINE__);
        return;
    }

    info->fb.flags = DISP_BF_STEREO_2D_DEPTH;
    info->fb.depth = 3;

    switch(m3Dmode) {
        case DISPLAY_2D_LEFT:
        case DISPLAY_2D_TOP:
        case DISPLAY_2D_DUAL_STREAM:
            info->b_trd_out = 0;
            info->fb.flags = DISP_BF_NORMAL;
            info->fb.depth = 0;
            break;
        case DISPLAY_3D_LEFT_RIGHT_HDMI:
        case DISPLAY_3D_TOP_BOTTOM_HDMI:
        case DISPLAY_3D_DUAL_STREAM:
            info->b_trd_out = 1;
            info->out_trd_mode = DISP_3D_OUT_MODE_FP;
            info->fb.flags = DISP_BF_STEREO_2D_DEPTH;
            info->fb.depth = 3;
            break;
        default :
            info->b_trd_out = 0;
            info->fb.flags = DISP_BF_NORMAL;
            info->fb.depth = 0;
            break;
    }
}

void Compositor::setup3dVideoLayer(disp_layer_info2 *info)
{
    if (info == nullptr) {
        DLOGW("info = null %s,%d", __FUNCTION__, __LINE__);
        return;
    }

    switch(m3Dmode) {
        case DISPLAY_2D_LEFT:
            info->b_trd_out = 0;
            info->fb.flags = DISP_BF_STEREO_SSH;
            break;
        case DISPLAY_2D_TOP:
            info->b_trd_out = 0;
            info->fb.flags = DISP_BF_STEREO_TB;
            break;
        case DISPLAY_3D_LEFT_RIGHT_HDMI:
            info->b_trd_out = 1;
            info->out_trd_mode = DISP_3D_OUT_MODE_FP;
            info->fb.flags = DISP_BF_STEREO_SSH;
            /*info->screen_win.x = 0;
             *info->screen_win.y = 0;
             *info->screen_win.width = 1920;
             *info->screen_win.height = 1080;*/
            break;
        case DISPLAY_3D_TOP_BOTTOM_HDMI:
            info->b_trd_out = 1;
            info->out_trd_mode = DISP_3D_OUT_MODE_FP;
            info->fb.flags = DISP_BF_STEREO_TB;
            /*info->screen_win.x = 0;
             *info->screen_win.y = 0;
             *info->screen_win.width = 1920;
             *info->screen_win.height = 1080;*/
            break;
        case DISPLAY_3D_DUAL_STREAM:
            info->b_trd_out = 1;
            info->out_trd_mode = DISP_3D_OUT_MODE_FP;
            info->fb.flags = DISP_BF_STEREO_FP;
            /*info->screen_win.x = 0;
             *info->screen_win.y = 0;
             *info->screen_win.width = 1920;
             *info->screen_win.height = 1080;*/
            break;
        case DISPLAY_2D_DUAL_STREAM:
        default :
            info->b_trd_out = 0;
            info->fb.flags = DISP_BF_NORMAL;
            break;
    }
}

void setupDataspace(disp_layer_info2 *layer_info, int32_t dataspace)
{
    unsigned int transfer = (dataspace & HAL_DATASPACE_TRANSFER_MASK)
        >> HAL_DATASPACE_TRANSFER_SHIFT;
    unsigned int standard = (dataspace & HAL_DATASPACE_STANDARD_MASK)
        >> HAL_DATASPACE_STANDARD_SHIFT;
    unsigned int range = (HAL_DATASPACE_RANGE_FULL
            != (dataspace & HAL_DATASPACE_RANGE_MASK)) ? 0 : 1; /* 0: limit. 1: full */

    /* color space table [standard][range] */
    const disp_color_space cs_table[][2] = {
        {DISP_UNDEF, DISP_UNDEF_F},
        {DISP_BT709, DISP_BT709_F},
        {DISP_BT470BG, DISP_BT470BG_F},
        {DISP_BT470BG, DISP_BT470BG_F},
        {DISP_BT601, DISP_BT601_F},
        {DISP_BT601, DISP_BT601_F},
        {DISP_BT2020NC, DISP_BT2020NC_F},
        {DISP_BT2020C, DISP_BT2020C_F},
        {DISP_FCC, DISP_FCC_F},
        {DISP_BT709, DISP_BT709_F},
        {DISP_BT709, DISP_BT709_F},
        {DISP_BT709, DISP_BT709_F},
    };
    if ((range < sizeof(cs_table[0]) / sizeof(cs_table[0][0]))
        && (standard < sizeof(cs_table) / sizeof(cs_table[0]))) {
        layer_info->fb.color_space = cs_table[standard][range];
    } else {
        DLOGW("unknown dataspace standard(0x%x) range(0x%x)", standard, range);
        layer_info->fb.color_space = range ? DISP_UNDEF_F : DISP_UNDEF;
    }

    const disp_eotf eotf_table[] = {
        DISP_EOTF_UNDEF,
        DISP_EOTF_LINEAR,
        DISP_EOTF_IEC61966_2_1,
        DISP_EOTF_BT601,
        DISP_EOTF_GAMMA22,
        DISP_EOTF_GAMMA28,  /* HAL_DATASPACE_TRANSFER_GAMMA2_6 */
        DISP_EOTF_GAMMA28,
        DISP_EOTF_SMPTE2084,
        DISP_EOTF_ARIB_STD_B67
    };
    if (transfer < sizeof(eotf_table) / sizeof(eotf_table[0])) {
        layer_info->fb.eotf = eotf_table[transfer];
    } else {
        DLOGW("unknown dataspace Transfer(0x%x)", transfer);
        layer_info->fb.eotf = DISP_EOTF_UNDEF;
    }
    //DLOGD("layer_info_fb: eotf=%d, cs=%d", layer_info->fb.eotf, layer_info->fb.color_space);
}


#define SUNXI_PIXEL_ALPHA  0
#define SUNXI_GLOBAL_ALPHA 1
#define SUNXI_GLOBAL_AND_PIXEL_ALPHA 2

int Compositor::setupLayerConfig(
        const std::shared_ptr<ChannelConfig>& cfg, int slotIndex,
        disp_layer_config2 *hwlayer, unsigned int frameNumber)
{
    const ChannelConfig::Slot& slot = cfg->Slots[slotIndex];
    const std::shared_ptr<Layer>& layer = slot.InputLayer;

    hwlayer->enable = slot.Enable;
    hwlayer->channel = cfg->Index;
    hwlayer->layer_id = slotIndex;
    hwlayer->info.id = frameNumber;

    if (!slot.Enable) {
        memset(&hwlayer->info, 0, sizeof(hwlayer->info));
        hwlayer->info.id = frameNumber;
        return 0;
    }

    // zorder and alpha config
    disp_layer_info2* info = &hwlayer->info;
    info->zorder = slot.Z;
    info->alpha_value = (int)ceil(layer->alpha() * 255.0f);
    info->alpha_mode = isBlendingLayer(layer) ? SUNXI_GLOBAL_AND_PIXEL_ALPHA
                                              : SUNXI_GLOBAL_ALPHA;
    info->fb.pre_multiply = isPremultLayer(layer) ? 1 : 0;

    // solid color layer config
    if (slot.DimLayer) {
        return setupColorModeLayer(layer, hwlayer);
    }

    setupDataspace(info, layer->dataspace());
    if (isYuvFormat(layer))
        parseMetadata(layer->bufferHandle(), layer->dataspace());
    setupMetadata(layer->bufferHandle(), &hwlayer->info);

    if (m3Dmode != DISPLAY_2D_ORIGINAL) {
        if (isYuvFormat(layer))
            setup3dVideoLayer(&hwlayer->info);
        else
            setup3dUiLayer(&hwlayer->info);
    }

    // buffer layer config
    assert(layer->bufferHandle() != nullptr);
    info->mode = LAYER_MODE_BUFFER;

    private_handle_t* handle = (private_handle_t *)layer->bufferHandle();
    uniquefd acquireFence(dup(layer->acquireFence()));
    hwc_rect_t crop = layer->sourceCrop();

    bool useRotateBuffer = false;
    uniquefd buffer(dup(handle->share_fd));

    /* setup postprocess output buffer */
    if (slot.rotBuffer) {
        acquireFence = uniquefd(dup(slot.rotBuffer->fence.get()));
        buffer = uniquefd(dup(slot.rotBuffer->buffer->buffer->handle));
        crop = slot.rotBuffer->crop;

        info->fb.size[0].width = slot.rotBuffer->buffer->width;
        info->fb.size[1].width = slot.rotBuffer->buffer->width / 2;
        info->fb.size[2].width = slot.rotBuffer->buffer->width / 2;
        info->fb.size[0].height = slot.rotBuffer->buffer->height;
        info->fb.size[1].height = slot.rotBuffer->buffer->height / 2;
        info->fb.size[2].height = slot.rotBuffer->buffer->height / 2;
        info->fb.align[0] = slot.rotBuffer->buffer->align;
        info->fb.align[1] = slot.rotBuffer->buffer->align;
        info->fb.align[2] = slot.rotBuffer->buffer->align;
        info->fb.format = toDispFormat(slot.rotBuffer->buffer->format);
        useRotateBuffer = true;

        goto SKIP_USE_ROTATOR;
    } else if (slot.ppBuffer) {
        handle = (private_handle_t *)slot.ppBuffer->buffer;
        acquireFence = uniquefd(dup(slot.ppBuffer->fence.get()));
        buffer = uniquefd(dup(handle->share_fd));
        crop = Rect(slot.ppBuffer->width, slot.ppBuffer->height);

        goto SKIP_USE_ROTATOR;
    }

    // handle transform layer:
    // 1. replace the layer buffer handle with rotated buffer from RotatorManager
    // 2. transform the source crop
    // 3. replace the acquire fence
    if (layer->transform() != HWC2::Transform::None && mRotator!= nullptr) {
        const OutputBuffer_t* rotatedBuf;
        int acqfence;
        int error = mRotator->getRotatedBuffer(layer, &rotatedBuf, &acqfence);
        if (error == 0) {
            int32_t transform = static_cast<int32_t>(layer->transform());
            hwc_rect_t tmp = crop;
            switch (transform) {
                case HAL_TRANSFORM_FLIP_V:
                    crop.top    = handle->height - tmp.bottom;
                    crop.bottom = handle->height - tmp.top;
                    break;
                case HAL_TRANSFORM_FLIP_H:
                    crop.left   = rotatedBuf->width - tmp.right;
                    crop.right  = rotatedBuf->width - tmp.left;
                    break;
                case HAL_TRANSFORM_ROT_90:
                    // After rotate 90 degree, the last line of source buffer has been place
                    // at the first column of rotated buffer.
                    // crop.left   = (rotatedBuf->width - tmp.bottom) - (rotatedBuf->width - handle->height);
                    // crop.right  = (rotatedBuf->width - tmp.top)    - (rotatedBuf->width - handle->height);
                    crop.left   = handle->height - tmp.bottom;
                    crop.right  = handle->height - tmp.top;
                    crop.top    = tmp.left;
                    crop.bottom = tmp.right;
                    break;
                case HAL_TRANSFORM_ROT_180:
                    crop.left   = rotatedBuf->width - tmp.right;
                    crop.right  = rotatedBuf->width - tmp.left;
                    crop.top    = handle->height - tmp.bottom;
                    crop.bottom = handle->height - tmp.top;
                    break;
                case HAL_TRANSFORM_ROT_270:
                    crop.left   = tmp.top;
                    crop.right  = tmp.bottom;
                    crop.top    = rotatedBuf->height - tmp.right;
                    crop.bottom = rotatedBuf->height - tmp.left;
                    break;
                case HWC_TRANSFORM_FLIP_H_ROT_90:
                    crop.left   = handle->height - tmp.bottom;
                    crop.right  = handle->height - tmp.top;
                    crop.top    = handle->width - tmp.right;
                    crop.bottom = handle->width - tmp.left;
                    break;
                case HWC_TRANSFORM_FLIP_V_ROT_90:
                    crop.left   = tmp.top;
                    crop.right  = tmp.bottom;
                    crop.top    = tmp.left;
                    crop.bottom = tmp.right;
                    break;
            }

            acquireFence = uniquefd(acqfence);
            buffer = uniquefd(dup(rotatedBuf->buffer->handle));

            // use transform buffer to setup layer info
            info->fb.size[0].width = rotatedBuf->width;
            info->fb.size[1].width = rotatedBuf->width / 2;
            info->fb.size[2].width = rotatedBuf->width / 2;
            info->fb.size[0].height = rotatedBuf->height;
            info->fb.size[1].height = rotatedBuf->height / 2;
            info->fb.size[2].height = rotatedBuf->height / 2;
            info->fb.align[0] = rotatedBuf->align;
            info->fb.align[1] = rotatedBuf->align;
            info->fb.align[2] = rotatedBuf->align;
            info->fb.format = toDispFormat(rotatedBuf->format);
            useRotateBuffer = true;
        } else {
            DLOGE("rotate layer marked as device composition, but failed");
        }
    }

SKIP_USE_ROTATOR:
    Rect dispFrame(layer->displayFrame());
    dispFrame = mTransform.transform(dispFrame);

    switch (cfg->SplitMode) {
        case SPLIT_LEFT_HALF:
            dispFrame = half_left(dispFrame);
            crop = half_left(crop);
            break;
        case SPLIT_RIGHT_HALF:
            dispFrame = half_right(dispFrame);
            crop = half_right(crop);
            break;
        case SPLIT_NONE:
        default:
            break;
    }

    info->fb.crop.x = (long long)crop.left << 32;
    info->fb.crop.y = (long long)crop.top  << 32;
    info->fb.crop.width  = (long long)(crop.right - crop.left) << 32;
    info->fb.crop.height = (long long)(crop.bottom - crop.top) << 32;

    if (!useRotateBuffer) {
        info->fb.size[0].width = getAllocWidth(handle);
        info->fb.size[1].width = getAllocWidth(handle, 1);
        info->fb.size[2].width = getAllocWidth(handle, 2);
        info->fb.size[0].height = getAllocHeight(handle);
        info->fb.size[1].height = getAllocHeight(handle, 1);
        info->fb.size[2].height = getAllocHeight(handle, 2);
        info->fb.align[0] = getAwByteAlign(handle)[0];
        info->fb.align[1] = getAwByteAlign(handle)[1];
        info->fb.align[2] = getAwByteAlign(handle)[2];
        info->fb.format = toDispFormat(handle->format);
    }

    // display frame
    // TODO: apply video ratio config
    info->screen_win.x = dispFrame.left;
    info->screen_win.y = dispFrame.top;
    info->screen_win.width  = dispFrame.width();
    info->screen_win.height = dispFrame.height();

    info->fb.fd = buffer.get();
    hw_layer_info_revise(info);
    mCurrentFrame->deferBufferFds.push_back(std::move(buffer));

    // merge acquire fence here
    int fd = fence_merge("hwcacquire", acquireFence.get(),
            mCurrentFrame->acquireFence.get());
    mCurrentFrame->acquireFence = uniquefd(fd);
    return 0;
}

int Compositor::setupColorModeLayer(
        const std::shared_ptr<Layer>& layer, disp_layer_config2* hwlayer)
{
    hwc_color_t color = layer->solidColor();
    disp_layer_info2* info = &hwlayer->info;

    info->mode = LAYER_MODE_COLOR;
    info->color = (color.a << 24) | (color.r << 16) | (color.g << 8) | color.b;
    info->fb.format = DISP_FORMAT_ARGB_8888;

    // display frame
    Rect dispFrame(layer->displayFrame());

    dispFrame = mTransform.transform(dispFrame);
    info->screen_win.x = dispFrame.left;
    info->screen_win.y = dispFrame.top;
    info->screen_win.width  = dispFrame.width();
    info->screen_win.height = dispFrame.height();

    // crop and fb size
    info->fb.crop.x = 0;
    info->fb.crop.y = 0;
    info->fb.crop.width  = (long long)(dispFrame.width()) << 32;
    info->fb.crop.height = (long long)(dispFrame.height()) << 32;
    info->fb.size[0].width  = dispFrame.width();
    info->fb.size[0].height = dispFrame.height();

    return 0;
}

void Compositor::blank(bool enabled)
{
    std::unique_lock<std::mutex> lock(mLock);
    mBlankOutput = enabled;

    if (mDramServiceAvailable && !mPrimary)
        DramDfsService::getInstance().setExternalDisplayActive(!mBlankOutput);

    if (!mBlankOutput)
        return;

    // wait until commit process is finish
    mCompositionLock.wait(lock);

    // on display output blank, we need to send a black frame to driver,
    // so that it can replace current frame and signal the release fence
    const CompositionEngine::Attribute& attr = mDisplayEngine->getAttribute();
    int totalChannl = attr.maxHybridChannelCount + attr.maxRGBChannelCount;
    int layerCount = totalChannl * SLOT_PER_CHANNEL;
    std::unique_ptr<Frame> blackFrame = CommitThread::createFrame(layerCount);
    if (blackFrame == nullptr) {
        DLOGE("alloc black frame error, out of memory");
        return;
    }

    syncinfo syncpt;
    if (mDisplayEngine->createSyncpt(&syncpt)) {
        DLOGW("create sync point failed");
        syncpt.fd = -1;
        syncpt.count = 0;
    }
    uniquefd fence(syncpt.fd);
    blackFrame->frameNumber = syncpt.count;
    blackFrame->releaseFence = uniquefd(fence.dup());

    // mark all layer as disable
    for (int i = 0; i < totalChannl; i++) {
        for (int s = 0; s < SLOT_PER_CHANNEL; s++) {
            int index = i * SLOT_PER_CHANNEL + s;
            disp_layer_config2* cfg = &(blackFrame->layerConfigs[index]);
            cfg->enable   = 0;
            cfg->channel  = i;
            cfg->layer_id = s;
            cfg->info.id = syncpt.count;
        }
    }
    mCommitThread->queueFrame(std::move(blackFrame));

    // block here until this black frame has been present on display.
    sync_wait(mPreviousPresentFence.get(), DEFAULT_FENCE_TIMEOUT);
    mPreviousPresentFence = std::move(fence);
}

int Compositor::freeze(bool freeze)
{
    std::unique_lock<std::mutex> lock(mLock);
    // wait until commit process is finish
    mCompositionLock.wait(lock);
    mFreezeContent = freeze;
    if (!freeze)
        mFreezeCount = 0;
    else
        mFreezeCount += 1;

    DLOGD("enable: %d count %d", mFreezeContent, mFreezeCount);
    return 0;
}

void Compositor::setTraceNameSuffix(const char *suffix)
{
    mTraceNameSuffix = std::string("queueFrame.");
    mTraceNameSuffix.append(suffix);
    mDebugName = std::string(suffix);
}

void Compositor::setPrimary(bool isPrimary)
{
    mPrimary = isPrimary;
}

void Compositor::skipFrameEnable(bool enabled)
{
    mSkipFrameEnabled = enabled;
}

void Compositor::setColorTransform(const float *matrix, int32_t hint)
{
    mColorTransform = static_cast<android_color_transform_t>(hint);
    memcpy(&mColorMatrix[0], matrix, sizeof(*matrix) * 16);
    mDisplayEngine->setColorMatrix(mColorMatrix);
}

void Compositor::setRefreshCallback(RefreshCallback cb)
{
    mRefreshCallback = cb;
}

void Compositor::setForceClientCompositionOnFreezed(bool enable)
{
    mForceClientCompositionOnOutputFreezed = enable;
}

void Compositor::setCompositionStrategy(int strategy) {
    mUserSpecifiedStrategy = static_cast<StrategyType>(strategy);
}

int Compositor::setPostprocess(bool enable)
{
    if (enable) {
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

StrategyType Compositor::pickCompositionStrategy() const
{
    if (mUserSpecifiedStrategy)
        return mUserSpecifiedStrategy.value();

    if (mPrimary && mCommitIdle && !mCommitVideo &&
          mFrameRateAuditor.isNeedGPUComposiLastFrame()) {
        return eGPUOnly;
    }
    return eHardwareFirst;
}

void Compositor::dump(std::string& out)
{
    out += StringPrintf("\tBlank %d\n", mBlankOutput);
    out += StringPrintf("\t3D output %d\n", mOutput3D);
    out += StringPrintf("\tColor Transform [%d]\n", mColorTransform);
    if (mColorTransform != HAL_COLOR_TRANSFORM_IDENTITY)
        out += StringPrintf("\t\t%2.2f %2.2f %2.2f %2.2f\n"
                            "\t\t%2.2f %2.2f %2.2f %2.2f\n"
                            "\t\t%2.2f %2.2f %2.2f %2.2f\n"
                            "\t\t%2.2f %2.2f %2.2f %2.2f\n",
                            mColorMatrix[0], mColorMatrix[1],
                            mColorMatrix[2], mColorMatrix[3],
                            mColorMatrix[4], mColorMatrix[5],
                            mColorMatrix[6], mColorMatrix[7],
                            mColorMatrix[8], mColorMatrix[9],
                            mColorMatrix[10], mColorMatrix[11],
                            mColorMatrix[12], mColorMatrix[13],
                            mColorMatrix[14], mColorMatrix[15]
                           );
    out += std::string("\tScreen Transform: ") + mTransform.toString();

    out += StringPrintf("\tSkipFrameEnabled: %d\n", mSkipFrameEnabled);

#ifdef HWC_USE_STRATEGY_NEXT
    out += StringPrintf("\tChannel Features:\n");
    std::vector<PlaneInfo>& planeInfos = mDisplayEngine->getHardwarePlaneInfos();
    for (auto& info : planeInfos) {
        out += StringPrintf("\t  [%02d] mask 0x%016" PRIx64 " LineBuffer YUV:%4d RGB:%4d Compress stride: %4d\n",
                info.id, info.features.mask, info.features.limit.maxYuvWidth,
                info.features.limit.maxRgbWidth, info.features.limit.compressedBufferStride);
    }
#endif

    out += std::string("\tCommitThread: ");
    mCommitThread->dump(out);

    if (mRotator) {
        out += std::string("\tHardwareRotator: ");
        mRotator->dump(out);
    }
    out += std::string("\tLayer: \n");
    mLayerPlanner.dump(out);

    if (mPostProcess)
        mPostProcess->dump(out);

#ifdef HWC_DE_PERF_ENABLED
    mDePerf->dump(out);
#endif
}

} // namespace sunxi

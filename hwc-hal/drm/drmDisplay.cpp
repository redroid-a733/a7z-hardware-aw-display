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

#include <android-base/stringprintf.h>
#include <cutils/properties.h>
#include <sync/sync.h>
#include <algorithm>
#include <map>

#include "ColorMatrix.h"
#include "Compositor.h"
#include "Debug.h"
#include "Display.h"
#include "FenceMonitor.h"
#include "drmConnector.h"
#include "drmDisplay.h"
#include "uniquefd.h"



#include <sys/syscall.h>


using android::base::StringPrintf;

// default fence timeout in ms
#define DEFAULT_FENCE_TIMEOUT 3000

namespace sunxi {

DrmDisplay::DrmDisplay(std::string name, std::shared_ptr<DrmPipeline>& pipe, const Config& config)
    : mDisplayPipeline(pipe),
      mCommitedState(nullptr),
      mPreparedState(nullptr),
      mDeferredState(nullptr),
      mDeviceName(name),
      mDefaultConfig(config),
      mDisplayEventListener(),
      mVsyncEnabled(false),
      mPowerMode(HWC2_POWER_MODE_OFF),
      mCompositor(new Compositor(*pipe)),
      mColorTransform(HAL_COLOR_TRANSFORM_IDENTITY),
      mDemoDirty(false),
      mSmartBackligntDemoDirty(false)
{
    initColorMatrixToIdentity();
    initDisplayConfigs();
}

DrmDisplay::~DrmDisplay()
{
    if (mVsyncThread) {
        mVsyncThread->setVsyncEnabled(this, false);
        mVsyncThread->removeEventHandler(this);
        mVsyncThread = nullptr;
    }

    mCommitedState = nullptr;
    mPreparedState = nullptr;
    mDeferredState = nullptr;
    DLOGI("%s destroy", mDeviceName.c_str());
}

const char *DrmDisplay::name()
{
    return mDeviceName.c_str();
}

const DeviceBase::Config &DrmDisplay::getDefaultConfig()
{
    return mDefaultConfig;
}

void DrmDisplay::initDisplayConfigs()
{
    mSupportedConfigs.clear();

    const DrmConnector* connector = mDisplayPipeline->connector();
    std::vector<DrmMode> modes = connector->getSupportedModes();

    int32_t configId = 0;
    uint32_t activeModeId = connector->getActiveModeId();

    std::for_each(modes.begin(), modes.end(), [&](const DrmMode& m) {
        if (connector->lcd()) {
            mSupportedConfigs.emplace(configId, m);
            configId++;
        } else {
            if (activeModeId == m.getBlobId())
                mSupportedConfigs.emplace(configId, m);
        }
    });

    // fixup the default config
    for (auto& iter : mSupportedConfigs) {
        if (iter.second.getBlobId() == activeModeId) {
            mDefaultConfig.configId = iter.first;
            mDefaultConfig.refreshRate = DrmMode::refreshRate(&iter.second);
            mActiveConfig = mDefaultConfig.configId;
        }
    }
}

int DrmDisplay::getDisplayConfigurations(std::vector<DisplayConfig>* out)
{
    if (out == nullptr)
        return -EINVAL;

    out->clear();
    out->reserve(mSupportedConfigs.size());

    DisplayConfig config;
    config.mWidth = mDefaultConfig.width;
    config.mHeight = mDefaultConfig.height;
    config.mDpiX = mDefaultConfig.dpix / 1000.0f;
    config.mDpiY = mDefaultConfig.dpiy / 1000.0f;
    config.mConfigGroup = 0;

    for (auto& [id, mode] : mSupportedConfigs) {
        config.mId = id;
        config.mVsyncPeriodNanos = 1000000000ULL / DrmMode::refreshRate(&mode);
        /*
         * We only support multiple frame rate now, but not VRR,
         * So do not enable VRR in DisplayConfigurations.
         *
         * config.setMinFrameIntervalNs(config.mVsyncPeriodNanos);
         */
        out->emplace_back(config);
    }
    DisplayConfig::addConfigGroups(out);

    return 0;
}

int DrmDisplay::getLegacyDisplayConfigs(std::vector<DeviceBase::Config>* out)
{
    std::vector<DisplayConfig> configs;
    getDisplayConfigurations(&configs);

    out->clear();
    out->reserve(configs.size());

    Config config;
    config.width = mDefaultConfig.width;
    config.height = mDefaultConfig.height;
    config.dpix = mDefaultConfig.dpix;
    config.dpiy = mDefaultConfig.dpiy;
    config.maxLuminance = 1000;
    config.isSupportHdr = 0;

    for (auto& it : configs) {
        config.name = std::string("config-") + std::to_string(it.mId);
        config.configId = it.mId;
        config.refreshRate = (int)ceil(1000000000.0f / it.mVsyncPeriodNanos);
        config.vsyncPeriodNanos = it.mVsyncPeriodNanos;
        config.configGroup = it.mConfigGroup;
        out->emplace_back(config);
        DLOGD_IF(kTagVRR, "config: %d %s %dx%d@%dHz", config.configId, config.name.c_str(),
                config.width, config.height, config.refreshRate);
    }

    return 0;
}

int DrmDisplay::getRefreshRate()
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mCurrentState.refreshRate;
}

int DrmDisplay::getActiveConfig()
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mActiveConfig;
}

int DrmDisplay::getCurrentDisplayConfiguration(DisplayConfig* out)
{
    std::lock_guard<std::mutex> lock(mMutex);

    std::vector<DisplayConfig> configs;
    getDisplayConfigurations(&configs);

    for (auto& it : configs) {
        if (it.mId == mActiveConfig) {
            *out = it;
            return 0;
        }
    }

    return -EINVAL;
}

DrmDisplay::OutputState& DrmDisplay::OutputState::operator=(DrmDisplay::OutputState& rhs)
{
    this->pipeline = rhs.pipeline;
    this->xres = rhs.xres;
    this->yres = rhs.yres;
    this->refreshRate = rhs.refreshRate;
    this->requestMode = std::move(rhs.requestMode);
    this->seamless = rhs.seamless;
    return *this;
}

void DrmDisplay::latchOutputState()
{
    std::lock_guard<std::mutex> lock(mMutex);

    // update screen size when output mode change
    if (mCurrentState.requestMode) {
        mCurrentState.xres = mCurrentState.requestMode->getModeInfo().hdisplay;
        mCurrentState.yres = mCurrentState.requestMode->getModeInfo().vdisplay;
    }

    mActivedState = mCurrentState;
    mCompositor->setScreenSize(mActivedState.xres, mActivedState.yres);
    mCompositor->setContentMargin(mCurrentState.margin[0], mCurrentState.margin[1],
                                  mCurrentState.margin[2], mCurrentState.margin[3]);
}

void DrmDisplay::setPipeline(std::shared_ptr<DrmPipeline>& pipeline)
{
    mCurrentState.pipeline = pipeline;
}

void DrmDisplay::prepare(CompositionContext *ctx)
{
    DTRACE_NAME("DrmDisplay::prepare");

    // latch output state config and sync to compositor
    latchOutputState();

#ifdef NO_COMPOSITOR
    // Make all input layers as GPU composition
    for (auto& layer : ctx->InputLayers) layer->setValidatedType(HWC2::Composition::Client);
#else
    mCompositor->setFramebufferSize(ctx->Viewport.width(), ctx->Viewport.height());

    mPreparedState = std::make_unique<DrmPipeline::AtomicCommitArgs>();
    mPreparedState->active.reset();
    mCompositor->planning(ctx, mPreparedState->composition);
#endif
}

void DrmDisplay::commit(CompositionContext *ctx)
{
    DTRACE_NAME("DrmDisplay::commit");

    commitInternal(ctx);
    mCompositor->postCommit(ctx);

    if (CC_UNLIKELY(atrace_is_tag_enabled(ATRACE_TAG_GRAPHICS)))
        FenceDebugger::queueFence(mDisplayPipeline->getId(), ctx->RetireFence.dup());
}

void DrmDisplay::commitInternal(CompositionContext* ctx)
{
    std::lock_guard<std::mutex> lock(mMutex);

    if (mPreparedState == nullptr) {
        DLOGE("not validateDisplay before commit!");
        return;
    }

    if (mCommitedState && mCommitedState->outFence.get() >= 0) {
        DTRACE_SCOPED("wait-previous-commited");
        sync_wait(mCommitedState->outFence.get(), DEFAULT_FENCE_TIMEOUT);
    }

    #ifdef NO_COMPOSITOR
    auto args = std::make_unique<DrmPipeline::AtomicCommitArgs>();
    args->active.reset();
    args->composition.push_back({ctx->FramebufferTarget, nullptr, 0, 0});
    #endif

    if (mActivedState.requestMode) {
        mPreparedState->metadata.mode = mActivedState.requestMode->getBlobId();
        mPreparedState->metadata.seamless = mActivedState.seamless;
        mActivedState.requestMode = nullptr;
    }

    if (mPixelFormat) {
        mPreparedState->metadata.pixelFormat = mPixelFormat;
        mPixelFormat = std::nullopt;
    }

    if (mDynamicRange) {
        mPreparedState->metadata.dynamicRange = mDynamicRange;
        mDynamicRange = std::nullopt;
    }

    // setup color enhance
    if (mColorEnhance) {
        mPreparedState->metadata.enhance = mColorEnhance;
        mColorEnhance = std::nullopt;
    }

    if (mDemoDirty) {
        mDemoDirty = false;
        EnhanceDemo demo = {mDemoMode, mActivedState.xres > mActivedState.yres};
        mPreparedState->metadata.demo_mode.emplace(demo);
    }
    // setup writeback request
    if (mWritebackRequest) {
        mPreparedState->metadata.writeback = mWritebackRequest;
        mWritebackRequest = std::nullopt;
    }

    if (mGammaLut) {
        mPreparedState->metadata.gamma_lut = std::move(mGammaLut);
        mPreparedState->metadata.gamma_lut_size = mGammaLutSize;
        mGammaLutSize = 0;
    }

    if (mSmartBacklight) {
        mPreparedState->metadata.smartbacklight = mSmartBacklight;
        mSmartBacklight = std::nullopt;
    }

    if (mSmartBackligntDemoDirty) {
        mSmartBackligntDemoDirty = false;
        EnhanceDemo demo = {mSmartBackligntDemoMode, mActivedState.xres > mActivedState.yres};
        mPreparedState->metadata.smartbacklight_mode.emplace(demo);
    }

    if (mColorTransformDirty) {
        {
            ColorMatrix matrix;
            memcpy(&matrix.Matrix[0], &mColorMatrix[0], sizeof(mColorMatrix));
            mPreparedState->metadata.matrix = matrix;
        }
        mColorTransformDirty = false;
    }

    mDisplayPipeline->setScreenTransform(mCompositor->getScreenTransform());
    mDisplayPipeline->commit(*mPreparedState);
    ctx->RetireFence = uniquefd{dup(mPreparedState->outFence.get())};

    for (auto& layer : ctx->InputLayers) {
        /*
         * Add release fence to every layers(even the client composition layer),
         * or the release fence will be invalid when the layer switch from device to client
         * composition.
         */
        layer->setExplicitReleaseFence(ctx->RetireFence.dup());
    }

    mDeferredState = std::move(mCommitedState);
    mCommitedState = std::move(mPreparedState);
}

void DrmDisplay::setEventListener(std::weak_ptr<EventListener> listener)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mDisplayEventListener = listener;
}

void DrmDisplay::setVsyncEnabled(bool enabled)
{
    std::lock_guard<std::mutex> lock(mMutex);

    setVsyncEnabledInternal(enabled);
    DLOGD_IF(kTagVSync, "%s vsync enable %d", mDeviceName.c_str(), enabled);
}

void DrmDisplay::skipFrameEnable(bool enabled)
{
    DLOGW("%s skip frame enable %d, not supported!", mDeviceName.c_str(), enabled);
}

void DrmDisplay::setColorTransform(const float *matrix, int32_t hint)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mColorTransform = static_cast<android_color_transform_t>(hint);
        memcpy(&mAndroidColorMatrix.Matrix[0], matrix, sizeof(*matrix) * 16);
        updateColorMatrix();
        mColorTransformDirty = true;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();
}

int DrmDisplay::setWhitePoint(hwc_color_t whitepoint)
{
    DLOGD_IF(kTagEnhance, "sRGB WhitePoint: A-%d R-%d G-%d B-%d", whitepoint.a, whitepoint.r,
            whitepoint.g, whitepoint.b);
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mWhitePoint = whitepoint;
        updateColorMatrix();
        mColorTransformDirty = true;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

bool DrmDisplay::whitepointTransform() const
{
    return (mWhitePoint.r != 255 || mWhitePoint.g != 255 || mWhitePoint.b != 255);
}

void DrmDisplay::initColorMatrixToIdentity()
{
    mColorTransformDirty = false;
    mColorTransform = HAL_COLOR_TRANSFORM_IDENTITY;
    mWhitePoint = {0xff, 0xff, 0xff, 0xff};
    updateColorMatrix();
}

void DrmDisplay::updateColorMatrix()
{
    ColorMatrix matrix;

    if (whitepointTransform()) {
        unsigned int color[3] = {mWhitePoint.r, mWhitePoint.g, mWhitePoint.b};
        matrix = computeColorMatrixFromRGBColor(color);
    } else {
        // Identity Matrix
        for (int i = 0; i < 16; i++) matrix.Matrix[i] = 0.0f;
        matrix.Matrix[0] = matrix.Matrix[5] = matrix.Matrix[10] = matrix.Matrix[15] = 1.0f;
    }

    if (mColorTransform != HAL_COLOR_TRANSFORM_IDENTITY)
        matrix = mAndroidColorMatrix * matrix;

    memcpy(&mColorMatrix[0], &matrix.Matrix[0], sizeof(matrix));
}

void DrmDisplay::setVsyncEnabledInternal(bool enabled)
{
    mVsyncEnabled.store(enabled);

    if (enabled && mVsyncThread == nullptr) {
        mVsyncThread = mDisplayPipeline->createVsyncThread();
        mVsyncThread->addEventHandler(this, static_cast<drmVsyncThread::EventHandler*>(this));
    }

    if (mVsyncThread)
        mVsyncThread->setVsyncEnabled(this, enabled);
}

void DrmDisplay::setOutput(int xres, int yres, int refreshrate)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mCurrentState.xres = xres;
    mCurrentState.yres = yres;
    mCurrentState.refreshRate = refreshrate;
    mCurrentState.seamless = false;
    requestRefreshLocked();
}

int DrmDisplay::setMode(std::unique_ptr<DrmMode>& mode)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mCurrentState.requestMode = std::move(mode);
    mCurrentState.seamless = false;
    requestRefreshLocked();
    return 0;
}

int DrmDisplay::setMargin(int l, int r, int t, int b)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mCurrentState.margin[0] = l;
    mCurrentState.margin[1] = r;
    mCurrentState.margin[2] = t;
    mCurrentState.margin[3] = b;
    requestRefreshLocked();
    return 0;
}

int DrmDisplay::getMargin(int *l, int *r, int *t, int *b)
{
    std::lock_guard<std::mutex> lock(mMutex);
    *l = mCurrentState.margin[0];
    *r = mCurrentState.margin[1];
    *t = mCurrentState.margin[2];
    *b = mCurrentState.margin[3];
    return 0;
}

int DrmDisplay::setPixelFormat(int32_t pixelFormat)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mPixelFormat = pixelFormat;
    requestRefreshLocked();
    return 0;
}

int DrmDisplay::setDynamicRange(int32_t dynamicRange)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mDynamicRange = dynamicRange;
    requestRefreshLocked();
    return 0;
}

HWC2::Error DrmDisplay::setActiveConfig(int32_t config)
{
    std::lock_guard<std::mutex> lock(mMutex);

    if (mSupportedConfigs.count(config) == 0) {
        DLOGE("unsupport active config: %d", config);
        return HWC2::Error::BadConfig;
    }

    const DrmMode& mode = mSupportedConfigs[config];
    mCurrentState.requestMode = std::make_unique<DrmMode>(mode);
    mCurrentState.seamless = false;
    mCurrentState.refreshRate = DrmMode::refreshRate(&mode);
    mActiveConfig = config;
    requestRefreshLocked();

    DLOGI("DrmMode %s", mode.toString().c_str());
    return HWC2::Error::None;
}

HWC2::Error DrmDisplay::setActiveConfigWithConstraints(int32_t config, bool seamless,
        int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out)
{
    std::lock_guard<std::mutex> lock(mMutex);

    if (mActiveConfig == config)
        return HWC2::Error::None;

    if (mSupportedConfigs.count(config) == 0) {
        DLOGE("unsupport active config: %d", config);
        return HWC2::Error::BadConfig;
    }

    std::vector<DisplayConfig> configs;
    getDisplayConfigurations(&configs);

    auto getDisplayConfigFn = [&](int32_t id) -> const DisplayConfig* {
        for (int i = 0; i < configs.size(); ++i) {
            if (configs[i].mId == id) {
                return &configs[i];
            }
        }
        return nullptr;
    };

    const DisplayConfig* current = getDisplayConfigFn(mActiveConfig);
    const DisplayConfig* next = getDisplayConfigFn(config);

    if (!current || !next) {
        DLOGE("getDisplayConfigFn failed");
        return HWC2::Error::BadConfig;
    }

    if (seamless && current->mConfigGroup != next->mConfigGroup) {
        DLOGE("SeamlessNotAllowed with seamless = true");
        return HWC2::Error::SeamlessNotAllowed;
    }

    const DrmMode& mode = mSupportedConfigs[config];
    mCurrentState.requestMode = std::make_unique<DrmMode>(mode);
    mCurrentState.seamless = true;
    mCurrentState.refreshRate = DrmMode::refreshRate(&mode);
    mActiveConfig = config;

    int64_t now = systemTime(SYSTEM_TIME_MONOTONIC);
    desiredTimeNanos = desiredTimeNanos < now ? now : desiredTimeNanos;
    out.newVsyncAppliedTimeNanos = desiredTimeNanos + DrmMode::periodNanos(&mSupportedConfigs[config]) * 2;
    out.refreshTimeNanos = desiredTimeNanos + DrmMode::periodNanos(&mSupportedConfigs[config]);
    out.refreshRequired = true;

    DLOGI("DrmMode %s", mode.toString().c_str());
    return HWC2::Error::None;
}

void DrmDisplay::setActive(bool active)
{
    std::lock_guard<std::mutex> lock(mMutex);

    if (mCommitedState && mCommitedState->outFence.get() >= 0) {
        DTRACE_SCOPED("wait-previous-commited");
        sync_wait(mCommitedState->outFence.get(), DEFAULT_FENCE_TIMEOUT);
    }

    DrmPipeline::AtomicCommitArgs arg;
    arg.active = active;
    arg.composition.clear();
    mDisplayPipeline->commit(arg);

    DLOGI("DrmDisplay[%s] active: %d", mDeviceName.c_str(), active);
}

void DrmDisplay::setCompositionStrategy(int strategy)
{
    mCompositor->setCompositionStrategy(strategy);
}

void DrmDisplay::requestRefreshLocked()
{
    EventListener *handler = mDisplayEventListener.lock().get();
    if (handler) {
        handler->onRefresh();
    }
}

void DrmDisplay::onVsync(DisplayToken token, int64_t timestamp)
{
    DLOGI_IF(kTagVSync, "%s(CRTC.%d) timestamp %lld mVsyncEnabled=%d",
             mDeviceName.c_str(),
             mDisplayPipeline->getPipelineInfo().crtcId,
             timestamp, mVsyncEnabled.load());

    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        handler = mDisplayEventListener.lock().get();
    }

    if (mVsyncEnabled.load() && handler) {
        handler->onVsync(timestamp);
    }
}

int32_t DrmDisplay::setPowerMode(int32_t mode)
{
    hwc2_power_mode_t pm = static_cast<hwc2_power_mode_t>(mode);

    switch (pm) {
        case HWC2_POWER_MODE_OFF:
            setVsyncEnabledInternal(false);
            setActive(false);
            break;
        case HWC2_POWER_MODE_ON:
            setActive(true);
            break;
        case HWC2_POWER_MODE_DOZE:
        case HWC2_POWER_MODE_DOZE_SUSPEND:
        default:
            return HWC2_ERROR_UNSUPPORTED;
    };



    /*AW_CODE;DroidBoostSpecial-2.1.12:experience:diplay-optimize(cpu-uclamp);jscese240829
     * reference:sf-setpowemode-policy:ro.surface_flinger.uclamp.min */
    static int kUclampMin =
            property_get_int32("persist.vendor.hwc.uclamp.min",512);
    struct sched_attr {
        uint32_t size;
        uint32_t sched_policy;
        uint64_t sched_flags;
        int32_t sched_nice;
        uint32_t sched_priority;
        uint64_t sched_runtime;
        uint64_t sched_deadline;
        uint64_t sched_period;
        uint32_t sched_util_min;
        uint32_t sched_util_max;
    };
    sched_attr attr = {};
    attr.size = sizeof(attr);
    attr.sched_flags = (SCHED_FLAG_KEEP_ALL | SCHED_FLAG_UTIL_CLAMP);
    attr.sched_util_min = (mode == HWC2_POWER_MODE_ON)? kUclampMin:0;
    attr.sched_util_max = 1024;
    if (syscall(__NR_sched_setattr, 0, &attr, 0)) {
        DLOGE("Couldn't set UCLAMP");
    }
    /*end*/

    mPowerMode = pm;
    DLOGI("DrmDisplay[%s] power mode: %s", mDeviceName.c_str(), HWC2::to_string(pm).c_str());
    return HWC2_ERROR_NONE;
}

int DrmDisplay::freezeOuput(bool freeze)
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mCompositor->freeze(freeze);
}

void DrmDisplay::setForceClientCompositionOnFreezed(bool enable)
{
    mCompositor->setForceClientCompositionOnFreezed(enable);
}

int DrmDisplay::setEnhanceDemo(bool enable)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mDemoMode = enable;
        mDemoDirty = true;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

int DrmDisplay::setColorEnhance(ColorEnhance& enhance)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mColorEnhance = enhance;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

int DrmDisplay::setGammaLut(drm_color_lut* lut, int size)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mGammaLutSize = size;
        mGammaLut.reset(new drm_color_lut[size]);
        memcpy(mGammaLut.get(), lut, sizeof(drm_color_lut) * size);
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

int DrmDisplay::setWritebackReq(DrmWriteback::Request* wb)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mWritebackRequest = wb;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

int DrmDisplay::setPostprocess(bool enabled)
{
    return mCompositor->setPostprocess(enabled);
}

int DrmDisplay::setSmartBacklight(bool enable)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mSmartBacklight = enable;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

int DrmDisplay::setSmartBacklightDemo(bool enable)
{
    EventListener* handler = nullptr;
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mSmartBackligntDemoMode = enable;
        mSmartBackligntDemoDirty = true;
        handler = mDisplayEventListener.lock().get();
    }

    if (handler)
        handler->onRefresh();

    return 0;
}

void DrmDisplay::dump(std::string &out)
{
    std::lock_guard<std::mutex> lock(mMutex);

    std::string compositorInfo;
    mCompositor->dump(compositorInfo);

    // DrmPipeline info
    out += StringPrintf("\tDRM Pipeline: ID=%d\n", mDisplayPipeline->getId());
    out += StringPrintf("\tDevice name : %s\n", mDeviceName.c_str());
    out += StringPrintf("\tPower mode  : %s\n", HWC2::to_string(mPowerMode).c_str());
    out += StringPrintf("\tVsync state : %s\n", mVsyncEnabled.load() ? "Enable" : "Disable");
    out += StringPrintf("\tOutput state: %dx%d %d Hz\n", mCurrentState.xres, mCurrentState.yres,
            mCurrentState.refreshRate);

    out += StringPrintf("\tSupported configs:\n");
    for (const auto& config : mSupportedConfigs)
        out += StringPrintf("\t  %d %s\n", config.first, config.second.toString().c_str());

    out += StringPrintf("\tMargin: l:%d r:%d t:%d b:%d\n", mCurrentState.margin[0],
                        mCurrentState.margin[1], mCurrentState.margin[2], mCurrentState.margin[3]);
    out += StringPrintf("\tAndroid Color Transform [%d]:\n", mColorTransform);
    if (mColorTransform != HAL_COLOR_TRANSFORM_IDENTITY)
        out += ::sunxi::toString(mAndroidColorMatrix);
    out += StringPrintf("\tWhite Point: R:%d G:%d B:%d\n", mWhitePoint.r, mWhitePoint.g, mWhitePoint.b);
        out += ::sunxi::toString(mColorMatrix);
    out += std::string("   Compositor:\n") + compositorInfo;
}

} // namespace sunxi

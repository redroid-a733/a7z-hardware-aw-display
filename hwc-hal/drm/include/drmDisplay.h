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

#ifndef _SUNXI_DRM_DISPLAY_H_
#define _SUNXI_DRM_DISPLAY_H_

#include <hardware/hwcomposer2.h>
#include <memory>
#include <string>

#include "Device.h"
#include "drmPipeline.h"
#include "drmVsyncThread.h"
#include "drmWriteback.h"

namespace sunxi {

class Compositor;

class DrmDisplay : public DeviceBase, drmVsyncThread::EventHandler
{
public:
    DrmDisplay(std::string name, std::shared_ptr<DrmPipeline>& pipe, const Config& config);
   ~DrmDisplay();

    // DeviceBase impl
    const char* name() override;
    const Config& getDefaultConfig() override;
    int getDisplayConfigurations(std::vector<DisplayConfig>* out) override;
    int getRefreshRate() override;
    int getActiveConfig() override;
    void prepare(CompositionContext* ctx) override;
    void commit(CompositionContext* ctx) override;
    int32_t setPowerMode(int32_t mode) override;
    void setEventListener(std::weak_ptr<EventListener> listener) override;
    void setVsyncEnabled(bool enabled) override;
    void setAsPrimary(bool isPrimary) override { mIsPrimary = isPrimary; }
    void skipFrameEnable(bool enabled) override;
    void setColorTransform(const float* matrix, int32_t hint) override;
    void dump(std::string& out) override;

    void setOutput(int xres, int yres, int refreshrate);
    void setActive(bool active);
    void onVsync(DisplayToken token, int64_t timestamp) override;

    bool supportExplicitFence() const { return true; }
    const DrmPipeline& pipeline() const { return *(mDisplayPipeline.get()); }

    void setCompositionStrategy(int strategy);

    void setValidOutput(bool active) override { mValidOutput = active; }
    bool getValidOutput() const override { return mValidOutput; }

    void setPipeline(std::shared_ptr<DrmPipeline>& pipeline);

    int freezeOuput(bool freeze);
    void setForceClientCompositionOnFreezed(bool enable);

    HWC2::Error setActiveConfig(int32_t config) override;
    HWC2::Error setActiveConfigWithConstraints(int32_t config, bool seamless,
            int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out) override;
    int setMode(std::unique_ptr<DrmMode>& mode);
    int setEnhanceDemo(bool enable);
    int setColorEnhance(ColorEnhance& enhance);
    int setGammaLut(drm_color_lut* lut, int size);
    int setWritebackReq(DrmWriteback::Request* wb);
    int setPostprocess(bool enabled);
    int setWhitePoint(hwc_color_t whitepoint);
    int setSmartBacklight(bool enabled);
    int setSmartBacklightDemo(bool enable);
    int setMargin(int l, int r, int t, int b);
    int getMargin(int *l, int *r, int *t, int *b);
    int setPixelFormat(int32_t pixelFormat);
    int setDynamicRange(int32_t dynamicRange);

    // support VRR in aidl composer3 v2 interface
    int getLegacyDisplayConfigs(std::vector<Config>* out) override;
    int getCurrentDisplayConfiguration(DisplayConfig* out) override;

private:
    void latchOutputState();
    void setVsyncEnabledInternal(bool enabled);
    void requestRefreshLocked();
    void commitInternal(CompositionContext* ctx);
    void initColorMatrixToIdentity();
    void updateColorMatrix();
    bool whitepointTransform() const;

    void initDisplayConfigs();

private:
    std::shared_ptr<DrmPipeline> mDisplayPipeline;
    std::unique_ptr<DrmPipeline::AtomicCommitArgs> mCommitedState;
    std::unique_ptr<DrmPipeline::AtomicCommitArgs> mPreparedState;
    /*
     * We use the mDeferredState to hold a reference to the atomic commit state
     * which before the mCommitedState:
     *      vsync-2     |     vsync-1      |  vsync(current)
     *  mDeferredState  |  mCommitedState  |  mPreparedState
     */
    std::unique_ptr<DrmPipeline::AtomicCommitArgs> mDeferredState;

    std::string mDeviceName;
    std::mutex mMutex;
    Config mDefaultConfig;
    /*
     * DrmDisplay setup with mActiveConfig = 0,
     * Correspond to the default outpu mode.
     */
    int32_t mActiveConfig = 0;
    std::map<int32_t, DrmMode> mSupportedConfigs;

    std::weak_ptr<EventListener> mDisplayEventListener;
    std::atomic<bool> mVsyncEnabled;
    std::shared_ptr<drmVsyncThread> mVsyncThread;

    bool mIsPrimary{false};
    bool mValidOutput{false};
    hwc2_power_mode_t mPowerMode;

    struct OutputState {
        std::shared_ptr<DrmPipeline> pipeline;
        int xres {1};
        int yres {1};
        int refreshRate {60};
        int margin[4];

        // new mode request
        std::unique_ptr<DrmMode> requestMode;
        bool seamless = false;
        OutputState& operator=(OutputState& rhs);
    };
    OutputState mCurrentState;
    OutputState mActivedState;

    // Compositor for mapping layer to drm planes.
    std::unique_ptr<Compositor> mCompositor;

    // color transform which will be applied after composition.
    android_color_transform_t mColorTransform;
    /*
     * mAndroidColorMatrix: colorMatrix from android framework
     * mColorMatrix: the final colorMatrix set to hardware
     *               mColorMatrix = mAndroidColorMatrix * mWhitePointAdjustMatrix
     */
    ColorMatrix mAndroidColorMatrix;
    bool mColorTransformDirty{false};
    float mColorMatrix[16];
    hwc_color_t mWhitePoint{255, 255, 255, 255};
    std::optional<ColorEnhance> mColorEnhance;
    std::optional<uint32_t> mSmartBacklight;

    bool mDemoMode;
    bool mDemoDirty;
    bool mSmartBackligntDemoMode;
    bool mSmartBackligntDemoDirty;

    int mGammaLutSize;
    std::unique_ptr<drm_color_lut> mGammaLut;

    // writeback request
    std::optional<DrmWriteback::Request*> mWritebackRequest;

    std::optional<int32_t> mPixelFormat;
    std::optional<int32_t> mDynamicRange;
};

} // namespace sunxi

#endif

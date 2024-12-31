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

#ifndef _SUNXI_FAKE_DISPLAY_H_
#define _SUNXI_FAKE_DISPLAY_H_

#include <hardware/hwcomposer2.h>
#include <memory>
#include <string>

#include "Device.h"

namespace sunxi {

class Compositor;

class FakeDisplay : public DeviceBase
{
public:
    FakeDisplay(std::string name, const Config& config);
   ~FakeDisplay();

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

    bool supportExplicitFence() const { return true; }

    void setValidOutput(bool active) override { mValidOutput = active; }
    bool getValidOutput() const override { return mValidOutput; }

    HWC2::Error setActiveConfig(int32_t config) override;
    HWC2::Error setActiveConfigWithConstraints(int32_t config, bool seamless,
            int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out) override;

    // support VRR in aidl composer3 v2 interface
    int getLegacyDisplayConfigs(std::vector<Config>* out) override;
    int getCurrentDisplayConfiguration(DisplayConfig* out) override;

private:
    void requestRefreshLocked();

private:
    std::string mDeviceName;
    std::mutex mMutex;
    Config mDefaultConfig;
    /*
     * FakeDisplay setup with mActiveConfig = 0,
     * Correspond to the default outpu mode.
     */
    int32_t mActiveConfig = 0;

    std::weak_ptr<EventListener> mDisplayEventListener;

    bool mIsPrimary{false};
    bool mValidOutput{false};
    hwc2_power_mode_t mPowerMode;

    struct OutputState {
        int xres {1};
        int yres {1};
        int refreshRate {60};

        OutputState& operator=(OutputState& rhs);
    };
    OutputState mCurrentState;
};

} // namespace sunxi

#endif

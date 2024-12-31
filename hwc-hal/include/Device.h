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

#ifndef ANDROID_HWC_DEVICE_H_
#define ANDROID_HWC_DEVICE_H_

#include <hardware/hwcomposer2.h>
#include <memory>
#include <string>
#include <vector>

namespace sunxi {

struct CompositionContext;
struct DisplayConfig;

class DeviceBase {
public:
    class EventListener {
    public:
        virtual ~EventListener() = default;
        virtual void onVsync(int64_t timestamp) = 0;
        virtual void onRefresh() = 0;
    };

    struct Config {
        std::string name;
        int configId;
        int width;
        int height;
        int dpix;
        int dpiy;
        int configGroup;
        int vsyncPeriodNanos;
        /* refreshRate in Hz */
        int refreshRate;
        int maxLuminance;
        int isSupportHdr;
    };

    virtual ~DeviceBase() = default;

    virtual const char* name() = 0;
    virtual const Config& getDefaultConfig() = 0;
    virtual int getRefreshRate() = 0;
    virtual int getActiveConfig() = 0;

    virtual void prepare(CompositionContext *ctx) = 0;
    virtual void commit(CompositionContext *ctx)  = 0;

    virtual bool supportExplicitFence() const = 0;

    virtual int32_t setPowerMode(int32_t mode) = 0;
    virtual void setEventListener(std::weak_ptr<EventListener> listener) = 0;
    virtual void setVsyncEnabled(bool enabled) = 0;
    virtual void setAsPrimary(bool isPrimary) = 0;
    virtual void skipFrameEnable(bool enabled) = 0;
    virtual void setColorTransform(const float *matrix, int32_t hint) = 0;
    virtual HWC2::Error setActiveConfig(int32_t config) = 0;
    virtual HWC2::Error setActiveConfigWithConstraints(int32_t config, bool seamless,
            int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out) = 0;
    virtual void dump(std::string& out);

    /* When the device is in the valid state,
     * it means that it will be used as a valid output device.
     * During the process of exchanging display device,
     * we cannot power it off to avoid black screen flickering.
     */
    virtual void setValidOutput(bool active) = 0;
    virtual bool getValidOutput() const = 0;

    virtual int getDisplayConfigurations(std::vector<DisplayConfig>* out);
    virtual int getLegacyDisplayConfigs(std::vector<Config>* out) = 0;
    virtual int getCurrentDisplayConfiguration(DisplayConfig* out) = 0;
};

} // namespace sunxi

#endif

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

#include "Debug.h"
#include "Display.h"
#include "fakeDisplay.h"

#include <sys/syscall.h>

using android::base::StringPrintf;

namespace sunxi {

FakeDisplay::FakeDisplay(std::string name, const Config& config)
    : mDeviceName(name),
      mDefaultConfig(config),
      mDisplayEventListener(),
      mPowerMode(HWC2_POWER_MODE_OFF)
{
}

FakeDisplay::~FakeDisplay()
{
}

const char *FakeDisplay::name()
{
    return mDeviceName.c_str();
}

const DeviceBase::Config &FakeDisplay::getDefaultConfig()
{
    return mDefaultConfig;
}

int FakeDisplay::getDisplayConfigurations(std::vector<DisplayConfig>* out)
{
    if (out == nullptr)
        return -EINVAL;

    out->clear();

    DisplayConfig config;
    config.mId = 0;
    config.mWidth = mDefaultConfig.width;
    config.mHeight = mDefaultConfig.height;
    config.mDpiX = mDefaultConfig.dpix / 1000.0f;
    config.mDpiY = mDefaultConfig.dpiy / 1000.0f;
    config.mConfigGroup = 0;
    config.mVsyncPeriodNanos = 1000000000ULL / mDefaultConfig.refreshRate;
    out->emplace_back(config);
    DisplayConfig::addConfigGroups(out);

    return 0;
}

int FakeDisplay::getLegacyDisplayConfigs(std::vector<DeviceBase::Config>* out)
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

int FakeDisplay::getRefreshRate()
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mCurrentState.refreshRate;
}

int FakeDisplay::getActiveConfig()
{
    std::lock_guard<std::mutex> lock(mMutex);
    return mActiveConfig;
}

int FakeDisplay::getCurrentDisplayConfiguration(DisplayConfig* out)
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

void FakeDisplay::prepare(CompositionContext *ctx)
{
}

void FakeDisplay::commit(CompositionContext *ctx)
{
}

void FakeDisplay::setEventListener(std::weak_ptr<EventListener> listener)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mDisplayEventListener = listener;
}

void FakeDisplay::setVsyncEnabled(bool enabled)
{
}

void FakeDisplay::skipFrameEnable(bool enabled)
{
}

void FakeDisplay::setColorTransform(const float *matrix, int32_t hint)
{
}

void FakeDisplay::setOutput(int xres, int yres, int refreshrate)
{
    std::lock_guard<std::mutex> lock(mMutex);
    mCurrentState.xres = xres;
    mCurrentState.yres = yres;
    mCurrentState.refreshRate = refreshrate;
    requestRefreshLocked();
}

HWC2::Error FakeDisplay::setActiveConfig(int32_t config)
{
    return HWC2::Error::None;
}

HWC2::Error FakeDisplay::setActiveConfigWithConstraints(int32_t config, bool seamless,
        int64_t desiredTimeNanos, hwc_vsync_period_change_timeline_t& out)
{
    return HWC2::Error::None;
}

void FakeDisplay::requestRefreshLocked()
{
    EventListener *handler = mDisplayEventListener.lock().get();
    if (handler) {
        handler->onRefresh();
    }
}

int32_t FakeDisplay::setPowerMode(int32_t mode)
{
    hwc2_power_mode_t pm = static_cast<hwc2_power_mode_t>(mode);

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
    DLOGI("FakeDisplay[%s] power mode: %s", mDeviceName.c_str(), HWC2::to_string(pm).c_str());
    return HWC2_ERROR_NONE;
}

void FakeDisplay::dump(std::string &out)
{
    std::lock_guard<std::mutex> lock(mMutex);

    out += StringPrintf("\tDevice name : %s\n", mDeviceName.c_str());
    out += StringPrintf("\tPower mode  : %s\n", HWC2::to_string(mPowerMode).c_str());
    out += StringPrintf("\tOutput state: %dx%d %d Hz\n", mCurrentState.xres, mCurrentState.yres,
                        mCurrentState.refreshRate);
}

} // namespace sunxi

/*
 * Copyright 2022 Allwinnertech
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <cutils/properties.h>
#include <json/json.h>
#include <fstream>
#include <functional>
#include <streambuf>
#include <string>
#include <thread>
#include <android/binder_manager.h>
#include "DramDfsService.h"
#include "draminfo.h"
#include "Debug.h"
#include "utils.h"

#ifdef HWC_DRAM_DFS_SUPPORTED
#include <aidl/com/softwinner/dramdfs/IDramDfsService.h>
using IDramDfsService = aidl::com::softwinner::dramdfs::IDramDfsService;
#else
class IDramDfsService {};
#endif

#define DISPLAY_BANDWIDTH_DEBUG_PROPERTY "persist.vendor.display.policy.MaxBandwidthPerFrame"

ANDROID_SINGLETON_STATIC_INSTANCE(DramDfsService);

class DramdfsImpl {
public:
    DramdfsImpl();
   ~DramdfsImpl();

    bool available();
    int getDeAvailableBandwidth(bool primary = true);
    void updateDeBandwidthRequirement(int bandwidth, int* ret);

private:
    void checkServiceLocked();
    std::mutex mLock;
    std::shared_ptr<IDramDfsService> mDramDfsService;
    int mAvailableBandwidth; // max available bandwidth from DramDfsService
    int mDebugMaxBandwidth;  // max bandwidth from debug property
};

DramdfsImpl::DramdfsImpl() : mAvailableBandwidth(0)
{
    int maxBandwidthDebug = property_get_int32(DISPLAY_BANDWIDTH_DEBUG_PROPERTY, 0);
    if (maxBandwidthDebug > 0)
        mDebugMaxBandwidth = maxBandwidthDebug;
    else {
        mDebugMaxBandwidth = 0;
    }
    DLOGI("used debug maxBandwidth: %d Bytes per frame", maxBandwidthDebug);
}

DramdfsImpl::~DramdfsImpl() {}

void DramdfsImpl::checkServiceLocked()
{
#ifdef HWC_DRAM_DFS_SUPPORTED
    static int serviceGetError__ = 0;

    if (!mDramDfsService) {
        if (serviceGetError__ > 5) {
            /*
             * DramDfsService may be unavailable on
             * system bootup stage, And serviceGetError__ will reach
             * the max retry threshold.
             * So, recheck this file node after 120 seconds.
             */
            static std::once_flag deferredCheckFlag;
            auto recheckfun = [&]() {
                std::this_thread::sleep_for(std::chrono::seconds(120));
                serviceGetError__ = 0;
                DLOGI("reset serviceGetError__, and try to update DramDfsService again");
            };
            std::call_once(deferredCheckFlag, [&]() {
                std::thread t(recheckfun);
                t.detach();
                DLOGW("get DramDfsServic error, recheck after 120 seconds!");
            });

            // just return, if we had reach the max error count.
            return;
        }
    } else {
        return;
    }

    AIBinder* binder =
            AServiceManager_checkService("com.softwinner.dramdfs.IDramDfsService/default");
    if (binder) {
        mDramDfsService = aidl::com::softwinner::dramdfs::IDramDfsService::fromBinder(
                ::ndk::SpAIBinder(binder));
    } else
        serviceGetError__++;

    DLOGI("get IDramDfsService: %s", mDramDfsService ? "success" : "failed");
#endif
}

int DramdfsImpl::getDeAvailableBandwidth(bool /*primary*/)
{
    std::unique_lock<std::mutex> lock(mLock);

    checkServiceLocked();

#ifdef HWC_DRAM_DFS_SUPPORTED
    if (mDramDfsService && mAvailableBandwidth <= 0) {
        mDramDfsService->getDeAvailableBandwidth(&mAvailableBandwidth);
    }
#endif

    if (mDebugMaxBandwidth > 0)
        return mDebugMaxBandwidth;

    // default max available bandwidth limita to 1 GB/s
    const static int defaultMax_ = (1024 * 1024 * 1024) / 60;

    return mAvailableBandwidth > 0 ? mAvailableBandwidth : defaultMax_;
}

void DramdfsImpl::updateDeBandwidthRequirement(int bandwidth, int* ret)
{
    std::unique_lock<std::mutex> lock(mLock);

    checkServiceLocked();

#ifdef HWC_DRAM_DFS_SUPPORTED
    if (mDramDfsService) {
        mDramDfsService->updateDeBandwidthRequirement(bandwidth, ret);
    }
#endif
}

bool DramdfsImpl::available()
{
    std::unique_lock<std::mutex> lock(mLock);
    checkServiceLocked();
    return mDramDfsService != nullptr;
}

DramDfsService::DramDfsService()
    : android::Singleton<DramDfsService>(),
      mDramDfs(new DramdfsImpl())
{

}

DramDfsService::~DramDfsService()
{

}

bool DramDfsService::isAvailable()
{
    return mDramDfs->available();
}

void DramDfsService::setBoostMode(int mode)
{
    DTRACE_FUNC();
    std::unique_lock<std::mutex> lock(mLock);
    int ret = 0;
    const float lowPowerRatio = 0.1f;
    const float fps = 60.0f;

    DLOGD_IF(kTagPerf, " ---> request mode %d BW %d", mode,
            mode == PERFORMANCE_MODE ? (int)(mAvailableBandwidth / fps)
                                     : (int)(mAvailableBandwidth * lowPowerRatio / fps));

    switch (mode) {
        case PERFORMANCE_MODE:
            mDramDfs->updateDeBandwidthRequirement(mAvailableBandwidth / fps, &ret);
            break;
        case LOW_POWER_MODE:
            mDramDfs->updateDeBandwidthRequirement(mAvailableBandwidth * lowPowerRatio / fps, &ret);
            break;
        default:
            break;
    }
}

void DramDfsService::setExternalDisplayActive(bool active)
{
    std::unique_lock<std::mutex> lock(mLock);
    mExternalDisplayActive = active;
}

int DramDfsService::getDeAvailableBandwidth(bool /*primary*/)
{
    DTRACE_FUNC();
    const float dualDisplayRatio = 0.666f;

    int bandwidth = mDramDfs->getDeAvailableBandwidth();
    if (mExternalDisplayActive)
        bandwidth *= dualDisplayRatio;

    return bandwidth;
}

int DramDfsService::updateRequirement(int bandwidth, bool primary)
{
    DTRACE_FUNC();
    int ret = -1;
    std::unique_lock<std::mutex> lock(mLock);
    if (!primary) {
        mLastExternalDisplayBandwidth = bandwidth;
        return 0;
    }
    if (mExternalDisplayActive)
        bandwidth += mLastExternalDisplayBandwidth;

    mDramDfs->updateDeBandwidthRequirement(bandwidth, &ret);
    DLOGD_IF(kTagPerf, " ---> request BW %d, ret=%d", bandwidth, ret);
    return ret;
}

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


#ifndef _performance_boost_controler_h_
#define _performance_boost_controler_h_

#include <utils/Singleton.h>
#include <mutex>
#include <sys/fcntl.h>
#include "uniquefd.h"

struct FreqBandwidthMap {
    /*
     * bandwidthThresholds[0] - When the bandwidth is higher than this value, boost to the current frequency
     * bandwidthThresholds[1] - When the bandwidth falls below this value, reduce to the next frequency
     */
    int bandwidthThresholds[2];
    int frequency;
};

struct sunxi_nsi_data {
    __u32 id;
    __u32 val;
};

enum NSI_IOCTL_CMD {
    IOCTL_UNKNOWN = 0x100,
    NSI_SET_LIMIT,
    NSI_UNSET_LIMIT,
    NSI_SET_MASTER_LIMIT,
    NSI_UNSET_MASTER_LIMIT,
};

class PerformanceBoostControler: public android::Singleton<PerformanceBoostControler>
{
    friend class android::Singleton<PerformanceBoostControler>;
    PerformanceBoostControler();
    ~PerformanceBoostControler();

public:
    std::string searchAvailableConfigFile();
    int loadBandwidthConfig(const char* cfg = nullptr);
    void setFreqTable(FreqBandwidthMap* tab, int size);
    void onFrameTimeout(bool freezed);
    int update(int bandwidth);
    int dump() const;

    enum {
        PERFORMANCE_MODE = 1,
        LOW_POWER_MODE = 2,
    };

    void setBoostMode(int mode);

private:
    int updateInternal(int bandwidth, bool rude = false);
    int updateSystemFreq(int freq);
    int findMatchBandwidthMap(int bandwidth);
    int updateNsiBandwidthControl(int deBandWidthPerFrame);

    static const int FrequencyTableMax = 32;
    static const int DeferReduceFreqPeriod = 3;

    int mBoostEnable{0};

    std::mutex mLock;
    int mPerformanceMode{PERFORMANCE_MODE};

    int mMaxFreq{-1};
    int mMinFreq{-1};

    int mLastBandwidth;
    int mCurrentFreq;
    int mFrequencyTableSize;
    int mTableIndex;
    sunxi::uniquefd mNsiHandle;
    FreqBandwidthMap mFrequencyTable[FrequencyTableMax];

    int mBandwidthFallbackCount = 0;
};

#endif

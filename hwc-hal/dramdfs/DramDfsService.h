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


#ifndef _dram_dfs_service_h_
#define _dram_dfs_service_h_

#include <utils/Singleton.h>
#include <mutex>

class DramdfsImpl;

class DramDfsService: public android::Singleton<DramDfsService>
{
    friend class android::Singleton<DramDfsService>;
    DramDfsService();
    ~DramDfsService();

public:
    void setExternalDisplayActive(bool active);
    int updateRequirement(int bandwidth, bool primary);
    int getDeAvailableBandwidth(bool primary);
    bool isAvailable();

    enum {
        PERFORMANCE_MODE = 1,
        LOW_POWER_MODE = 2,
    };
    void setBoostMode(int mode);

private:
    std::mutex mLock;
    int mLastExternalDisplayBandwidth = 0;
    bool mExternalDisplayActive = false;
    int mAvailableBandwidth = 0;
    std::shared_ptr<DramdfsImpl> mDramDfs;
};

#endif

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
#include "PerformanceBoostControler.h"
#include "draminfo.h"
#include "Debug.h"
#include "utils.h"

ANDROID_SINGLETON_STATIC_INSTANCE(PerformanceBoostControler);

PerformanceBoostControler::PerformanceBoostControler()
    : android::Singleton<PerformanceBoostControler>(),
      mCurrentFreq(0),
      mFrequencyTableSize(0),
      mTableIndex(0),
      mNsiHandle(-1)
{
    mBoostEnable = property_get_bool("persist.vendor.power.devfs.enabled", 0);
    int fd = open("/dev/nsi", O_RDWR);
    if (fd < 0) {
        DLOGE("open nsi device failed, %s", strerror(errno));
    } else {
        mNsiHandle = sunxi::uniquefd(fd);
    }
    DLOGD(" ---> Performance boost enable [%d]", mBoostEnable);
}

PerformanceBoostControler::~PerformanceBoostControler()
{

}

int PerformanceBoostControler::updateNsiBandwidthControl(int deBandWidthPerFrame)
{
    int ret = 0;
    struct sunxi_nsi_data nsiData;
    sunxi::draminfo* info = sunxi::draminfo::getInstance();
    const int dramEffectiveBandwidth = info->effectiveBandwidth();
    nsiData.val = (dramEffectiveBandwidth - deBandWidthPerFrame * 60 / 1024 / 1024) / 2;
    nsiData.id = 2;
    if (mNsiHandle.get() == -1) {
        int fd = open("/dev/nsi", O_RDWR);
        if (fd < 0) {
            DLOGD_IF(kTagPerf, "open nsi device failed, %s", strerror(errno));
        } else {
            mNsiHandle = sunxi::uniquefd(fd);
        }
    }
    ret = ioctl(mNsiHandle.get(), NSI_SET_MASTER_LIMIT, &nsiData);
    if (ret < 0) {
        DLOGD_IF(kTagPerf, "set nsi cpu bandwidth limit to %d fail ret = %d", nsiData.val, ret);
    } else {
        DLOGD_IF(kTagPerf, "DE bandwidth %d Mb/s, set nsi cpu bandwidth limit to %d",
                deBandWidthPerFrame * 60 / 1024 / 1024, nsiData.val);
    }
    return ret;
}


void PerformanceBoostControler::setFreqTable(FreqBandwidthMap* tab, int size)
{
    memcpy(mFrequencyTable, tab, sizeof(FreqBandwidthMap)*size);
    mFrequencyTableSize = size;
}

static void updateMiniFrequency(int freq)
{
    static int minFrequencyWriteError__ = 0;
    if (minFrequencyWriteError__ > 5 && !Debug::get().enable(kTagPerf)) {
        /*
         * devfreq/sunxi-dmcfreq/min_freq may be unavailable on
         * system bootup stage, And minFrequencyWriteError__ will reach
         * the max retry threshold.
         * So, recheck this file node after 120 seconds.
         */
        static std::once_flag deferredCheckFlag;
        auto recheckfun = [&](){
            std::this_thread::sleep_for(std::chrono::seconds(120));
            minFrequencyWriteError__ = 0;
            DLOGI("reset minFrequencyWriteError__, and try to update min_freq");
        };
        std::call_once(deferredCheckFlag, [&](){
                    std::thread t(recheckfun);
                    t.detach();
                    DLOGW("update dmcfreq error timeout, recheck after 120 seconds!");
                });
        return;
    }

    if (writeIntToFile("/sys/class/devfreq/sunxi-dmcfreq/min_freq", freq) != 0)
        minFrequencyWriteError__++;
}

int PerformanceBoostControler::updateSystemFreq(int freq)
{
    if (mBoostEnable == 0)
        return 0;

    DLOGD_IF(kTagPerf, " ---> BW %d frequency %d", mLastBandwidth, freq);
    updateMiniFrequency(freq);
    return 0;
}


int PerformanceBoostControler::dump() const
{
    DLOGD_IF(kTagPerf, " ---> index=%d freq=%d", mTableIndex, mCurrentFreq);
    return 0;
}

int PerformanceBoostControler::findMatchBandwidthMap(int bandwidth)
{
    int i;
    int matchIndex = 0;

    for (i = 0; i < mFrequencyTableSize; i++) {
        if (mFrequencyTable[i].bandwidthThresholds[0] <= bandwidth) {
            matchIndex = i;
            break;
        }
    }

    if (i == mFrequencyTableSize)
        matchIndex = mFrequencyTableSize - 1;

    return matchIndex;
}

void PerformanceBoostControler::setBoostMode(int mode)
{
    std::unique_lock<std::mutex> lock(mLock);

    switch (mode) {
        case PERFORMANCE_MODE:
            mTableIndex = 0;
            mCurrentFreq = (mMaxFreq != -1) ? mMaxFreq : mFrequencyTable[mTableIndex].frequency;
            updateSystemFreq(mCurrentFreq);
            mPerformanceMode = PERFORMANCE_MODE;
            break;
        case LOW_POWER_MODE:
            mTableIndex = mFrequencyTableSize - 1;
            mCurrentFreq = (mMinFreq != -1) ? mMinFreq : mFrequencyTable[mTableIndex].frequency;
            updateSystemFreq(mCurrentFreq);
            mPerformanceMode = LOW_POWER_MODE;
            break;
        default:
            break;
    }
}

void PerformanceBoostControler::onFrameTimeout(bool freezed)
{
    if (freezed) {
        std::unique_lock<std::mutex> lock(mLock);
        if (mPerformanceMode != LOW_POWER_MODE) {
            updateInternal(mLastBandwidth, true);
            DLOGD_IF(kTagPerf, " ---> onFrameTimeout freezed=%d mLastBandwidth=%d", freezed, mLastBandwidth);
        }
    }

}

int PerformanceBoostControler::update(int bandwidth)
{
    int ret = 0;
    std::unique_lock<std::mutex> lock(mLock);

    if (mPerformanceMode != LOW_POWER_MODE)
        ret = updateInternal(bandwidth, false);
#if defined(_board_saturn_)
    if (mLastBandwidth != bandwidth)
        updateNsiBandwidthControl(bandwidth);
#endif
    mLastBandwidth = bandwidth;
    return ret;
}

int PerformanceBoostControler::updateInternal(int bandwidth, bool rude)
{
    if (mFrequencyTableSize == 0)
        return -1;

    // On the first call, set to the maximum frequency
    if (mCurrentFreq == 0) {
        mTableIndex = 0;
        mCurrentFreq = mFrequencyTable[0].frequency;
        updateSystemFreq(mCurrentFreq);
        return 0;
    }

    int matchIndex = findMatchBandwidthMap(bandwidth);
    DLOGD_IF(kTagPerf, "matchIndex=%d", matchIndex);

    if (matchIndex < mTableIndex) {
        // boost frequency !!!
        mTableIndex = matchIndex;
        mCurrentFreq = mFrequencyTable[matchIndex].frequency;
        updateSystemFreq(mCurrentFreq);
        mBandwidthFallbackCount = 0;
    } else if (matchIndex > mTableIndex) {

        if (rude) {
            // fall into target freq immediately on rude mode!
            mTableIndex = matchIndex;
            mCurrentFreq = mFrequencyTable[matchIndex].frequency;
            updateSystemFreq(mCurrentFreq);
            mBandwidthFallbackCount = 0;
            return 0;
        }

        if (bandwidth < mFrequencyTable[mTableIndex].bandwidthThresholds[1])
            mBandwidthFallbackCount++;
        else
            mBandwidthFallbackCount = 0;

        if (mBandwidthFallbackCount >= DeferReduceFreqPeriod) {
            mBandwidthFallbackCount = 0;
            if (mTableIndex == mFrequencyTableSize - 1)
                return 0;

            mTableIndex += 1;
            mCurrentFreq = mFrequencyTable[mTableIndex].frequency;
            updateSystemFreq(mCurrentFreq);
        }
    }

    return 0;
}

#define PARSE_INT(_obj, _out, _tag, _def) \
{ \
    Json::Value& item = _obj[#_tag]; \
    if (item.isInt()) { \
        _out = item.asInt(); \
    } else { \
        _out = _def; \
    } \
}

int PerformanceBoostControler::loadBandwidthConfig(const char* cfg)
{
    std::string fname = (cfg == nullptr) ? searchAvailableConfigFile() : std::string(cfg);
    std::ifstream t(fname.c_str());
    std::string str((std::istreambuf_iterator<char>(t)),
            std::istreambuf_iterator<char>());

    Json::CharReaderBuilder readerBuilder;
    std::unique_ptr<Json::CharReader> const jsonReader(readerBuilder.newCharReader());
    Json::Value value;
    JSONCPP_STRING errs;
    bool ret;

    ret = jsonReader->parse(str.c_str(), str.c_str()+str.length(), &value, &errs);
    if (!ret || !errs.empty()) {
        if (!value.isObject()) {
            DLOGE("parse json '%s' return error", fname.c_str());
        }
        DLOGI("Message: %s", errs.c_str());
    }

    Json::Value freqtab = value["BandwidthFrequencyTable"];
    if (freqtab.isArray()) {
        DLOGI("find BandwidthFrequencyTable size=%d!", freqtab.size());
        mFrequencyTableSize = freqtab.size() > FrequencyTableMax ? FrequencyTableMax : freqtab.size();
        for (int i = 0; i < mFrequencyTableSize; i++) {
            Json::Value& map = freqtab[i];

            PARSE_INT(map, mFrequencyTable[i].bandwidthThresholds[0], BoostBandwidth, 0);
            PARSE_INT(map, mFrequencyTable[i].bandwidthThresholds[1], BuckBandwidth,  0);
            PARSE_INT(map, mFrequencyTable[i].frequency,              Frequency,      0);

            DLOGI("[%d, %d] %d", mFrequencyTable[i].bandwidthThresholds[0], mFrequencyTable[i].bandwidthThresholds[1], mFrequencyTable[i].frequency);
        }
    }

    PARSE_INT(value, mMaxFreq, MaxFrequency, -1);
    PARSE_INT(value, mMinFreq, MinFrequency, -1);

    DLOGI("from '%s'", fname.c_str());
    DLOGI("mMaxFreq=%d mMinFreq=%d", mMaxFreq, mMinFreq);

    return 0;
}

std::string PerformanceBoostControler::searchAvailableConfigFile()
{
    static std::string sBandwidthConfigFilePrefix = "/vendor/etc/dispconfigs/bandwidth";
    std::array<const char*, 2> properties = {
        "ro.product.vendor.device",
        "ro.board.platform",
    };

    for (int i = 0; i < properties.size(); i++) {
        auto& property = properties[i];
        char deviceName[PROPERTY_VALUE_MAX] = {0};
        property_get(property, deviceName, nullptr);
        std::string jsonpath = sBandwidthConfigFilePrefix + "-" + std::string(deviceName) + ".json";

        if (access(jsonpath.c_str(), F_OK) == 0)
            return jsonpath;
    }

    return sBandwidthConfigFilePrefix + ".json";
}


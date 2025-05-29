/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include <cutils/properties.h>

#include "BandwidthMeter.h"
#include "CompositionEngineV2Impl.h"
#include "Debug.h"
#include "disputils.h"
#include "helper.h"
#include "LayerPlanner.h"
#include "errorcode.h"
#include "draminfo.h"
#include "WriteBackManager.h"
#include "Rect.h"
#include "DramDfsService.h"

namespace sunxi {

int CompositionEngineV2Impl::mSyncTimelineActive[CONFIG_MAX_DISPLAY_ENGINE] = {0};
// static
std::shared_ptr<CompositionEngineV2Impl> CompositionEngineV2Impl::create(int id, bool asPrimary)
{
    if (id < 0 || id >= CONFIG_MAX_DISPLAY_ENGINE) {
        DLOGE("Display Engine id(%d) not support");
        return nullptr;
    }
    std::shared_ptr<CompositionEngineV2Impl> engine(new CompositionEngineV2Impl(id, asPrimary));
    if (engine->setup() != 0) {
        DLOGE("Display Engine init error");
        return nullptr;
    }
    return engine;
}

CompositionEngineV2Impl::CompositionEngineV2Impl(int id, bool asPrimary)
  : mHardwareIndex(id),
    mAfbcBufferSupported(false),
    mIommuEnabled(true),
    mPrimary(asPrimary),
    mUseLegacyDramInfo(false)
{ }

CompositionEngineV2Impl::~CompositionEngineV2Impl()
{
    if (mSyncTimelineActive[mHardwareIndex] > 0)
        mSyncTimelineActive[mHardwareIndex]--;
    else
       DLOGI("~CompositionEngineV2Impl get incorrect mSyncTimelineActive for de%d", mHardwareIndex);
    if (mSyncTimelineActive[mHardwareIndex] == 0) {
        int error = destroySyncTimeline(mHardwareIndex);
        DLOGI("timeline%d destroy",mHardwareIndex);
        if (error != 0)
            DLOGE("destroySyncTimeline return error = %d", error);
    }
    DLOGI("CompositionEngine(%d) destroy use cnt=%d", mHardwareIndex,
          mSyncTimelineActive[mHardwareIndex]);
}

int CompositionEngineV2Impl::setup()
{
    int error = 0;
    if (mSyncTimelineActive[mHardwareIndex] == 0)
        error = createSyncTimeline(mHardwareIndex);
    DLOGI("timeline%d create",mHardwareIndex);
    if (error != 0) {
        DLOGE("createSyncTimeline return error = %d", error);
        return error;
    }
    mSyncTimelineActive[mHardwareIndex]++;
    mFrequency = ::getDeFrequency();

    mAttribute.maxBandwidth = calculateBandwidthLimitation();

    mHardwarePlanes.clear();

    std::shared_ptr<struct disp_hw_info> feature;
    error = getDeFeature(feature);
    struct disp_hw_info* info = feature.get();
    if (error == 0 && feature.get() != nullptr) {
        std::vector<struct disp_channel_linebuf_feature> linebufferInfos =
                getChannelLineBufferInfo(feature.get(), mHardwareIndex);
        for (int i = 0; i < info->disp[mHardwareIndex].chn_num; i++) {
            struct disp_channel_hw_info *chn = &info->disp[mHardwareIndex].chn[i];
            PlaneInfo hardwareInfo{static_cast<PlaneIdx>(i), 0};
            hardwareInfo.features.mask |= ePlaneFeatureAlpha;
            if (i < linebufferInfos.size()) {
                hardwareInfo.features.limit.maxRgbWidth = linebufferInfos[i].scaler_lbuffer_rgb;
                hardwareInfo.features.limit.maxYuvWidth = linebufferInfos[i].scaler_lbuffer_yuv;
                hardwareInfo.features.limit.compressedBufferStride =
                        linebufferInfos[i].scaler_lbuffer_rgb;
            } else {
                hardwareInfo.features.limit.maxRgbWidth = 2048;
                hardwareInfo.features.limit.maxYuvWidth = 2048;
                hardwareInfo.features.limit.compressedBufferStride = 2048;
            }

            if (chn->type) {
                hardwareInfo.features.mask |= ePlaneFeatureVideo;
                mAttribute.maxHybridChannelCount++;
                if (chn->cdc)
                    mAttribute.maxHdrHybridCount++;
                if (chn->fbd) {
                    mAttribute.maxAFBDHybridCount++;
                    hardwareInfo.features.mask |= ePlaneFeatureAFBD;
                }
            } else {
                mAttribute.maxRGBChannelCount++;
                if (chn->cdc)
                    mAttribute.maxHdrRGBCount++;
                if (chn->fbd) {
                    mAttribute.maxAFBDRGBCount++;
                    hardwareInfo.features.mask |= ePlaneFeatureAFBD;
                }
            }
            mHardwarePlanes.push_back(hardwareInfo);
            DLOGE("Plane %d: maxRgbWidth=%d maxYuvWidth=%d, mask=0x%" PRIx64, i,
                  hardwareInfo.features.limit.maxRgbWidth,
                  hardwareInfo.features.limit.maxYuvWidth,
                  hardwareInfo.features.mask);
        }

        mAttribute.featureMask = eHybridChannelWithAlpha;
        if (mAttribute.maxAFBDRGBCount + mAttribute.maxAFBDHybridCount > 0) {
            mAttribute.featureMask |= eAfbcBufferSupported;
            mAfbcBufferSupported = 1;
        }
        if (mAttribute.maxHdrRGBCount + mAttribute.maxHdrHybridCount > 0)
            mAttribute.featureMask |= eHdrSupported;
    } else {
        DLOGI("getDeFeature fail, fall back to static config");
        const auto& info = HardwareConfigs[mHardwareIndex];
        mAttribute.featureMask = info.featureMask;
        mAttribute.maxHybridChannelCount = info.videoChannelCount;
        mAttribute.maxRGBChannelCount = info.uiChannelCount;
        mAttribute.maxHdrHybridCount = info.videoHdrCount;
        mAttribute.maxHdrRGBCount = info.uiHdrCount;
        mAttribute.maxAFBDHybridCount = info.videoAFBDCount;
        mAttribute.maxAFBDRGBCount = info.uiAFBDCount;
        mAfbcBufferSupported = mAttribute.featureMask & eAfbcBufferSupported;
    }

    DLOGI("DE: %d v: %d vhdr: %d vafbc: %d u: %d uhdr: %d uafbc: %d feat: %d",
        mHardwareIndex, mAttribute.maxHybridChannelCount, mAttribute.maxHdrHybridCount,
        mAttribute.maxAFBDHybridCount, mAttribute.maxRGBChannelCount,
        mAttribute.maxHdrRGBCount, mAttribute.maxAFBDRGBCount, mAttribute.featureMask);
    DLOGI("Bandwidth limitation: %d Bytes per frame", mAttribute.maxBandwidth);
    return 0;
}

const CompositionEngine::Attribute& CompositionEngineV2Impl::getAttribute()
{
    if (!mUseLegacyDramInfo)
        mAttribute.maxBandwidth = calculateBandwidthLimitation();
    return mAttribute;
}

void CompositionEngineV2Impl::rearrangeChannel(
        std::vector<std::shared_ptr<ChannelConfig>>& configs) const
{
    int vAFBCchannelCnt = 0;
    int vchannelCnt = 0;
    int uAFBCchannelCnt = 0;
    int totalChannelCnt = 0;
    std::vector<std::shared_ptr<ChannelConfig>> vchannels;
    std::vector<std::shared_ptr<ChannelConfig>> remainChannels;
    std::vector<std::shared_ptr<ChannelConfig>> vafbdchannels;
    std::vector<std::shared_ptr<ChannelConfig>> uafbdchannels;
    for (auto iter = configs.begin(); iter != configs.end();) {
        if ((*iter)->VideoChannel == true &&
              (*iter)->AFBDChannel == true) {
                vafbdchannels.push_back(*iter);
                iter = configs.erase(iter);
                vAFBCchannelCnt++;
        } else if ((*iter)->VideoChannel == true) {
                vchannels.push_back(*iter);
                iter = configs.erase(iter);
                vchannelCnt++;
        } else if ((*iter)->AFBDChannel == true) {
                uafbdchannels.push_back(*iter);
                iter = configs.erase(iter);
                uAFBCchannelCnt++;
        } else {
                remainChannels.push_back(*iter);
                iter = configs.erase(iter);
        }
        totalChannelCnt++;
    }
    int skipChannelCnt = mAttribute.maxHybridChannelCount - vchannelCnt - vAFBCchannelCnt;
    DLOGD_IF(kTagStrategy, "vAFBCchannelCnt:%d vchannelCnt:%d skipChannelCnt:%d uAFBCchannelCnt:%d totalChannelCnt:%d",
                vAFBCchannelCnt, vchannelCnt, skipChannelCnt, uAFBCchannelCnt, totalChannelCnt);

    configs.insert(configs.end(), vafbdchannels.begin(), vafbdchannels.end());
    configs.insert(configs.end(), vchannels.begin(), vchannels.end());
    configs.insert(configs.end(), remainChannels.begin(), remainChannels.begin() + skipChannelCnt);
    configs.insert(configs.end(), uafbdchannels.begin(), uafbdchannels.end());
    configs.insert(configs.end(), remainChannels.begin() + skipChannelCnt , remainChannels.end());
    size_t hardwareIndex = 0;
    std::for_each(configs.begin(), configs.end(),
            [&hardwareIndex](const auto& config) {
            config->Index = hardwareIndex;
            hardwareIndex++;
            });
}

int CompositionEngineV2Impl::setColorMatrix(const float *matrix)
{
    long long kMatrix[12];
    if (matrix == nullptr) {
        DLOGE("invalid argument, matrix is nullptr");
        return -1;
    }

    /* 1. transpose
     * 2. * 0x1000000000000 for driver
     */
    kMatrix[0] = matrix[0]   * 0x1000000000000;
    kMatrix[1] = matrix[4]   * 0x1000000000000;
    kMatrix[2] = matrix[8]   * 0x1000000000000;
    kMatrix[3] = matrix[12]  * 0x1000000000000;
    kMatrix[4] = matrix[1]   * 0x1000000000000;
    kMatrix[5] = matrix[5]   * 0x1000000000000;
    kMatrix[6] = matrix[9]   * 0x1000000000000;
    kMatrix[7] = matrix[13]  * 0x1000000000000;
    kMatrix[8] = matrix[2]   * 0x1000000000000;
    kMatrix[9] = matrix[6]   * 0x1000000000000;
    kMatrix[10] = matrix[10] * 0x1000000000000;
    kMatrix[11] = matrix[14] * 0x1000000000000;

    return::setcolorMatrix(mHardwareIndex, kMatrix);
}

int CompositionEngineV2Impl::createSyncpt(syncinfo *info)
{
    if (info == nullptr) {
        DLOGE("invalid argument, info is nullptr");
        return -1;
    }
    return ::createSyncpt(mHardwareIndex, info);
}

int CompositionEngineV2Impl::submitLayer(
        unsigned int syncnum, disp_layer_config2* configs, int configCount)
{
    DTRACE_FUNC();
    if (configs == nullptr) {
        DLOGE("invalid argument, configs is nullptr");
        return -1;
    }
#ifdef WRITE_BACK_MODE
    std::shared_ptr<WriteBackManager> manager = WriteBackManager::getWbInstance();
    if (manager != nullptr && manager->isSupportWb()) {
        if (manager->onFrameCommit(mHardwareIndex, syncnum,
                configs, configCount) == 0)
        return 0;
    }
#endif
    return ::submitLayer(mHardwareIndex, syncnum, configs, configCount);
}

int CompositionEngineV2Impl::capable(
        const ScreenTransform& transform, const std::shared_ptr<Layer>& layer)
{
    if (!layer || !layer->bufferHandle()) {
        DLOGW("nullptr layer or nullptr buffer");
        return eNullBufferHandle;
    }

    // buffer fromat filter
    if (!compositionEngineV2FormatFilter(getLayerPixelFormat(layer))) {
        return eNotSupportFormat;
    }

    // scaler check
    hwc_transform_t buf_transform = static_cast<hwc_transform_t>(layer->transform());
    hwc_rect_t sourceCrop = layer->sourceCrop();
    if (buf_transform & HAL_TRANSFORM_ROT_90) {
        // input source crop
        std::swap(sourceCrop.left,  sourceCrop.top);
        std::swap(sourceCrop.right, sourceCrop.bottom);
    }

    Rect source(sourceCrop);
    Rect window(layer->displayFrame()); // logical window size
    bool fullScreen =
        source.width() == window.width() &&
        source.width() == transform.getFramebufferSize().width() &&
        source.height() == window.height() &&
        source.height() == transform.getFramebufferSize().height();

    if (!fullScreen && !hardwareScalerCheck(getDeFrequency(), transform,
                isYuvFormat(layer), sourceCrop, layer->displayFrame())) {
        return eScaleError;
    }

    if (isAfbcBuffer(layer->bufferHandle())) {
        if (mAfbcBufferSupported) {
            Rect dst = transform.transform(Rect(layer->displayFrame()));
            bool scaled = source.width() != dst.width() ||
                          source.height() != dst.height();
            bool supported = scaled
                                 ? afbcBufferScaleCheck(mFrequency, transform,
                                                        layer->sourceCrop(),
                                                        layer->displayFrame())
                                 : true;
            if (!fullScreen && !supported) {
                return eScaleError;
            }
            if (getLayerPixelFormat(layer) == HAL_PIXEL_FORMAT_RGB_565) {
                /*
                 * RGB565 with 32x8 no split mode, can not support by DE350
                 */
                return eAfbcBuffer;
            }

            if (isPremultLayer(layer) && layer->alpha() < 1.0f) {
                /*
                 * DE blender supported 2 modes: premult alpha mode(1) and non premult alpha mode(0)
                 *   Source RGBA = (rgb, PixelAlpha), global alpha = g
                 *
                 *   0 - non premult:  out color = (1 - g * PixelAlpha) * dst + rgb * g * PixelAlpha
                 *   1 -     premult:  out color = (1 - g * PixelAlpha) * dst + rgb
                 *
                 *   When Source RGBA is premult, and the global alpha < 1.0f,
                 *   Then the blender can't not work correctly!!!
                 *
                 *   the correctly formula should be: out color = (1 - g * PixelAlpha) * dst + rgb * g
                 *
                 *   To make this work correctly, DE overlay use 'LAY_PREMUL_CTL' to unify pre-multiply data to blender,
                 *   BUT, the AFBD path DO NOT support 'LAY_PREMUL_CTL' yet!
                 *
                 *   so, mark this case as GPU composition now !
                 */
                DLOGW_IF(kTagStrategy, "Premult AFBC layer can't has global alpha value !!!");
                return ePremultAlpha;
            }

        } else {
            return eAfbcBuffer;
        }
    }

    if (!mIommuEnabled
            && !isPhysicalContinuousBuffer(layer->bufferHandle())) {
        return eNonPhysicalContinuousMemory;
    }

    /* DO NOT assign a small buffer(widht or height < MINIMUM_HARDWARE_LAYER_SIZE) into hardware channel ! */
    ::Rect crop{sourceCrop};
    if (crop.width() < MINIMUM_HARDWARE_LAYER_SIZE || crop.height() < MINIMUM_HARDWARE_LAYER_SIZE) {
        return eScaleError;
    }

    return 0;
}

static int computeDisplayEngineAvailableBandwidth(float factor)
{
#define ADEQUATE_BANDWIDTH_MAX (4200) // max adequate system bandwidth 4.1 GByte (792MHz 32bit DRAM)
#define ADEQUATE_BANDWIDTH_MIN (1024) // min adequate system bandwidth 1.0 GByte

    draminfo* info = draminfo::getInstance();
    int totalDramBandwidth = info->effectiveBandwidth();

    if (totalDramBandwidth < ADEQUATE_BANDWIDTH_MAX
            && totalDramBandwidth > ADEQUATE_BANDWIDTH_MIN) {
        int maxBandwidth = (int)floor(totalDramBandwidth * factor / 60);
        return maxBandwidth * 1000 * 1000;
    }
    return 0;
}

#ifdef CONFIG_RECONFIG_BANDWIDTH_FOR_FULL_HD
static bool isFullHDFrameBuffer(int width, int height) {
    return (width * height) >= (1920 * 1080);
}
#endif

void CompositionEngineV2Impl::reconfigBandwidthLimitation(
        const DeviceBase::Config& config)
{
    bool legacyPolicy = checkNeedLimitPolicy();
    if (!legacyPolicy) {
        mAttribute.maxBandwidth = computeDisplayEngineAvailableBandwidth(0.60f);
        DLOGI(" bandwidth limit with 0.6 coefficient");
    }

#ifdef CONFIG_RECONFIG_BANDWIDTH_FOR_FULL_HD
    if (isFullHDFrameBuffer(config.width, config.height)) {
        // for ui resolution equal or exceed 1080p,
        // Limit the factor to 0.4 or 0.6 !
        int maxBandwidth = computeDisplayEngineAvailableBandwidth(legacyPolicy ? 0.40f : 0.60f);
        if (maxBandwidth > 0) {
            mAttribute.maxBandwidth = maxBandwidth;
        } else {
            mAttribute.maxBandwidth =
                BandwidthConfigs_FullHD[CONFIG_MAX_BANDWIDTH_LEVE - 1].maxAvaliableBandwidth;
        }
        DLOGI("reconfigBandwidthLimitation: %d Bytes per frame",
                mAttribute.maxBandwidth);
    }
#endif
}

int CompositionEngineV2Impl::calculateBandwidthLimitation()
{
    int ret;
    const float fps= 60.0f;
    int maxBandwidthDebug = property_get_int32("persist.vendor.display.policy.MaxBandwidthPerFrame", 0);
    if (maxBandwidthDebug > 0) {
        DLOGI("used debug maxBandwidth : %d Bytes per frame", maxBandwidthDebug);
        return maxBandwidthDebug;
    }

    if (DramDfsService::getInstance().isAvailable()) {
        ret = DramDfsService::getInstance().getDeAvailableBandwidth(mPrimary);
        return ret / fps;
    }

    mUseLegacyDramInfo = true;
    // calculate bandwidth limitation according dram info,
    // if failed, fallback into predefined value.
    int maxBandwidth = computeDisplayEngineAvailableBandwidth(0.36f);
    if (maxBandwidth > 0) {
        return maxBandwidth;
    }

    // Choose a suitable bandwidth config
    draminfo* info = draminfo::getInstance();
    int dramFreq = info->frequency();
    if (dramFreq <= 0) {
        DLOGE("getDramFrequency return error(%d), fallback to default bandwidth config", dramFreq);
        maxBandwidth = BandwidthConfigs[CONFIG_MAX_BANDWIDTH_LEVE - 1].maxAvaliableBandwidth;
    } else {
        for (int i = 0; i < CONFIG_MAX_BANDWIDTH_LEVE; i++) {
            if (dramFreq >= BandwidthConfigs[i].dramFrequency) {
                maxBandwidth = BandwidthConfigs[i].maxAvaliableBandwidth;
                break;
            }
        }
        maxBandwidth = maxBandwidth ?
            maxBandwidth: BandwidthConfigs[CONFIG_MAX_BANDWIDTH_LEVE - 1].maxAvaliableBandwidth;
    }

    return maxBandwidth;
}

} // namespace sunxi

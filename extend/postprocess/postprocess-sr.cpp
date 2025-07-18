/*
 * Copyright (C) 2024  Allwinnertech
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

#define LOG_NDEBUG 0
#define ATRACE_TAG ATRACE_TAG_GRAPHICS
#include <cutils/trace.h>
#include <android-base/logging.h>
#include <cutils/properties.h>
#include <utils/SystemClock.h>
#include "private_handle.h"
#include "postprocess-sr.h"
#include <AwPowerAidlClient.h>

using namespace ::android::base;
using com::softwinner::power::AwPowerAidlClient;

#define ALIGN(x, a) (((x) + (a)-1L) & ~((a)-1L))

static const char* PRESENT_PROP = "vendor.display.enhance_aisr_info_present";
static const char* CONFIG_AISR_LEVEL_PROP = "persist.vendor.display.config.aisr_level";
static const char* CONFIG_DEMO_MODE_PROP = "persist.vendor.display.config.aisr_demo_mode";
static const char* CONFIG_RATIO_LEVEL_PROP = "persist.vendor.display.config.aisr_ratio_level";
static const char* CONFIG_MIN_LENGTH_PROP = "persist.vendor.display.config.aisr_min_length";
static const char* CONFIG_MAX_LENGTH_PROP = "persist.vendor.display.config.aisr_max_length";
static const char* CONFIG_INFO_ENABLE_PROP = "persist.vendor.display.config.aisr_info_enable";
static const char* CONFIG_INFO_DURATION_PROP = "persist.vendor.display.config.aisr_info_duration";
static const char* CONFIG_SCALER_DEVICE_PROP = "persist.vendor.display.config.aisr_scaler_device";
static const char* C2SRPROCESS_PROP = "vendor.display.codec2_aisr_process";
static const char* CONFIG_DISABLE_DEMO_MODE_PROP = "vendor.display.aisr_disable_demo_mode";

namespace sunxi {

PostProcessSR::PostProcessSR()  = default;
PostProcessSR::~PostProcessSR() = default;

int PostProcessSR::initialize()
{
    ALOGD("PostProcessSR::initialize\n");
    ::android::base::SetMinimumLogSeverity(::android::base::LogSeverity::INFO);
    mLastNotifyTime = -1;
    mInfoShow = false;
    notifyAisrInfoChanged(nullptr);
    memset(&mCurrentInfo, 0, sizeof(mCurrentInfo));
    int level = property_get_int32(CONFIG_AISR_LEVEL_PROP, 0);
    ALOGD("Use Aisr level: %d\n", level);
    for (auto& config : AwsrModeArrays[level]) {
        ALOGD("Init info (%dx%d) scale: %d\n", config.srcWidth, config.srcHeight, config.scale);
        switch (config.scale) {
            case 2:
                mAwsrWrapperX2 = new AwsrWrapper(config);
                break;
            case 3:
                mAwsrWrapperX3 = new AwsrWrapper(config);
                break;
            case 4:
                mAwsrWrapperX4 = new AwsrWrapper(config);
                break;
            default:
                ALOGW("Unsupport info (%dx%d) scale: %d\n", config.srcWidth, config.srcHeight, config.scale);
                break;
        }
    }
    mG2dWrapper = new G2dWrapper(property_get_int32(CONFIG_SCALER_DEVICE_PROP, 0));
    mThreadPool = new ThreadPool(1);
    return 0;
}

int PostProcessSR::terminated()
{
    ALOGD("PostProcessSR::terminated\n");
    mThreadPool = nullptr;
    mG2dWrapper = nullptr;
    notifyAisrInfoChanged(nullptr);
    mLastNotifyTime = -1;
    mAwsrWrapperX4 = nullptr;
    mAwsrWrapperX3 = nullptr;
    mAwsrWrapperX2 = nullptr;
    memset(&mCurrentInfo, 0, sizeof(mCurrentInfo));
    return 0;
}

void PostProcessSR::notifyAisrInfoChanged(AwsrPostProcessInfo *info)
{
    mDemoShow = (info != nullptr);
    if (info && property_get_bool(CONFIG_INFO_ENABLE_PROP, 0)) {
        std::string prop = std::to_string(info->left) + "," + std::to_string(info->top) + "," + std::to_string(info->right) + "," + std::to_string(info->bottom)
                + "\nInput: " + std::to_string(info->srcWidth) + "x" + std::to_string(info->srcHeight)
                + "\nOutput: " + std::to_string(info->dstWidth) + "x" + std::to_string(info->dstHeight);
        property_set(PRESENT_PROP, prop.c_str());
        mInfoShow = true;
        ALOGV("PostProcessSR notifyAisrInfoChanged show\n");
    } else if (mInfoShow) {
        property_set(PRESENT_PROP, nullptr);
        mInfoShow = false;
        ALOGV("PostProcessSR notifyAisrInfoChanged hide\n");
    }
}

static inline int  width(const hwc_rect_t& rect) { return std::max(0, (rect.right  - rect.left)); }
static inline int height(const hwc_rect_t& rect) { return std::max(0, (rect.bottom - rect.top )); }

static inline bool isProtectedBuffer(buffer_handle_t handle) {
    private_handle_t* pHandle = (private_handle_t*)handle;
    return (pHandle->usage & GRALLOC_USAGE_PROTECTED) == GRALLOC_USAGE_PROTECTED;
}

static inline int checkAisrRatio(const PostProcessSR::Input& in) {
    int inW = width(in.crop);
    int inH = height(in.crop);
    int inMin = std::min(inW, inH);
    int inMax = std::max(inW, inH);
    int maxLength = property_get_int32(CONFIG_MAX_LENGTH_PROP, 1080);
    if (inMin >= maxLength) {
        ALOGD("PostProcessSR input too large to SR (%dx%d) >= length(%d)\n",
                inW, inH, maxLength);
        return -1;
    }
    int minLength = property_get_int32(CONFIG_MIN_LENGTH_PROP, 64);
    if (inMin < minLength) {
        ALOGD("PostProcessSR input too small to SR (%dx%d) < length(%d)\n",
                inW, inH, minLength);
        return -1;
    }
    float l1 = 1.4, l2 = 1.4, l3 = 2.5, l4 = 3.5;
    char buf[PROPERTY_VALUE_MAX] = {};
    if (property_get(CONFIG_RATIO_LEVEL_PROP, buf, "") > 0) {
        sscanf(buf, "%f,%f,%f,%f", &l1, &l2, &l3, &l4);
    }
    int dw = width(in.displayFrame);
    int dh = height(in.displayFrame);
    if (in.transform == HWC_TRANSFORM_ROT_90 || in.transform == HWC_TRANSFORM_ROT_270) {
        std::swap(dw, dh);
    }
    float ratioW = 1.f * dw / inW;
    float ratioH = 1.f * dh / inH;
    float ratio = std::min(ratioW, ratioH);
    ALOGV("PostProcessSR ratio (%f %f) inMax %d\n", ratioW, ratioH, inMax);
    if (ratio < l1) {
        return -1;
    } else if (ratio < l2) {
        return -1; // no supported x1
    } else if (ratio < l3) {
        return 2;
    } else if (ratio < l4) {
        return 3;
    } else {
        return 4;
    }
}

bool PostProcessSR::capable(const Input& in, Output& out)
{
    ATRACE_BEGIN("PostProcessSR::capable");
    ALOGV("PostProcessSR::capable %dx%d(%dx%d) displayFrame: [%d %d %d %d] viewport: %dx%d transform=%d format=0x%x\n",
            width(in.crop), height(in.crop), in.width, in.height,
            in.displayFrame.left, in.displayFrame.top, in.displayFrame.right, in.displayFrame.bottom,
            width(in.viewport), height(in.viewport), in.transform, in.format);
    bool c2sr = property_get_bool(C2SRPROCESS_PROP, 0);
    ALOGV("Input buffer_handle_t version %x, numFds %d, numInts %d, protected %d, c2sr %d\n", in.source->version, in.source->numFds, in.source->numInts, isProtectedBuffer(in.source), c2sr);

    if (in.format == HAL_PIXEL_FORMAT_YV12 && !isProtectedBuffer(in.source) && !c2sr) {
        int scale = checkAisrRatio(in);
        ALOGD("checkAisrRatio scale %d\n", scale);
        mAwsrWrapper = nullptr;
        if (scale == 4) {
            if (mAwsrWrapperX4 && mAwsrWrapperX4->isSupport(in.width, in.height)) {
                mAwsrWrapper = mAwsrWrapperX4;
            } else {
                scale--;
            }
        }
        if (scale == 3) {
            if (mAwsrWrapperX3 && mAwsrWrapperX3->isSupport(in.width, in.height)) {
                mAwsrWrapper = mAwsrWrapperX3;
            } else {
                scale--;
            }
        }
        if (scale == 2) {
            if (mAwsrWrapperX2 && mAwsrWrapperX2->isSupport(in.width, in.height)) {
                mAwsrWrapper = mAwsrWrapperX2;
            } else {
                scale--;
            }
        }
        if (mAwsrWrapper == nullptr) {
            ALOGI("Not support scale %d\n", scale);
        } else {
            ALOGD("Using scale %d\n", scale);
        }
        if (mAwsrWrapper) {
            int inW = width(in.crop);
            int inH = height(in.crop);
            int outW = inW * scale;
            int outH = inH * scale;
            if (in.transform == HWC_TRANSFORM_ROT_90) {
                mCurrentInfo.left = in.displayFrame.top;
                mCurrentInfo.top = width(in.viewport) - in.displayFrame.right;
                mCurrentInfo.right = in.displayFrame.bottom;
                mCurrentInfo.bottom = width(in.viewport) - in.displayFrame.left;
            } else if (in.transform == HWC_TRANSFORM_ROT_180) {
                mCurrentInfo.left = width(in.viewport) - in.displayFrame.right;
                mCurrentInfo.top = height(in.viewport) - in.displayFrame.bottom;
                mCurrentInfo.right = width(in.viewport) - in.displayFrame.left;
                mCurrentInfo.bottom = height(in.viewport) - in.displayFrame.top;
            } else if (in.transform == HWC_TRANSFORM_ROT_270) {
                mCurrentInfo.left = height(in.viewport) - in.displayFrame.bottom;
                mCurrentInfo.top = in.displayFrame.left;
                mCurrentInfo.right = height(in.viewport) - in.displayFrame.top;
                mCurrentInfo.bottom = in.displayFrame.right;
            } else {
                mCurrentInfo.left = in.displayFrame.left;
                mCurrentInfo.top = in.displayFrame.top;
                mCurrentInfo.right = in.displayFrame.right;
                mCurrentInfo.bottom = in.displayFrame.bottom;
            }
            if ((mCurrentInfo.srcWidth != inW) || (mCurrentInfo.srcHeight != inH)
                || (mCurrentInfo.dstWidth != outW) || (mCurrentInfo.dstHeight != outH)) {
                mCurrentInfo.srcWidth = inW;
                mCurrentInfo.srcHeight = inH;
                mCurrentInfo.dstWidth = outW;
                mCurrentInfo.dstHeight = outH;
                mCurrentInfo.inSize = (in.width * in.height * 3) >> 1;
                mCurrentInfo.outSize = (outW * outH * 3) >> 1;
                mLastNotifyTime = android::uptimeMillis();
                notifyAisrInfoChanged(&mCurrentInfo);
            }
            mAwsrWrapper->update(in.crop.left, in.crop.top, in.crop.right, in.crop.bottom, in.width, in.height, mCurrentInfo.dstWidth, mCurrentInfo.dstHeight);
            out.width = outW;
            out.height = outH;
            out.format = in.format;
            if (mLastNotifyTime > 0) {
                if ((android::uptimeMillis() - mLastNotifyTime) >
                    property_get_int32(CONFIG_INFO_DURATION_PROP, 30000)) {
                    ALOGD("PostProcessSR info hide for duration end\n");
                    notifyAisrInfoChanged(nullptr);
                    mLastNotifyTime = -1;
                } else if (!mInfoShow) {
                    notifyAisrInfoChanged(&mCurrentInfo);
                }
            }
            ATRACE_END();
            AwPowerAidlClient::setBoost("de_min_res", 0);
            return true;
        }
    }
    ALOGV("PostProcessSR info not match\n");
    notifyAisrInfoChanged(nullptr);
    ATRACE_END();
    return false;
}

int PostProcessSR::perform(const Input& in, ANativeWindowBuffer* outBuf)
{
    ATRACE_BEGIN("PostProcessSR::perform");
    ALOGV("PostProcessSR::perform %dx%d format=0x%x to %d(%d)x%d format=0x%x\n", width(in.crop), height(in.crop), in.format, outBuf->width, outBuf->stride, outBuf->height, outBuf->format);
    int fd_in = in.source->data[0];
    int fd_out = outBuf->handle->data[0];
    if ((mCurrentInfo.srcWidth == width(in.crop)) && (mCurrentInfo.srcHeight == height(in.crop))
        && (mCurrentInfo.dstWidth == outBuf->width) && (mCurrentInfo.dstHeight == outBuf->height)) {
        ALOGV("PostProcessSR fd: %d(0x%x) -> %d(0x%x)\n", fd_in, mCurrentInfo.inSize, fd_out, mCurrentInfo.outSize);
        android::sp<ThreadPool> tp = mThreadPool;
        android::sp<AwsrWrapper> aw = mAwsrWrapper;
        android::sp<G2dWrapper> gw = mG2dWrapper;
        if (tp && aw && gw) {
            tp->schedule([&] {
                ATRACE_BEGIN("awsr");
                aw->run(fd_in, mCurrentInfo.inSize, fd_out, mCurrentInfo.outSize);
                ATRACE_END();
            });
            ATRACE_BEGIN("scale UV");
            gw->scaleUv(in, outBuf);
            ATRACE_END();
            tp->waitForAll();
            if (!property_get_bool(CONFIG_DISABLE_DEMO_MODE_PROP, 0)) {
                int debug = property_get_int32(CONFIG_DEMO_MODE_PROP, 0);
                switch (debug) {
                    case 1:
                        ALOGV("PostProcessSR debug mode 1\n");
                        if (mDemoShow) gw->demo(in, outBuf);
                        break;
                    case 2:
                        ALOGV("PostProcessSR debug mode 2\n");
                        gw->demo(in, outBuf);
                        break;
                    case 3:
                        ALOGV("PostProcessSR debug mode 3\n");
                        gw->demo2(in, outBuf);
                        break;
                    default:
                        break;
                }
            }
        }
    }
    ALOGV("PostProcessSR::perform done\n");
    ATRACE_END();
    return 0;
}

void PostProcessSR::disable()
{
    ALOGD("PostProcessSR::disable\n");
    AwPowerAidlClient::setBoost("de_min_res", -1);
    notifyAisrInfoChanged(nullptr);
    mLastNotifyTime = -1;
    mAwsrWrapper = nullptr;
    memset(&mCurrentInfo, 0, sizeof(mCurrentInfo));
}

} // namespace sunxi

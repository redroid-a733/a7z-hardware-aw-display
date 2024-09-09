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

#include <cutils/properties.h>
#include <utils/SystemClock.h>
#include "postprocess-sr.h"

static const char* PRESENT_PROP = "vendor.display.enhance_aisr_info_present";

namespace sunxi {

PostProcessSR::PostProcessSR()  = default;
PostProcessSR::~PostProcessSR() = default;

int PostProcessSR::initialize()
{
    ALOGD("PostProcessSR::initialize\n");
    memset(mInfos, 0, sizeof(mInfos));
    int i = 0;
    for (auto& config : AwsrModeArray) {
        AwsrPostProcessInfo *info = &mInfos[i++];
        info->srcWidth = config.srcWidth;
        info->srcHeight = config.srcHeight;
        info->dstWidth = config.dstWidth;
        info->dstHeight = config.dstHeight;
        info->inSize = ((info->srcWidth * info->srcHeight * 3) >> 1) * sizeof(unsigned char);
        info->outSize = ((info->dstWidth * info->dstHeight * 3) >> 1) * sizeof(unsigned char);
        Roi_params_t roi_buffer = NULL;
        int num = read_roi_params(&roi_buffer, config.param);
        info->context = awsr_init(config.model, num, roi_buffer);
        free(roi_buffer);
        ALOGD("Init info (%dx%d)->(%dx%d), dup num: %d\n", info->srcWidth, info->srcHeight, info->dstWidth, info->dstHeight, num);
    }
    mScaleHelper = std::make_unique<ScaleHelper>();
    mScaleHelper->initialize();
    notifyAisrInfoChanged(nullptr);
    return 0;
}

int PostProcessSR::terminated()
{
    ALOGD("PostProcessSR::terminated\n");
    notifyAisrInfoChanged(nullptr);
    for (auto& info : mInfos) {
        if (info.context != nullptr) {
            awsr_destroy(info.context);
            info.context = nullptr;
        }
    }
    mScaleHelper->terminated();
    mScaleHelper.reset();
    return 0;
}

void PostProcessSR::notifyAisrInfoChanged(AwsrPostProcessInfo *info)
{
    if (mCurrentInfo != info) {
        if (info) {
            std::string prop = "Input: " + std::to_string(info-> srcWidth) + "x" + std::to_string(info->srcHeight) + "\nOutput: " + std::to_string(info->dstWidth) + "x" + std::to_string(info->dstHeight);
            property_set(PRESENT_PROP, prop.c_str());
            mLastNotifyTime = android::uptimeMillis();
        } else {
            property_set(PRESENT_PROP, nullptr);
        }
        ALOGD("PostProcessSR info %p to %p\n", mCurrentInfo, info);
        mCurrentInfo = info;
    } else {
        if (info && (mLastNotifyTime > 0) && (android::uptimeMillis() - mLastNotifyTime > 10000)) {
            property_set(PRESENT_PROP, nullptr);
            ALOGD("PostProcessSR info hide for 10s\n");
            mLastNotifyTime = -1;
        }
    }
}

static inline int  width(const hwc_rect_t& rect) { return std::max(0, (rect.right  - rect.left)); }
static inline int height(const hwc_rect_t& rect) { return std::max(0, (rect.bottom - rect.top )); }

bool PostProcessSR::capable(const Input& in, Output& out)
{
    // ALOGD("PostProcessSR::capable %dx%d format=0x%x\n", width(in.crop), height(in.crop), in.format);
    // ALOGD("Input buffer_handle_t version %x, numFds %d, numInts %d\n", in.source->version, in.source->numFds, in.source->numInts);

    if (in.format == HAL_PIXEL_FORMAT_YV12) {
        for (auto& info : mInfos) {
            // ALOGD("info (%dx%d) in (%dx%d)\n", info.srcWidth, info.srcHeight, width(in.crop), height(in.crop));
            if ((info.srcWidth == width(in.crop)) && (info.srcHeight == height(in.crop)) && (info.context != nullptr)) {
                out.width = info.dstWidth & (~0x3);
                out.height = info.dstHeight & (~0x3);
                out.format = in.format;
                notifyAisrInfoChanged(&info);
                return true;
            }
        }
    }
    notifyAisrInfoChanged(nullptr);
    return false;
}

int PostProcessSR::perform(const Input& in, ANativeWindowBuffer* outBuf)
{
    // ALOGD("PostProcessSR::perform %dx%d format=0x%x\n", width(in.crop), height(in.crop), in.format);
    int fd_in = in.source->data[0];
    int fd_out = outBuf->handle->data[0];
    // ALOGI("postprocess-sr: fd: %d -> %d\n", fd_in, fd_out);
    for (auto& info : mInfos) {
        if ((info.srcWidth == width(in.crop)) && (info.srcHeight == height(in.crop)) && (info.context != nullptr)) {
            mScaleHelper->perform(in, outBuf);
            awsr_create_input_buffer_from_fd(info.context, fd_in, info.inSize);
            awsr_create_output_buffer_from_fd(info.context, fd_out, info.outSize);
            awsr_run(info.context);
            break;
        }
    }
    return 0;
}

} // namespace sunxi

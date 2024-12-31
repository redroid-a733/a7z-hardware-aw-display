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

#include <drm_fourcc.h>
#include <ui/GraphicBufferMapper.h>

#include "CompressBuffer.h"
#include "Debug.h"
#include "drmBuffer.h"
#include "drmHelper.h"

namespace sunxi {

int DrmBuffer::init(uint32_t primeHandle, const private_handle_t* phandle)
{
    mDrmFormat = toDRMFourcc(phandle->format);
    if (mDrmFormat == DRM_FORMAT_INVALID)
        return -EINVAL;

    setupModifier(phandle);

    switch (phandle->format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
        case HAL_PIXEL_FORMAT_RGBX_8888:
        case HAL_PIXEL_FORMAT_BGRA_8888:
        case HAL_PIXEL_FORMAT_BGRX_8888:
            mWidth = phandle->width;
            mHeight = phandle->height;
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = getPlanePitches(phandle, 0);
            mPlaneOffsets[0] = 0;
            break;
        case HAL_PIXEL_FORMAT_RGB_565:
            mWidth = phandle->width;
            mHeight = phandle->height;
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = getPlanePitches(phandle, 0);
            mPlaneOffsets[0] = 0;
            break;
        case HAL_PIXEL_FORMAT_YV12:
            mWidth = phandle->width;
            mHeight = phandle->height;
            // Y
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = getPlanePitches(phandle, 0);
            mPlaneOffsets[0] = 0;
            // V
            mPlaneHandles[1] = primeHandle;
            mPlanePitches[1] = getPlanePitches(phandle, 1);
            mPlaneOffsets[1] = getPlaneOffsets(phandle, 1);
            // U
            mPlaneHandles[2] = primeHandle;
            mPlanePitches[2] = getPlanePitches(phandle, 1);
            mPlaneOffsets[2] = getPlaneOffsets(phandle, 2);

            if (DRM_BIT_MASK_EQ(mModifiers[0], DRM_FORMAT_MOD_ARM_AFBC(0))) {
                // patch the pitch to make drm/kms verify pass
                mPlanePitches[0] = mWidth;
                mPlanePitches[1] = mWidth / 2;
                mPlanePitches[2] = mWidth / 2;
                mPlaneOffsets[0] = 0;
                mPlaneOffsets[1] = mPlaneOffsets[0] + mPlanePitches[0] * mHeight;
                mPlaneOffsets[2] = mPlaneOffsets[1] + mPlanePitches[1] * mHeight / 2;
                mModifiers[1] = mModifiers[0];
                mModifiers[2] = mModifiers[0];
            }
            break;
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
            mWidth = phandle->width;
            mHeight = phandle->height;
            // Y
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = getPlanePitches(phandle, 0);
            mPlaneOffsets[0] = 0;
            // UV
            mPlaneHandles[1] = primeHandle;
            mPlanePitches[1] = getPlanePitches(phandle, 1);
            mPlaneOffsets[1] = getPlaneOffsets(phandle, 1);

            if (DRM_BIT_MASK_EQ(mModifiers[0], DRM_FORMAT_MOD_ARM_AFBC(0))) {
                // patch the pitch to make drm/kms verify pass
                mPlanePitches[0] = mWidth;
                mPlanePitches[1] = mWidth;
                mPlaneOffsets[0] = 0;
                mPlaneOffsets[1] = mPlaneOffsets[0] + mPlanePitches[0] * mHeight;
                mModifiers[1] = mModifiers[0];
            }
            break;
        default:
            break;
    }

    return 0;
}


#define BUF_ALIGN_(x, a) (((x) + (a) - 1L) & ~((a) - 1L))

int DrmBuffer::init(uint32_t primeHandle, const OutputBuffer_t* buf)
{
    mDrmFormat = toDRMFourcc(buf->format);
    if (mDrmFormat == DRM_FORMAT_INVALID)
        return -EINVAL;

    // TODO: support afbc/tfbc rotated output
    mModifiers[0] = 0;

    switch (buf->format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
        case HAL_PIXEL_FORMAT_RGBX_8888:
        case HAL_PIXEL_FORMAT_BGRA_8888:
        case HAL_PIXEL_FORMAT_BGRX_8888:
            mWidth = buf->width;
            mHeight = buf->height;
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = BUF_ALIGN_(mWidth * 4, buf->align);
            mPlaneOffsets[0] = 0;
            break;
        case HAL_PIXEL_FORMAT_RGB_565:
            mWidth = buf->width;
            mHeight = buf->height;
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = BUF_ALIGN_(mWidth * 2, buf->align);
            mPlaneOffsets[0] = 0;
            break;
        case HAL_PIXEL_FORMAT_YV12:
            mWidth = buf->width;
            mHeight = buf->height;
            // Y
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = BUF_ALIGN_(mWidth, buf->align);
            mPlaneOffsets[0] = 0;
            // V
            mPlaneHandles[1] = primeHandle;
            mPlanePitches[1] = BUF_ALIGN_(mWidth / 2, buf->align);
            mPlaneOffsets[1] = mPlanePitches[0] * mHeight;
            // U
            mPlaneHandles[2] = primeHandle;
            mPlanePitches[2] = BUF_ALIGN_(mWidth / 2, buf->align);
            mPlaneOffsets[2] = mPlaneOffsets[1] + mPlanePitches[1] * mHeight / 2;
            break;
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
            mWidth = buf->width;
            mHeight = buf->height;
            // Y
            mPlaneHandles[0] = primeHandle;
            mPlanePitches[0] = BUF_ALIGN_(mWidth, buf->align);
            mPlaneOffsets[0] = 0;
            // UV
            mPlaneHandles[1] = primeHandle;
            mPlanePitches[1] = BUF_ALIGN_(mWidth, buf->align);
            mPlaneOffsets[1] = mPlanePitches[0] * mHeight;
            break;
        default:
            break;
    }

    return 0;
}

int DrmBuffer::setupModifier(const private_handle_t* phandle)
{
    android::GraphicBufferMapper& mapper = android::GraphicBufferMapper::getInstance();
    if (phandle == nullptr || mapper.getMapperVersion() < android::GraphicBufferMapper::GRALLOC_4) {
        DLOGW("GraphicBufferMapper not support getPixelFormatModifier API yet!");
        return 0;
    }

    uint64_t modifier = 0;
    buffer_handle_t handle = (buffer_handle_t)phandle;
    auto status = mapper.getPixelFormatModifier(handle, &modifier);
    if (status != 0) {
        DLOGE("getPixelFormatModifier return error: %d", status);
        return -1;
    }

    mModifiers[0] = modifier;

    if (isAfbcBuffer(handle) && !hasAfbcModifier()) {
        DLOGE("buffer_handle_t has SUNXI_METADATA_FLAG_AFBC_HEADER flag but without AFBC modifier !");
        DLOGE("please check gralloc impl !");
    }

    return 0;
}

bool DrmBuffer::hasAfbcModifier() const
{
    return DRM_BIT_MASK_EQ(mModifiers[0], DRM_FORMAT_MOD_ARM_AFBC(0));
}

DrmBufferHelper::DrmBufferHelper()
{
    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(16, 16, HAL_PIXEL_FORMAT_RGBA_8888, usage);

    mDummyBuffer = buffer;
}

buffer_handle_t DrmBufferHelper::getDummyDrmBuffer()
{
    return mDummyBuffer->getNativeBuffer()->handle;
}

Rect DrmBufferHelper::getDummyBufferBounds() const
{
    android::Rect bounds = mDummyBuffer->getBounds();
    return Rect{bounds.getWidth(), bounds.getHeight()};
}

} // namespace sunxi

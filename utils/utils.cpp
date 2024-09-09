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

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>

#include GPU_PUBLIC_INCLUDE
#include <cutils/log.h>
#include <hardware/graphics-sunxi.h>
#include <system/graphics.h>
#include <ui/GraphicBuffer.h>
#include <ui/GraphicBufferMapper.h>

namespace sunxi {

static inline const private_handle_t* from(buffer_handle_t buf) {
    return (const private_handle_t*)(buf);
}

bool isYuvFormat(int32_t pixelformat)
{
    switch (pixelformat) {
        case HAL_PIXEL_FORMAT_YV12:
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
        case HAL_PIXEL_FORMAT_AW_P010_UV:
        case HAL_PIXEL_FORMAT_AW_P010_VU:
            return true;
        default:
            return false;
    }
}

int bitsPerPixel(int format)
{
    switch (format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
        case HAL_PIXEL_FORMAT_RGBX_8888:
        case HAL_PIXEL_FORMAT_BGRA_8888:
        case HAL_PIXEL_FORMAT_BGRX_8888:
        case HAL_PIXEL_FORMAT_RGBA_1010102:
            return 32;
        case HAL_PIXEL_FORMAT_RGB_888:
            return 24;
        case HAL_PIXEL_FORMAT_RGB_565:
            return 16;
        case HAL_PIXEL_FORMAT_YV12:
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
            return 12;
        case HAL_PIXEL_FORMAT_AW_P010_UV:
        case HAL_PIXEL_FORMAT_AW_P010_VU:
            return 24;
        default:
            return -EINVAL;
    }
}

const char* getHalPixelFormatString(int format)
{
    switch (format) {
        case HAL_PIXEL_FORMAT_RGBA_8888:
            return "RGBA8888";
        case HAL_PIXEL_FORMAT_RGBX_8888:
            return "RGBX8888";
        case HAL_PIXEL_FORMAT_BGRA_8888:
            return "BGRA8888";
        case HAL_PIXEL_FORMAT_BGRX_8888:
            return "BGRX8888";
        case HAL_PIXEL_FORMAT_RGBA_1010102:
            return "RGBA_1010102";
        case HAL_PIXEL_FORMAT_RGB_888:
            return "RGB888";
        case HAL_PIXEL_FORMAT_RGB_565:
            return "RGB565";
        case HAL_PIXEL_FORMAT_YV12:
            return "YV12";
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
            return "YCrCb420SP";
        case HAL_PIXEL_FORMAT_AW_NV12:
            return "AW_NV12";
        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
            return "AW_YV12_10BIT";
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
            return "AW_I420_10BIT";
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
            return "AW_NV21_10BIT";
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
            return "AW_NV12_10BIT";
        case HAL_PIXEL_FORMAT_AW_P010_UV:
            return "AW_P010_UV";
        case HAL_PIXEL_FORMAT_AW_P010_VU:
            return "AW_P010_VU";
        default:
            return "unknow";
    }
}

int writeIntToFile(const char* path, int t)
{
    int fd = open(path, O_WRONLY, 0);
    if (fd == -1) {
        return -ENODEV;
    }
    char buf[16] = {0};
    sprintf(buf, "%d", t);
    write(fd, buf, strlen(buf));
    close(fd);
    return 0;
}

int dumpBuffer(const android::GraphicBuffer* gbuf, const char* prefix)
{
    buffer_handle_t buf = gbuf->getNativeBuffer()->handle;
    auto& mapper = android::GraphicBufferMapper::get();
    uint64_t size;
    android::status_t error = mapper.getAllocationSize(buf, &size);

    if (error != android::NO_ERROR) {
        return -EPERM;
    }

    uint64_t w = 0;
    uint64_t h = 0;
    mapper.getWidth (buf, &w);
    mapper.getHeight(buf, &h);
    char path[256];
    snprintf(path, 256, "/data/media/%s-%" PRIu64 "x%" PRIu64 "-%s.bin", prefix, w, h, getHalPixelFormatString(gbuf->getPixelFormat()));

    const private_handle_t* handle = sunxi::from(buf);
    if (handle == nullptr) {
        return -EINVAL;
    }

    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return -EBUSY;
    }

    void* vaddr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, handle->share_fd, 0);
    if (vaddr == MAP_FAILED) {
        close(fd);
        return -errno;
    }

    int ret = write(fd, vaddr, size);
    if (ret != size) {
        ALOGD("dumpBuffer error: buffer size %" PRIu64 " writed size %d", size, ret);
    }
    munmap(vaddr, size);
    close(fd);
    return 0;
}

} // namespace sunxi


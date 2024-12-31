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
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>

#include <system/graphics.h>
#include <hardware/graphics-sunxi.h>
#include "private_handle.h"
#include "Debug.h"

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
            DLOGE("unknow format: 0x%08x", format);
            return 8;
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

int writeIntToFile(const char *path, int t) {
    int fd = open(path, O_WRONLY, 0);
    if (fd == -1) {
        DLOGE("Could not open '%s', %s(%d)", path, strerror(errno), errno);
        return -1;
    }
    char buf[16] = {0};
    sprintf(buf, "%d", t);
    write(fd, buf, strlen(buf));
    close(fd);
    return 0;
}

int dumpBuffer(buffer_handle_t buf, const char* path)
{
    const private_handle_t* handle = sunxi::from(buf);
    if (handle == nullptr) {
        DLOGE("request dump null buffer");
        return -EINVAL;
    }

    int fd = open(path, O_RDWR|O_CREAT, 0644);
    if (fd < 0) {
        DLOGE("open failed: %s", path);
        return -1;
    }

    int size = sunxi::getBufferSize(handle, bitsPerPixel(handle->format));
    DLOGD("byte stride %d height %d, size %d ", sunxi::getAllocStride(handle, 0), handle->height, size);
    void* vaddr = mmap(NULL, size, PROT_READ|PROT_WRITE, MAP_SHARED, handle->share_fd, 0);
    if (vaddr == MAP_FAILED) {
        close(fd);
        DLOGE("mmap failed: %s", strerror(errno));
        return -1;
    }

    int ret = write(fd, vaddr, size);
    if(ret != size) {
        DLOGE("dumpBuffer error: buffer size %d writed size %d", size, ret);
    }
    munmap(vaddr, size);
    close(fd);
    return 0;
}

int dumpBuffer(int buf, int w, int h, int bpp, const char* path)
{
    int fd = open(path, O_RDWR|O_CREAT, 0644);
    if (fd < 0) {
        DLOGE("open failed: %s", path);
        return -1;
    }

    int size = w * h * bpp / 8;
    void* vaddr = mmap(NULL, size, PROT_READ|PROT_WRITE, MAP_SHARED, buf, 0);
    if (vaddr == MAP_FAILED) {
        close(fd);
        DLOGE("mmap failed: %s", strerror(errno));
        return -1;
    }

    int ret = write(fd, vaddr, size);
    if(ret != size) {
        DLOGE("dumpBuffer error: buffer size %d writed size %d", size, ret);
    }
    munmap(vaddr, size);
    close(fd);
    return 0;
}


struct type_name {
    unsigned int type;
    const char* name;
};

static const char* __lookup_type_name__(
        unsigned int type, const struct type_name* table, unsigned int count)
{
    unsigned int i;

    for (i = 0; i < count; i++)
        if (table[i].type == type)
            return table[i].name;

    return "unknow";
}

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

static const struct type_name standard_name[] = {
        {HAL_DATASPACE_STANDARD_UNSPECIFIED, "UNSPECIFIED"},
        {HAL_DATASPACE_STANDARD_BT709, "BT709"},
        {HAL_DATASPACE_STANDARD_BT601_625, "BT601_625"},
        {HAL_DATASPACE_STANDARD_BT601_625_UNADJUSTED, "BT601_625_UNADJUSTED"},
        {HAL_DATASPACE_STANDARD_BT601_525, "BT601_525"},
        {HAL_DATASPACE_STANDARD_BT601_525_UNADJUSTED, "BT601_525_UNADJUSTED"},
        {HAL_DATASPACE_STANDARD_BT2020, "BT2020"},
        {HAL_DATASPACE_STANDARD_BT2020_CONSTANT_LUMINANCE, "BT2020_CONSTANT_LUMINANCE"},
        {HAL_DATASPACE_STANDARD_BT470M, "BT470M"},
        {HAL_DATASPACE_STANDARD_FILM, "FILM"},
        {HAL_DATASPACE_STANDARD_DCI_P3, "DCI_P3"},
        {HAL_DATASPACE_STANDARD_ADOBE_RGB, "ADOBE_RGB"},
};

static const struct type_name range_name[] = {
        {HAL_DATASPACE_RANGE_UNSPECIFIED, "UNSPECIFIED"},
        {HAL_DATASPACE_RANGE_FULL, "FULL"},
        {HAL_DATASPACE_RANGE_LIMITED, "LIMITED"},
        {HAL_DATASPACE_RANGE_EXTENDED, "EXTENDED"},
};

static const struct type_name transfer_name[] = {
        {HAL_DATASPACE_TRANSFER_UNSPECIFIED, "UNSPECIFIED"},
        {HAL_DATASPACE_TRANSFER_LINEAR, "LINEAR"},
        {HAL_DATASPACE_TRANSFER_SRGB, "SRGB"},
        {HAL_DATASPACE_TRANSFER_SMPTE_170M, "SMPTE_170M"},
        {HAL_DATASPACE_TRANSFER_GAMMA2_2, "GAMMA2_2"},
        {HAL_DATASPACE_TRANSFER_GAMMA2_6, "GAMMA2_6"},
        {HAL_DATASPACE_TRANSFER_GAMMA2_8, "GAMMA2_8"},
        {HAL_DATASPACE_TRANSFER_ST2084, "ST2084"},
        {HAL_DATASPACE_TRANSFER_HLG, "HLG"},
};

std::string getHalDataspaceString(android_dataspace_t dataspace)
{
    const char* standard = __lookup_type_name__(dataspace & HAL_DATASPACE_STANDARD_MASK, standard_name, ARRAY_SIZE(standard_name));
    const char* range = __lookup_type_name__(dataspace & HAL_DATASPACE_RANGE_MASK, range_name, ARRAY_SIZE(range_name));
    const char* transfer = __lookup_type_name__(dataspace & HAL_DATASPACE_TRANSFER_MASK, transfer_name, ARRAY_SIZE(transfer_name));

    std::string out;
    out.append(standard).append("-").append(range).append("-").append(transfer);
    return out;
}

#define AFBC_FILEHDR_SIGNATURE (('C' << 24) | ('B' << 16) | ('F' << 8) | 'A')
#define OFFSET_(type_, member_) ((size_t) & ((type_*)0)->member_)

std::tuple<int, int> getAfbcImageCrop(buffer_handle_t handle)
{
    if (NULL != handle) {
        private_handle_t* hdl = (private_handle_t*)handle;
        void* base = NULL;
        int metadatafd = hdl->metadata_fd;
        int crop[2] = {0, 0};

        if (0 == hdl->ion_metadata_size) {
            DLOGW_IF(kTagStrategy, "ion_metadata_size is invalid");
            return std::make_tuple(0, 0);
        }

        int size = hdl->ion_metadata_size;
        base = mmap(NULL, size, PROT_READ, MAP_SHARED, metadatafd, 0);
        if (base == MAP_FAILED) {
            DLOGE("ion_map failed, fd=%d, size=%d\n", metadatafd, size);
            return std::make_tuple(0, 0);
        }

        struct sunxi_metadata* ptr = (struct sunxi_metadata*)base;
        struct afbc_header* p = &(ptr->afbc_head);

        if (CC_UNLIKELY(Debug::get().enable(kTagStrategy))) {
            DLOGD("AFBC File Header:");
            DLOGD("  signature: %u, filehdr size: %u, version: %u, body size: %u", p->signature, p->filehdr_size, p->version, p->body_size);
            DLOGD("  components: %u, header layout: %u, yuv transform: %u, block split: %u", p->ncomponents, p->header_layout, p->yuv_transform, p->block_split);
            DLOGD("  inputbits: [%u, %u, %u, %u]", p->inputbits[0], p->inputbits[1], p->inputbits[2], p->inputbits[3]);
            DLOGD("  block size: %ux%u, buffer size: %ux%u", p->block_width, p->block_height, p->width, p->height);
            DLOGD("  left_crop: %u, top_crop: %u, block layout: %u", p->left_crop, p->top_crop, p->block_layout);
            DLOGD("  sizeof sunxi_metadata: %zu, afbc_header offset: %zu", sizeof(struct sunxi_metadata), OFFSET_(struct sunxi_metadata, afbc_head));
        }

        if (p->signature == AFBC_FILEHDR_SIGNATURE && p->top_crop < 16 && p->left_crop < 64) {
            crop[0] = p->left_crop;
            crop[1] = p->top_crop;
            DLOGW_IF(kTagStrategy, "final: letf_crop=%d top_crop=%d", crop[0], crop[1]);
        }

        munmap(base, size);
        return std::make_tuple(crop[0], crop[1]);
    }

    return std::make_tuple(0, 0);
}


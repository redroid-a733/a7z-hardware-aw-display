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

#include <iterator>
#include <memory>
#include <iostream>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <libyuv.h>
#include <png.h>
#include <IonBuffer.h>
#include <disputils.h>
#include <hardware/gralloc.h>
#include <hardware/sunxi_display2.h>
#include <ui/GraphicBuffer.h>

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
#include <aidl/vendor/display/config/IDisplayConfig2.h>
#include <aidlcommonsupport/NativeHandle.h>
#include <android/binder_manager.h>
using AidlDispConfig = aidl::vendor::display::config::IDisplayConfig2;
using ::aidl::vendor::display::config::DrmConnectorInfo;
using ::aidl::vendor::display::config::DrmModeInfo;
#else
#include <vendor/display/config/1.0/IDisplayConfig.h>
using ::vendor::display::config::V1_0::IDisplayConfig;
using ::vendor::display::config::V1_0::DrmConnectorInfo;
using ::vendor::display::config::V1_0::DrmModeInfo;
#endif

namespace sunxi {

class Capture {
public:
    Capture(int disp);

    int doCapture(const char* path, int port, int w, int h);
    /*
     * Save RGBA raw data into png.
     * Note: only support RGBA input now !!!
     */
    static int savepng(const char* path, int w, int h, const uint8_t* data);

private:
    int mDispId;
};

Capture::Capture(int disp)
  : mDispId(disp) { }

#ifndef HWC_USE_DRMKMS_BACKEND

static void initCaptureInfo(const struct disp_device_config* devinfo, int width, int height,
                            struct disp_capture_info2* cinfo) {
    if ((devinfo->type == DISP_OUTPUT_TYPE_HDMI) &&
        (devinfo->mode == DISP_TV_MOD_480I || devinfo->mode == DISP_TV_MOD_576I ||
         devinfo->mode == DISP_TV_MOD_1080I_50HZ || devinfo->mode == DISP_TV_MOD_1080I_60HZ)) {
        width /= 2;
    }

    cinfo->window.x = 0;
    cinfo->window.y = 0;
    cinfo->window.width  = width;
    cinfo->window.height = height;

    cinfo->out_frame.crop.x = 0;
    cinfo->out_frame.crop.y = 0;
    cinfo->out_frame.crop.width =  width;
    cinfo->out_frame.crop.height = height;
    cinfo->out_frame.fd = -1;

    /*
     * platforms 350 and earlier do not support 4k yuv420 writeback
     * (yuv444 -> yuv420 conversion), use rgb replacement.
     */
    if (devinfo->format == DISP_CSC_TYPE_RGB || width > 2048) {
        cinfo->out_frame.format = DISP_FORMAT_ABGR_8888;
        cinfo->out_frame.size[0].width  = width;
        cinfo->out_frame.size[0].height = height;
        cinfo->out_frame.size[1].width  = width;
        cinfo->out_frame.size[1].height = height;
        cinfo->out_frame.size[2].width  = width;
        cinfo->out_frame.size[2].height = height;
    } else {
        cinfo->out_frame.format = DISP_FORMAT_YUV420_SP_UVUV;
        cinfo->out_frame.size[0].width  = width;
        cinfo->out_frame.size[0].height = height;
        cinfo->out_frame.size[1].width  = width  / 2;
        cinfo->out_frame.size[1].height = height / 2;
        cinfo->out_frame.size[2].width  = width  / 2;
        cinfo->out_frame.size[2].height = height / 2;
    }
}

static int NV12ToRGBA_(int width, int height, const uint8_t* yuv, uint8_t* rgba)
{
    libyuv::NV12ToABGR(yuv,                  /* y plane data     */
                       width,                /* y plane stride   */
                       yuv + width * height, /* uv plane data    */
                       width,                /* uv plane stride  */
                       rgba,                 /* rgba data        */
                       width * 4,            /* rgba line stride */
                       width, height);

    return 0;
}

static int dumpRawBuffer(const char* path, int buf, int w, int h, int format)
{
    int size = 0;
    switch (format) {
        case DISP_FORMAT_ABGR_8888:
            size = w * h * 4;
            break;
        case DISP_FORMAT_YUV420_SP_UVUV:
            size = w * h * 3 / 2;
            break;
        default:
            std::cerr << "Capture: unknow pixel format !" << std::endl;
            size = w * h * 4;
            break;
    }

    void* vaddr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, buf, 0);
    if (vaddr == MAP_FAILED) {
        std::cerr << "Capture: mmap failed: " << strerror(errno) << std::endl;
        return -1;
    }

    if (strstr(path, ".png") != nullptr) {
        uint8_t* rgba = nullptr;
        const uint8_t* rawdat = (const uint8_t*)vaddr;

        if (format == DISP_FORMAT_YUV420_SP_UVUV) {
            rgba = (uint8_t*)malloc(w * h * 4);
            NV12ToRGBA_(w, h, rawdat, rgba);
            rawdat = rgba;
        }

        if (Capture::savepng(path, w, h, rawdat) != 0)
            std::cerr << "Capture: savepng return failed !" << std::endl;

        if (rgba != nullptr) free(rgba);

    } else {
        int fd = open(path, O_RDWR | O_CREAT, 0644);
        if (fd < 0) {
            std::cerr << "Capture: open failed: " << path << std::endl;
            return -1;
        }
        int ret = write(fd, vaddr, size);
        if (ret != size)
            std::cerr << "Capture: dumpBuffer error: buffer size " << size << " writed size " << ret
                      << std::endl;
        close(fd);
    }

    munmap(vaddr, size);
    return 0;
}

int Capture::doCapture(const char* path, int port, int /*w*/, int /*h*/)
{
    int width, height;
    struct disp_device_config devinfo;
    struct disp_capture_init_info capinitinfo;
    struct disp_capture_info2 capinfo;

    if (getDisplayOutputSize(mDispId, &width, &height) != 0) {
        std::cerr << "Capture: getDisplayOutputSize error" << std::endl;
        return -1;
    }

    if (getDeviceConfig(mDispId, &devinfo) != 0) {
        std::cerr << "Capture: get device config error" << std::endl;
        return -1;
    }

    initCaptureInfo(&devinfo, width, height, &capinfo);

    int size = capinfo.out_frame.size[0].width * capinfo.out_frame.size[0].height * 4;
    std::unique_ptr<IonBuffer> buffer =
            std::make_unique<IonBuffer>(size, GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_SW_WRITE_OFTEN);
    if (!buffer->isValid()) {
        std::cerr << "Capture: allocate capture buffer error" << std::endl;
        return -1;
    }

    capinfo.out_frame.fd = buffer->getPrivateBuffer()->handle;

    capinitinfo.port = (enum disp_capture_port)port;

    /* hardware constraints, only supports YUV444 and RGB888 input.
     * when the device outputs, DEP (FMT) is used to convert the data,
     * so the front-end data can be output normally.
     */
    if ((devinfo.format == DISP_CSC_TYPE_YUV420 || devinfo.format == DISP_CSC_TYPE_YUV422)
        && capinitinfo.port == DISP_CAPTURE_AFTER_DEP)
        std::cerr << "Capture: hardware limitation error, when the output device format is YUV420/422,"
            "please set port=0" << std::endl;

    if (captureStart(mDispId, &capinitinfo) != 0) {
        std::cerr << "Capture: captureStart error" << std::endl;
        return -1;
    }

    if (captureCommit2(mDispId, &capinfo) != 0) {
        std::cerr << "Capture: captureCommit2 error" << std::endl;
        captureStop(mDispId);
        return -1;
    }

    // Wait for a sufficient amount of time to ensure that the hardware has finished !
    usleep(1000 * 100);

    captureStop(mDispId);

    dumpRawBuffer(path, capinfo.out_frame.fd, capinfo.out_frame.size[0].width, capinfo.out_frame.size[0].height,
                  capinfo.out_frame.format);

    return 0;
}

#else

int Capture::doCapture(const char* path, int port, int w, int h)
{

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
    std::string instance = std::string(AidlDispConfig::descriptor) + "/default";
    std::shared_ptr<AidlDispConfig> service = AidlDispConfig::fromBinder(
            ndk::SpAIBinder(AServiceManager_waitForService(instance.c_str())));
    if (!service) {
        fprintf(stderr, "can't get AIDL service IDisplayConfig2\n");
        return -1;
    }

    if (w == 0 || h == 0) {
        DrmConnectorInfo info;
        auto status = service->getConnectorInfo(0, &info);
        if (!status.isOk()) {
            fprintf(stderr, "writeback failed, can not get connector info");
            return -1;
        }

        for (unsigned int i = 0; i < info.supportedModes.size(); i++) {
            const DrmModeInfo& mode = info.supportedModes[i];
            if (mode.id == info.currentModeId) {
                w = mode.hdisplay;
                h = mode.vdisplay;
                break;
            }
        }
        if (w == 0 || h == 0) {
            fprintf(stderr, "writeback failed, can not get connector info");
            return -1;
        }
    }

    android::sp<android::GraphicBuffer> writebackBuffer =
            new android::GraphicBuffer(w, h, HAL_PIXEL_FORMAT_BGRA_8888,
                                       GRALLOC_USAGE_HW_2D | GRALLOC_USAGE_SW_WRITE_OFTEN |
                                               GRALLOC_USAGE_SW_READ_OFTEN);
    int status = -1;
    ::aidl::android::hardware::common::NativeHandle aidlBuffer =
            ::android::dupToAidl(writebackBuffer->getNativeBuffer()->handle);
    auto ipcstatus = service->writeback(mDispId, port, aidlBuffer, &status);
    if (!ipcstatus.isOk()) {
        fprintf(stderr, "writeback failed %s", ipcstatus.getDescription().c_str());
        return -1;
    }

#else
    android::sp<IDisplayConfig> service = IDisplayConfig::getService();
    if (service == nullptr) {
        fprintf(stderr, "can't get IDisplayConfig service\n");
        return -1;
    }

    if (w == 0 || h == 0) {
        int err = 0;
        DrmConnectorInfo info;
        mDisplayConfig->getConnectorInfo(display,
                                         [&](int32_t error, const DrmConnectorInfo& cinfo) {
                                             err = error;
                                             info = cinfo;
                                         });
        if (err != 0) {
            fprintf(stderr, "writeback failed, can not get connector info");
            return -1;
        }

        for (unsigned int i = 0; i < info.supportedModes.size(); i++) {
            const DrmModeInfo& mode = info.supportedModes[i];
            if (mode.id == info.currentModeId) {
                w = mode.hdisplay;
                h = mode.vdisplay;
                break;
            }
        }
        if (w == 0 || h == 0) {
            fprintf(stderr, "writeback failed, can not get connector info");
            return -1;
        }
    }

    android::sp<android::GraphicBuffer> writebackBuffer =
            new android::GraphicBuffer(w, h, HAL_PIXEL_FORMAT_BGRA_8888,
                                       GRALLOC_USAGE_HW_2D | GRALLOC_USAGE_SW_WRITE_OFTEN |
                                               GRALLOC_USAGE_SW_READ_OFTEN);

    ::android::hardware::hidl_handle handle(writebackBuffer->getNativeBuffer()->handle);
    int status = service->writeback(mDispId, port, handle);
#endif

    if (status == 0) {
        fprintf(stdout, "writeback success ...\n");
        void* rawdat;
        if (writebackBuffer->lock(GRALLOC_USAGE_SW_READ_OFTEN, &rawdat) != android::OK) {
            std::cerr << "GraphicBuffer lock failed !" << std::endl;
            return -1;
        }

        if (strstr(path, ".png") != nullptr) {
            // convert ARGB to ABGR
            int bytestride = writebackBuffer->getStride() * 4;
            uint8_t* abgr = (uint8_t*)malloc(bytestride * h);
            libyuv::ARGBToABGR((const uint8_t*)rawdat, bytestride, abgr, bytestride,
                               writebackBuffer->getStride(), h);
            // save ABGR to png image
            if (Capture::savepng(path, writebackBuffer->getStride(), h, abgr) != 0)
                std::cerr << "Capture: savepng return failed !" << std::endl;
            free(abgr);
        } else {
            int fd = open(path, O_RDWR | O_CREAT, 0644);
            if (fd < 0) {
                std::cerr << "Capture: open failed: " << path << std::endl;
                return -1;
            }
            int size = writebackBuffer->getStride() * h * 4;
            int ret = write(fd, rawdat, size);
            if (ret != size)
                std::cerr << "Capture: dumpBuffer error: buffer size " << size << " writed size "
                          << ret << std::endl;
            std::cerr << "Capture buffer: " << writebackBuffer->getStride() << "x"
                      << writebackBuffer->getHeight() << std::endl;
            close(fd);
        }
        writebackBuffer->unlock();
        return 0;
    }

    return -1;
}

#endif

int Capture::savepng(const char* path, int width, int height, const uint8_t *data)
{
    FILE *png_file = fopen(path, "wb");
    if (!png_file) {
        return -1;
    }

    png_struct *png_ptr = png_create_write_struct(png_get_libpng_ver(NULL), NULL, NULL, NULL);
    if (!png_ptr) {
        fclose(png_file);
        return -1;
    }

    png_info *info_ptr = png_create_info_struct(png_ptr);
    if (!info_ptr) {
        fclose(png_file);
        png_destroy_write_struct(&png_ptr, (png_infopp)NULL);
        return -1;
    }

    /* setjmp() must be called in every function that calls a PNG-reading libpng function */
    if (setjmp(png_jmpbuf(png_ptr))) {
        fclose(png_file);
        png_destroy_write_struct(&png_ptr, &info_ptr);
        return -1;
    }

    /* initialize the png structure */
    png_init_io(png_ptr, png_file);

    /* we're going to write more or less the same PNG as the input file */
    int color_type = PNG_COLOR_TYPE_RGB_ALPHA;
    const int bit_depth = 8;

    png_set_IHDR(png_ptr, info_ptr, width, height, bit_depth, color_type,
            PNG_INTERLACE_NONE,
            PNG_COMPRESSION_TYPE_BASE,
            PNG_FILTER_TYPE_BASE);
    /* write the file header information */
    png_write_info(png_ptr, info_ptr);

    /* encoder image data */
    const int channels = 4;
    uint32_t row_bytes = width * channels * (bit_depth / 8);

    for (int i = 0; i < height; i++) {
        uint8_t* row = (uint8_t*)(data + row_bytes * i);
        png_write_row(png_ptr, row);
    }

    /* write the additional chunks to the PNG file (not really needed) */
    png_write_end (png_ptr, info_ptr);

    /* clean up after the write, and free any memory allocated */
    png_destroy_write_struct (&png_ptr, &info_ptr);

    fclose(png_file);

    return 0;
}

} // namespace sunxi

int captureDisplayOutput(int disp, int port, int w, int h, const char* path) {
    sunxi::Capture capture(disp);
    return capture.doCapture(path, port, w, h);
}


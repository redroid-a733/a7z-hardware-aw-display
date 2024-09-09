/*
 * Copyright 2021 Allwinnertech Co., Ltd.
 * Author: Yajiaz <yajianz@allwinnertech.com>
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

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utils/String8.h>
#include <ui/GraphicBuffer.h>
#include <hardware/graphics-sunxi.h>
#include <hardware/gralloc1.h>

#include "Engine.h"
#include "EGLNativeBufferCache.h"
#include "private_handle.h"

#include "config.h"
#include "utils.h"
#include "shader.h"
#include "options.h"

struct TraceInfo {
    const sunxi::TestInfo* tinfo;
    double start;
    double end;
    double RealRunningTime;
    int totalFrameCount;
    double fps;
};

double getNowTimeInUsec();
void profile(TraceInfo& trace, const char* fname);
void dumpVideoBuffer(const char* name, buffer_handle_t buffer);
sunxi::EGLNativeBuffer* createInputTexture(const sunxi::InputProperty& desc);
sunxi::EGLNativeBuffer* createOutputClient(const sunxi::OutputProperty& desc);

// default test time 1 sec
static const double UsecPerSecond = 1000 * 1000;
static double defaultTimeoutUsec = (1 * UsecPerSecond );
static double defaultVsyncPeriod = (UsecPerSecond / 60);

static const int TextureFormat = HAL_PIXEL_FORMAT_AW_NV12;
static sunxi::EGLNativeBufferCache EglImageCache;
static android::sp<android::GraphicBuffer> GraphicBufferCaches[2];

#define ALIGN4PIXEL(x) (x = (x & (~0x3)))

int main(int argc, char** argv)
{
    params_t param;
    parse_options(argc, argv, &param);

    if (!param.config) {
        printf("no input texture config file, stop!\n");
        exit(1);
    }

    // pick a testcase
    sunxi::Config config(param.config);
    config.init();
    const std::vector<sunxi::TestInfo*>& testCaseList = config.getTestInfos();
    const sunxi::TestInfo* test = config.queryTestInfo(param.testCase);

    if (test == nullptr)
        test = testCaseList[0];

    // init render engine
    sunxi::Engine* engine = new sunxi::Engine();
    engine->initialize();
    int err = engine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        printf("Link shader program failed!\n");
        exit(1);
    }
    android::String8 info = sunxi::EGLUtils::printGLInfo();
    printf("OpenGL ES info:\n%s\n", info.c_str());

    // create texture and output buffer
    auto texture = createInputTexture(test->input);

    sunxi::OutputProperty property;
    switch (param.output) {
        case OutputSizeFromConfigFile:
            property = test->output;
            break;
        case OutputSizeApproximateInput:
            property = test->output;
            property.Size.width  = (int)(ceil((test->input.Crop.right  - test->input.Crop.left)* .95f));
            property.Size.height = (int)(ceil((test->input.Crop.bottom - test->input.Crop.top )* .95f));
            ALIGN4PIXEL(property.Size.width);
            ALIGN4PIXEL(property.Size.height);
            break;
        case OutputSize320x180:
            property = test->output;
            property.Size.width  = 320;
            property.Size.height = 180;
            break;
        case OutputSize640x480:
            property = test->output;
            property.Size.width  = 640;
            property.Size.height = 480;
            break;
        case OutputSize320x240:
            property = test->output;
            property.Size.width  = 320;
            property.Size.height = 240;
            break;
        default:
            property = test->output;
            break;
    }
    auto output  = createOutputClient(property);

    TraceInfo trace;
    trace.tinfo = test;
    trace.start = getNowTimeInUsec();
    trace.totalFrameCount = 0;
    trace.RealRunningTime = 0;

    if (param.period > 0)
        defaultTimeoutUsec = param.period * UsecPerSecond;
    if (param.fps != 0)
        defaultVsyncPeriod = UsecPerSecond / param.fps;

    double lastFrameTime = 0.0;

    while (true) {

        lastFrameTime = getNowTimeInUsec();

        engine->makeCurrent(false);
        engine->bindExternalTexture(texture);
        engine->bindFramebuffer(output);
        engine->setViewport(0, 0, output->getWidth(), output->getHeight());
        engine->blit();
        engine->swapBuffer();

        double now = getNowTimeInUsec();
        trace.RealRunningTime += (now - lastFrameTime);
        trace.totalFrameCount++;

        if ((now >= trace.start + defaultTimeoutUsec) || (param.mode == VERIFY_RENDER_OUTPUT))
            break;

        if (param.mode == FIXED_FRAME_RATE) {
            if (now - lastFrameTime < defaultVsyncPeriod) {
                int timeout = (int)(defaultVsyncPeriod - (now - lastFrameTime));
                usleep(timeout);
            }
        }
    }

    trace.end = getNowTimeInUsec();
    double totalTime = trace.end - trace.start;
    double period    = totalTime / trace.totalFrameCount;
    double fps       = UsecPerSecond / period;
    printf("Render totalTime = %f msc\n", totalTime/1000);
    printf("             fps = %f Hz\n",  fps);
    printf("          period = %f msc\n", period/1000);
    printf("RealTimePerFrame = %f msc\n", (trace.RealRunningTime/trace.totalFrameCount)/1000);
    printf(" totalFrameCount = %d\n",     trace.totalFrameCount);

    dumpVideoBuffer("src", texture->graphicBuffer()->getNativeBuffer()->handle);
    dumpVideoBuffer("dst",  output->graphicBuffer()->getNativeBuffer()->handle);

    if (param.profile)
        profile(trace, param.profile);


    EglImageCache.clear();
    GraphicBufferCaches[0] = nullptr;
    GraphicBufferCaches[1] = nullptr;

    return 0;
}

double getNowTimeInUsec()
{
    struct timeval tmp;
    gettimeofday(&tmp, NULL);
    double time = tmp.tv_usec + tmp.tv_sec * 1000000.0;
    return time;
}

static void copyImage(void *vaddr, int bufsize, const char* img)
{
    struct stat statbuff;
    if (stat(img, &statbuff) < 0) {
        printf("can not find the image file: %s\n", img);
        return;
    }

    int size = statbuff.st_size;
    int fd = open(img, O_RDONLY, 0);
    if (fd == -1) {
        printf("Could not open image, %s(%d)\n", strerror(errno), errno);
        return;
    }

    void* src = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0);
    if (src == MAP_FAILED) {
        printf("mmap failed: %sn", strerror(errno));
        close(fd);
        return;
    }

    printf("copyImage: %d\n", std::min(size, bufsize));
    memcpy(vaddr, src, std::min(size, bufsize));
    munmap(src, size);
    close(fd);
}

static void copyImageDmabuf(int dmabuf_fd, int bufsize, const char* img)
{
    void* vaddr = mmap(NULL, bufsize, PROT_READ|PROT_WRITE, MAP_SHARED, dmabuf_fd, 0);
    if (vaddr == MAP_FAILED) {
        printf("mmap dma-buf failed: %s\n", strerror(errno));
        return;
    }

    struct stat statbuff;
    if (stat(img, &statbuff) < 0) {
        printf("can not find the image file: %s\n", img);
        return;
    }

    int size = statbuff.st_size;
    int fd = open(img, O_RDONLY, 0);
    if (fd == -1) {
        printf("Could not open image, %s(%d)\n", strerror(errno), errno);
        return;
    }

    void* src = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0);
    if (src == MAP_FAILED) {
        printf("mmap failed: %s\n", strerror(errno));
        close(fd);
        return;
    }

    printf("copyImageDmabuf: %d\n", std::min(size, bufsize));
    memcpy(vaddr, src, std::min(size, bufsize));
    munmap(vaddr, bufsize);
    munmap(src, size);
    close(fd);
}

int setupTextureImage(android::sp<android::GraphicBuffer>& texture, const char* img)
{
    char* buf = nullptr;
    android::status_t err = texture->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&buf));
    if (err != 0) {
        fprintf(stderr, "texture->lock(...) failed: %d\n", err);

        private_handle_t* phandle =
            (private_handle_t *)texture->getNativeBuffer()->handle;
        int size = texture->getHeight() * texture->getStride() * android::bytesPerPixel(texture->getPixelFormat());
        copyImageDmabuf(phandle->share_fd, size, img);

        return -1;
    }

    private_handle_t* phandle =
        (private_handle_t *)texture->getNativeBuffer()->handle;
    copyImage(buf, phandle->size, img);

    err = texture->unlock();
    if (err != 0) {
        fprintf(stderr, "texture->unlock() failed: %d\n", err);
        return -1;
    }

    return 0;
}

void dumpVideoBuffer(const char* name, buffer_handle_t buffer)
{
    if (buffer == nullptr)
        return;

    private_handle_t* phandle = (private_handle_t *)buffer;
    char path[128] = {0};

    sprintf(path, "/data/%s_gpudump_%s_%d(%d)x%d.yuv",
            name,
            getHalPixelFormatString(phandle->format),
            phandle->width,
            phandle->stride,
            phandle->height);

    dumpBuffer(buffer, path);
    printf("dump video buffer: %s\n", path);
}

sunxi::EGLNativeBuffer* createInputTexture(const sunxi::InputProperty& desc)
{
    const int GraphicBufferUsage = android::GraphicBuffer::USAGE_HW_TEXTURE |
        android::GraphicBuffer::USAGE_HW_VIDEO_ENCODER |
        android::GraphicBuffer::USAGE_SW_WRITE_RARELY |
        android::GraphicBuffer::USAGE_HW_2D |
        GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER |
        AHARDWAREBUFFER_USAGE_VIDEO_ENCODE;

    int afbcUsage = desc.Compress ? GRALLOC_USAGE_AFBC_MODE : 0;

    android::sp<android::GraphicBuffer> texture =
        new android::GraphicBuffer(
                desc.Size.width,
                desc.Size.height,
                desc.PixelFormat,
                GraphicBufferUsage | afbcUsage);

    if (texture == nullptr) {
        printf("Allocate GraphicBuffer failed, OOM ?!\n");
        return nullptr;
    }

    setupTextureImage(texture, desc.FileName.c_str());
    //sunxi::EGLNativeBuffer* img = EglImageCache.wrap(texture->getNativeBuffer()->handle);
    sunxi::EGLNativeBuffer* img = EglImageCache.wrap(texture);
    img->setTextureCrop(desc.Crop);

    GraphicBufferCaches[0] = texture;
    return img;
}

sunxi::EGLNativeBuffer* createOutputClient(const sunxi::OutputProperty& desc)
{
    if (desc.PixelFormat != TextureFormat)
        printf("Ouput buffer PixelFormat=%d\n", desc.PixelFormat);

    const int OutputBufferUsage = android::GraphicBuffer::USAGE_HW_TEXTURE |
        android::GraphicBuffer::USAGE_SW_WRITE_RARELY | android::GraphicBuffer::USAGE_HW_2D;

    android::sp<android::GraphicBuffer> output =
        new android::GraphicBuffer(
                desc.Size.width,
                desc.Size.height,
                desc.PixelFormat,
                OutputBufferUsage);

    if (output == nullptr) {
        printf("Allocate GraphicBuffer failed, OOM ?!\n");
        return nullptr;
    }

    //sunxi::EGLNativeBuffer* img = EglImageCache.wrap(output->getNativeBuffer()->handle);
    sunxi::EGLNativeBuffer* img = EglImageCache.wrap(output);

    GraphicBufferCaches[1] = output;
    return img;
}

void profile(TraceInfo& trace, const char* fname)
{
    int fd = open(fname, O_RDWR|O_CREAT, 0644);
    if (fd < 0) {
        printf("open failed: %s\n", fname);
        return;
    }

    double totalTime = trace.end - trace.start;
    double period    = totalTime / trace.totalFrameCount;
    double fps       = UsecPerSecond / period;

    char* str = (char*)malloc(512);
    char* ptr = str;

    ptr += sprintf(ptr, " RendertotalTime = %f msc\n", totalTime/1000);
    ptr += sprintf(ptr, "             fps = %f Hz\n",  fps);
    ptr += sprintf(ptr, "          period = %f msc\n", period/1000);
    ptr += sprintf(ptr, "RealTimePerFrame = %f msc\n", (trace.RealRunningTime/trace.totalFrameCount)/1000);
    ptr += sprintf(ptr, " totalFrameCount = %d\n",     trace.totalFrameCount);

    write(fd, str, strlen(str));
    close(fd);
}

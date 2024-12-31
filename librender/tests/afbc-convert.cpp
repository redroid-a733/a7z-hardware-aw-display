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
#include <sys/stat.h>
#include <unistd.h>
#include <sys/types.h>
#include <utils/String8.h>
#include <ui/GraphicBuffer.h>
#include <ui/Rect.h>
#include <hardware/graphics-sunxi.h>
#include <hardware/gralloc1.h>

#include <gui/ISurfaceComposer.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <cstdio>
#include <cstdlib>

#include "Engine.h"
#include "EGLNativeBufferCache.h"
#include "private_handle.h"

#include "system/graphics-base-v1.0.h"
#include "utils.h"
#include "shader.h"

/*
 * afbc convert: convert rgb/rgba image to afbc yuv420
 */

static float scale_[2]   = {1.0f, 1.0f};
static int BufferWidht_  = 1920;
static int BufferHeight_ = 1088;
static int OutputFormat_ = HAL_PIXEL_FORMAT_YV12;
static int textureWidth   = 1920;
static int textureHeight  = 1080;

// source buffer with cpu write mask
const int sourceImageUsage = android::GraphicBuffer::USAGE_SW_WRITE_OFTEN |
                             android::GraphicBuffer::USAGE_HW_TEXTURE |
                             android::GraphicBuffer::USAGE_HW_RENDER;

// usage to allocate yuv4:2:0 afbc buffer
const int afbcSurfaceUsage = android::GraphicBuffer::USAGE_HW_TEXTURE |
                             android::GraphicBuffer::USAGE_HW_RENDER |
                             GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER | GRALLOC_USAGE_PRIVATE_2;

static android::sp<android::GraphicBuffer> textureBuffer;
static android::sp<android::GraphicBuffer> outputSurface;

// input file format: RGBA_8888 or RGB_888
static int sourceImageFormat = HAL_PIXEL_FORMAT_RGB_888;
static std::string sourceImageFile = "/data/test.rgba";
static std::string outputFileName  = "filename";

// copy inmage file into texture buffer
static void fillInputBuffer(void* vaddr, int bufsize, const char* img)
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

static bool setupRGBATexSurface()
{
    textureBuffer = new android::GraphicBuffer(textureWidth, textureHeight, sourceImageFormat,
                                               sourceImageUsage);

    printf("RGBA Texture GraphicBuffer LayerCount: %d\n", textureBuffer->getLayerCount());
    dumpBufferHandleInfo(textureBuffer->getNativeBuffer()->handle);

    char* buf = NULL;
    android::status_t err = textureBuffer->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&buf));
    if (err != 0) {
        fprintf(stderr, "textureBuffer->lock(...) failed: %d\n", err);
        return false;
    }

    int bytePerPixel = sourceImageFormat == HAL_PIXEL_FORMAT_RGB_888 ? 3 : 4;
    fillInputBuffer(buf, textureWidth * textureHeight * bytePerPixel, sourceImageFile.c_str());

    err = textureBuffer->unlock();
    if (err != 0) {
        fprintf(stderr, "textureBuffer->unlock() failed: %d\n", err);
        return false;
    }

    return true;
}

using ::android::IBinder;
using ::android::Surface;
using ::android::SurfaceControl;
using ::android::SurfaceComposerClient;
using Transaction = ::android::SurfaceComposerClient::Transaction;

android::sp<SurfaceComposerClient> mFlinger;
android::sp<SurfaceControl> mSurfaceControl;
android::sp<Surface> mSurface;
int mCurrentSlot;
std::map<int, android::sp<android::GraphicBuffer>> mSlotMap;

void asTransaction(const std::function<void(Transaction&)>& exec)
{
    Transaction t;
    exec(t);
    t.apply(true);
}

int dequeueBuffer(const android::sp<android::IGraphicBufferProducer>& producer, int w, int h)
{
    int slot = -1;
    android::sp<android::Fence> fence;
    uint64_t age;
    android::FrameEventHistoryDelta timestamps;

    const android::status_t dequeueResult =
        producer->dequeueBuffer(&slot, &fence, w, h, OutputFormat_,
                afbcSurfaceUsage, &age, &timestamps);

    if (dequeueResult == android::IGraphicBufferProducer::BUFFER_NEEDS_REALLOCATION) {
        android::sp<android::GraphicBuffer> newBuf;
        producer->requestBuffer(slot, &newBuf);
        mSlotMap[slot] = newBuf;
    }

    if ((slot == -1) || mSlotMap[slot].get() == nullptr) {
        printf("dequeueBuffer error!\n");
        return -1;
    }

    return slot;
}

int queueBuffer(const android::Rect& crop)
{
    const auto producer = mSurfaceControl->getIGraphicBufferProducer();

    const auto displayTime = systemTime() + milliseconds_to_nanoseconds(100);
    android::IGraphicBufferProducer::QueueBufferInput input(
            /*timestamp=*/displayTime, /*isAutoTimestamp=*/false, HAL_DATASPACE_UNKNOWN,
            /*crop=android::Rect::EMPTY_RECT*/ crop, NATIVE_WINDOW_SCALING_MODE_SCALE_TO_WINDOW,
            /*transform=*/0, android::Fence::NO_FENCE);
    input.setSurfaceDamage(android::Region::INVALID_REGION);
    android::IGraphicBufferProducer::QueueBufferOutput output;
    producer->queueBuffer(mCurrentSlot, input, &output);

    return 0;
}

static void createOutputSurface(int w, int h)
{
    mFlinger = new SurfaceComposerClient();
    mSurfaceControl = mFlinger->createSurface(android::String8("afbc-surface"), w, h, OutputFormat_, 0);

    mSurface = mSurfaceControl->getSurface();

    asTransaction([&](Transaction& t) {
        t.setLayer(mSurfaceControl, INT32_MAX - 4)
                .setPosition(mSurfaceControl, 0, 0)
                .setMatrix(mSurfaceControl, scale_[0], 0, 0, scale_[1]);
    });
}

static bool setupClientTarget(int)
{
    int w = BufferWidht_;
    int h = BufferHeight_;

    createOutputSurface(w, h);

    const auto producer = mSurfaceControl->getIGraphicBufferProducer();
    const android::sp<android::IProducerListener> stubListener(new android::StubProducerListener);
    android::IGraphicBufferProducer::QueueBufferOutput queueBufferOutput;
    producer->connect(stubListener, NATIVE_WINDOW_API_EGL, true, &queueBufferOutput);

    int slot = dequeueBuffer(producer, w, h);
    if (slot >= 0) {
        mCurrentSlot = slot;
        outputSurface = mSlotMap[mCurrentSlot];
        dumpBufferHandleInfo(outputSurface->getNativeBuffer()->handle);
    }

    return true;
}

void dumpGraphicBuffer(const char* name, buffer_handle_t buffer)
{
    if (buffer == nullptr)
        return;

    private_handle_t* phandle = (private_handle_t*)buffer;
    char path[128] = {0};

    sprintf(path, "/data/%s_gpudump_%s_%dx%d.dat", name, getHalPixelFormatString(phandle->format), phandle->width,
            phandle->height);

    dumpBuffer(buffer, path);
    printf("dump video buffer: %s\n", path);
}

static void parseOptions(int argc, char** argv);

// Usage: afbc-convert <RGB/RGBA> [P010] <filename>
//        convert YUV420 or P010 AFBC stream data from RGB/RGBA input
int main(int argc, char** argv)
{
    parseOptions(argc, argv);

    scale_[0] = 1200.0f / BufferWidht_;
    scale_[1] = 1920.0f / BufferHeight_;

    sunxi::EGLNativeBufferCache Cache;
    sunxi::Engine* engine = new sunxi::Engine();

    engine->initialize();
    int err = engine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        printf("Link shader program failed!\n");
        exit(1);
    }

    android::String8 info = sunxi::EGLUtils::printGLInfo();
    printf("OpenGL ES info:\n%s\n", info.c_str());

    setupRGBATexSurface();
    setupClientTarget(HAL_PIXEL_FORMAT_YV12);

    sunxi::EGLNativeBuffer* buffer = Cache.wrap(textureBuffer);
    sunxi::EGLNativeBuffer* client = Cache.wrap(outputSurface);

    engine->makeCurrent(false);
    engine->bindExternalTexture(buffer);
    engine->bindFramebuffer(client);
    engine->setViewport(0, 0, client->getWidth(), client->getHeight());
    engine->blit();
    engine->swapBuffer();

    usleep(1000 * 3000);

    //android::Rect crop{BufferWidht_/2, BufferHeight_};
    queueBuffer(android::Rect::EMPTY_RECT);

    dumpGraphicBuffer("src", textureBuffer->getNativeBuffer()->handle);
    dumpGraphicBuffer("dst", outputSurface->getNativeBuffer()->handle);

    printf("Input Enter to stop: \n");
    getchar();

    return 0;
}

static void usage(const char* cmd)
{
    fprintf(stderr, "usage: %s -i filename -f <RGB/RGBA> -s wxh -t <YUV/P010> -o wxh output-filename\n", cmd);
    fprintf(stderr,
            "options include:\n"
            "  -i filename  source filename to convert from\n"
            "  -f RGB/RGBA  source data pixel format, RGB24 or RGBA32\n"
            "  -t YUV/P010  output pixel format, YUV420 8bit or P010\n"
            "  -s wxh       source image size in pixel\n"
            "  -o wxh       output image size in pixel\n");
}

static void parseOptions(int argc, char** argv)
{
    if (argc == 2 && 0 == strcmp(argv[1], "--help")) {
        usage(argv[0]);
        exit(0);
    }

    while (1) {
        int c = getopt(argc, argv, "i:f:t:s:o:");

        if (c < 0) {
            if (optind < argc) {
                outputFileName = argv[optind];
            }
            break;
        }

        switch (c) {
            case 'i':
                sourceImageFile = optarg;
                break;
            case 'f':
                if (!strcmp( "RGB", optarg)) sourceImageFormat = HAL_PIXEL_FORMAT_RGB_888;
                if (!strcmp("RGBA", optarg)) sourceImageFormat = HAL_PIXEL_FORMAT_RGBA_8888;
                break;
            case 't':
                if (!strcmp( "YUV", optarg)) OutputFormat_ = HAL_PIXEL_FORMAT_YV12;
                if (!strcmp("P010", optarg)) OutputFormat_ = HAL_PIXEL_FORMAT_YCBCR_P010;
                break;
            case 's':
                if (sscanf(optarg, "%dx%d", &textureWidth, &textureHeight) != 2) {
                    usage(argv[0]);
                    exit(1);
                }
                break;
            case 'o':
                if (sscanf(optarg, "%dx%d", &BufferWidht_, &BufferHeight_) != 2) {
                    usage(argv[0]);
                    exit(1);
                }
                break;
            default:
                usage(argv[0]);
                exit(1);
                break;
        }
    }
}

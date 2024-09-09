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
#include <utils/String8.h>
#include <ui/GraphicBuffer.h>
#include <hardware/graphics-sunxi.h>

#include "Engine.h"
#include "EGLNativeBufferCache.h"
#include "private_handle.h"

#include "utils.h"
#include "shader.h"

const int yuvTexWidth = 640;
const int yuvTexHeight = 480;
const int sourceImageUsage =
        android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER;
const int yuvTexUsage =
        android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER | GRALLOC_USAGE_PRIVATE_2;
//const int yuvTexFormat = HAL_PIXEL_FORMAT_YV12;
//const int yuvTexFormat = HAL_PIXEL_FORMAT_YCrCb_420_SP;
const int yuvTexFormat = HAL_PIXEL_FORMAT_AW_NV12;
const int yuvTexOffsetY = 0;
const bool yuvTexSameUV = false;

static android::sp<android::GraphicBuffer> yuvTexBuffer;
static android::sp<android::GraphicBuffer> yuvClient;

bool setupYuvTexSurface()
{
    int blockWidth  = yuvTexWidth  > 16 ? yuvTexWidth  / 16 : 1;
    int blockHeight = yuvTexHeight > 16 ? yuvTexHeight / 16 : 1;

    yuvTexBuffer = new android::GraphicBuffer(yuvTexWidth, yuvTexHeight, yuvTexFormat,
            yuvTexUsage);

    printf("YUV GraphicBuffer LayerCount: %d\n", yuvTexBuffer->getLayerCount());
    dumpBufferHandleInfo(yuvTexBuffer->getNativeBuffer()->handle);

    int yuvTexStrideY = yuvTexBuffer->getStride();
    int yuvTexOffsetV = yuvTexStrideY * yuvTexHeight;
    int yuvTexStrideV = (yuvTexStrideY/2 + 0xf) & ~0xf;
    int yuvTexOffsetU = yuvTexOffsetV + yuvTexStrideV * yuvTexHeight/2;
    int yuvTexStrideU = yuvTexStrideV;

    char* buf = NULL;
    android::status_t err = yuvTexBuffer->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&buf));
    if (err != 0 || !buf) {
        fprintf(stderr, "yuvTexBuffer->lock(...) failed: %d\n", err);
        return false;
    }

    for (int x = 0; x < yuvTexWidth; x++) {
        for (int y = 0; y < yuvTexHeight; y++) {
            int parityX = (x / blockWidth) & 1;
            int parityY = (y / blockHeight) & 1;
            unsigned char intensity = (parityX ^ parityY) ? 63 : 191;
            buf[yuvTexOffsetY + (y * yuvTexStrideY) + x] = intensity;
            if (x < yuvTexWidth / 2 && y < yuvTexHeight / 2) {
                buf[yuvTexOffsetU + (y * yuvTexStrideU) + x] = intensity;
                if (yuvTexSameUV) {
                    buf[yuvTexOffsetV + (y * yuvTexStrideV) + x] = intensity;
                } else if (x < yuvTexWidth / 4 && y < yuvTexHeight / 4) {
                    buf[yuvTexOffsetV + (y*2 * yuvTexStrideV) + x*2 + 0] =
                        buf[yuvTexOffsetV + (y*2 * yuvTexStrideV) + x*2 + 1] =
                        buf[yuvTexOffsetV + ((y*2+1) * yuvTexStrideV) + x*2 + 0] =
                        buf[yuvTexOffsetV + ((y*2+1) * yuvTexStrideV) + x*2 + 1] = intensity;
                }
            }
        }
    }

    err = yuvTexBuffer->unlock();
    if (err != 0) {
        fprintf(stderr, "yuvTexBuffer->unlock() failed: %d\n", err);
        return false;
    }

    return true;
}

static bool setupRGBATexSurface()
{
    int blockWidth  = yuvTexWidth  > 16 ? yuvTexWidth  / 16 : 1;
    int blockHeight = yuvTexHeight > 16 ? yuvTexHeight / 16 : 1;

    yuvTexBuffer = new android::GraphicBuffer(yuvTexWidth, yuvTexHeight, HAL_PIXEL_FORMAT_RGBA_8888,
            sourceImageUsage);

    printf("RGBA GraphicBuffer LayerCount: %d\n", yuvTexBuffer->getLayerCount());
    dumpBufferHandleInfo(yuvTexBuffer->getNativeBuffer()->handle);

    char* buf = NULL;
    android::status_t err = yuvTexBuffer->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&buf));
    if (err != 0) {
        fprintf(stderr, "yuvTexBuffer->lock(...) failed: %d\n", err);
        return false;
    }

    unsigned int stride = yuvTexWidth * 4;
    for (int y = 0; y < yuvTexHeight; y++) {
        unsigned int index = 0;
        for (int x = 0; x < yuvTexWidth; x++) {
            int parityX = (x / blockWidth)  & 1;
            int parityY = (y / blockHeight) & 1;
            unsigned char intensity = (parityX ^ parityY) ? 63 : 191;
            buf[index+0] = intensity;
            buf[index+1] = intensity;
            buf[index+2] = 0;
            buf[index+3] = 0xff;

            index += 4;
        }
        buf += stride;
    }

    err = yuvTexBuffer->unlock();
    if (err != 0) {
        fprintf(stderr, "yuvTexBuffer->unlock() failed: %d\n", err);
        return false;
    }

    return true;
}

static bool setupClientTarget(int format)
{
    yuvClient = new android::GraphicBuffer(yuvTexWidth / 2, yuvTexHeight / 2,
            format,
            yuvTexUsage);

    printf("Client GraphicBuffer LayerCount: %d\n", yuvTexBuffer->getLayerCount());
    dumpBufferHandleInfo(yuvClient->getNativeBuffer()->handle);

    return true;
}

void dumpVideoBuffer(const char* name, buffer_handle_t buffer)
{
    if (buffer == nullptr)
        return;

    private_handle_t* phandle = (private_handle_t *)buffer;
    char path[128] = {0};

    sprintf(path, "/data/%s_gpudump_%s_%dx%d.dat",
            name,
            getHalPixelFormatString(phandle->format),
            phandle->width,
            phandle->height);

    dumpBuffer(buffer, path);
    printf("dump video buffer: %s\n", path);
}

int main(int argc, char** argv)
{
    bool yuvRender = false;
    bool clientTyp = false;
    if (argc > 1 && !strcmp(argv[1], "iy")) {
        yuvRender = true;
        printf("Test yuv texture!\n");
    }

    if (argc > 2 && !strcmp(argv[2], "oy")) {
        clientTyp = true;
        printf("Test yuv target!\n");
    }

    sunxi::EGLNativeBufferCache Cache;
    sunxi::Engine* engine = new  sunxi::Engine();

    engine->initialize();
    int err = engine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        printf("Link shader program failed!\n");
        exit(1);
    }

    android::String8 info = sunxi::EGLUtils::printGLInfo();
    printf("OpenGL ES info:\n%s\n", info.c_str());

    if (yuvRender) {
        if (!setupYuvTexSurface()) {
            printf("setupYuvTexSurface failed!\n");
            exit(1);
        }
    } else
        setupRGBATexSurface();

    setupClientTarget(clientTyp ? HAL_PIXEL_FORMAT_AW_NV12 : HAL_PIXEL_FORMAT_RGBA_8888);

    //sunxi::EGLNativeBuffer* buffer = Cache.wrap(yuvTexBuffer->getNativeBuffer()->handle);
    //sunxi::EGLNativeBuffer* client = Cache.wrap(yuvClient->getNativeBuffer()->handle);
    sunxi::EGLNativeBuffer* buffer = Cache.wrap(yuvTexBuffer);
    sunxi::EGLNativeBuffer* client = Cache.wrap(yuvClient   );

    engine->makeCurrent(false);
    engine->bindExternalTexture(buffer);
    engine->bindFramebuffer(client);
    engine->setViewport(0, 0, client->getWidth(), client->getHeight());
    engine->blit();
    engine->swapBuffer();

    usleep(1000 * 3000);
    dumpVideoBuffer("src", yuvTexBuffer->getNativeBuffer()->handle);
    dumpVideoBuffer("dst", yuvClient->getNativeBuffer()->handle);

    return 0;
}




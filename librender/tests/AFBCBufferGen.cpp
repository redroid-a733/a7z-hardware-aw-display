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

#include <hardware/graphics-sunxi.h>
#include <hardware/gralloc1.h>
#include <stdio.h>
#include <ui/GraphicBuffer.h>
#include <ui/Rect.h>
#include <utils/String8.h>
#include <cstdlib>

#include "Engine.h"
#include "EGLNativeBufferCache.h"
#include "private_handle.h"

#include "AFBCBufferGen.h"
#include "shader.h"
#include "utils.h"

namespace sunxi {

// source buffer with cpu write mask
const int sourceImageUsage = android::GraphicBuffer::USAGE_SW_WRITE_OFTEN |
        android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER;

const int afbcSurfaceUsage = android::GraphicBuffer::USAGE_HW_TEXTURE |
                             android::GraphicBuffer::USAGE_HW_RENDER |
                             android::GraphicBuffer::USAGE_HW_COMPOSER | GRALLOC_USAGE_PRIVATE_2;

const int afbcSurfaceUsage_YUV = android::GraphicBuffer::USAGE_HW_TEXTURE |
                                 android::GraphicBuffer::USAGE_HW_RENDER |
                                 GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER | GRALLOC_USAGE_PRIVATE_2;

const int CHESSBOARD_SIZE = 16;

AFBCBufferGen::AFBCBufferGen() = default;

int AFBCBufferGen::setupRGBATexSurface(android::GraphicBuffer* gbuf)
{
    int hBlocks = gbuf->getWidth()  / CHESSBOARD_SIZE;
    int vBlocks = gbuf->getHeight() / CHESSBOARD_SIZE;

    int bytesPerPixel;
    int bytesStride;
    char* buf = NULL;

    android::status_t err =
            gbuf->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&buf), &bytesPerPixel, &bytesStride);
    if (err != 0) {
        ALOGE("gbuf->lock(...) failed: %d", err);
        return err;
    }

    for (int y = 0; y < gbuf->getHeight(); y++) {
        unsigned int index = 0;
        for (int x = 0; x < gbuf->getWidth(); x++) {
            int parityX = (x / hBlocks) & 1;
            int parityY = (y / vBlocks) & 1;
            unsigned char intensity = (parityX ^ parityY) ? 0 : 0xff;
            buf[index + 0] = intensity;
            buf[index + 1] = 0;
            buf[index + 2] = 0;
            buf[index + 3] = 0xff;

            index += 4;
        }
        buf += bytesStride;
    }

    err = gbuf->unlock();
    if (err != 0) {
        ALOGE("gbuf->unlock(...) failed: %d", err);
        return err;
    }

    return 0;
}

android::sp<android::GraphicBuffer> AFBCBufferGen::create(int width, int height, int format)
{
    android::sp<android::GraphicBuffer> textureBuffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_RGBA_8888, sourceImageUsage);

    setupRGBATexSurface(textureBuffer.get());

    bool isYUV = format == HAL_PIXEL_FORMAT_YV12;

    android::sp<android::GraphicBuffer> output =
            new android::GraphicBuffer(width, height, format,
                                       isYUV ? afbcSurfaceUsage_YUV : afbcSurfaceUsage);

    if (!output) {
        ALOGE("allocate afbc buffer failed !");
        return nullptr;
    }

    EGLNativeBufferCache Cache;
    Engine* engine = new Engine();

    engine->initialize();
    int err = engine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        ALOGE("Link shader program failed!\n");
        return nullptr;
    }

    sunxi::EGLNativeBuffer* buffer = Cache.wrap(textureBuffer);
    sunxi::EGLNativeBuffer* client = Cache.wrap(output);

    engine->makeCurrent(false);
    engine->bindExternalTexture(buffer);
    engine->bindFramebuffer(client);
    engine->setViewport(0, 0, client->getWidth(), client->getHeight());
    engine->blit();
    engine->swapBuffer();

    return output;
}

} // namespace sunxi

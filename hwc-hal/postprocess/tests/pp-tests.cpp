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

#include <PostProcessManager.h>
#include <gtest/gtest.h>
#include <libyuv.h>
#include <sync/sync.h>
#include <sys/mman.h>
#include <ui/GraphicBuffer.h>
#include <unistd.h>

#include "Layer.h"
#include "utils.h"

#define GTEST_COUT std::cerr << "[ INFO     ] "

class PostProcessTest : public testing::Test {
public:
    virtual void SetUp() override { mPostProcessManager = sunxi::PostProcessManager::create(); }
    virtual void TearDown() override { mPostProcessManager = nullptr; }

    static void drawRGBASurface(void* vaddr, int width, int height, int byteStride);
    static void drawYUV420Surface(int width, int height, int format, android_ycbcr* ycbcr);
    static android::sp<android::GraphicBuffer> createYUV420Buffer(int format, int w, int h);

protected:
    std::unique_ptr<sunxi::PostProcessManager> mPostProcessManager;
};

typedef struct RGBColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RGBColor_t;

RGBColor_t pickColor(int parity)
{
    const RGBColor_t colors[4] = {
            {8, 2, 163},
            {255, 75, 145},
            {255, 118, 118},
            {255, 205, 75},
    };

    static int i_ = 0;
    static int p_ = 0;
    if (parity != p_) {
        p_ = parity;
        if (parity)
            i_++;
    }
    return colors[i_ & 0x3];
}

void PostProcessTest::drawRGBASurface(void* vaddr, int width, int height, int byteStride)
{
    int blockWidth  = width  > 16 ? width  / 16 : 1;
    int blockHeight = height > 16 ? height / 16 : 1;

    char* buf = static_cast<char*>(vaddr);

    for (int y = 0; y < height; y++) {
        unsigned int index = 0;
        for (int x = 0; x < width; x++) {
            int parityX = (x / blockWidth ) & 1;
            int parityY = (y / blockHeight) & 1;
            unsigned char intensity = (parityX ^ parityY) ? 0 : 0xff;
            RGBColor_t color = pickColor(intensity);
            buf[index + 0] = color.r;
            buf[index + 1] = color.g;
            buf[index + 2] = color.b;
            buf[index + 3] = 0xff;

            index += 4;
        }
        buf += byteStride;
    }
}

void PostProcessTest::drawYUV420Surface(int width, int height, int format, android_ycbcr* ycbcr)
{
    int size = width * height * 4;
    void* rgba = malloc(size);
    drawRGBASurface(rgba, width, height, width * 4);

    if (format == HAL_PIXEL_FORMAT_YCrCb_420_SP) {
        libyuv::ARGBToNV21(static_cast<const uint8_t*>(rgba), width * 4,
                static_cast<uint8_t*>(ycbcr->y), ycbcr->ystride, static_cast<uint8_t*>(ycbcr->cb),
                ycbcr->cstride, width, height);
    } else if (format == HAL_PIXEL_FORMAT_YV12) {
        libyuv::ARGBToI420(static_cast<const uint8_t*>(rgba), width * 4,
                static_cast<uint8_t*>(ycbcr->y), ycbcr->ystride, static_cast<uint8_t*>(ycbcr->cb),
                ycbcr->cstride, static_cast<uint8_t*>(ycbcr->cr), ycbcr->cstride, width, height);
    }

    free(rgba);
}

android::sp<android::GraphicBuffer> PostProcessTest::createYUV420Buffer(
        int format, int width, int height)
{
    if (format != HAL_PIXEL_FORMAT_YCrCb_420_SP && format != HAL_PIXEL_FORMAT_YV12) {
        GTEST_COUT << "unsupported format: " << format << std::endl;
        return nullptr;
    }

    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, format, usage);

    android_ycbcr ycbcr;
    android::status_t err = buffer->lockYCbCr(GRALLOC_USAGE_SW_WRITE_OFTEN, &ycbcr);
    if (err == android::OK) {
        GTEST_COUT << " Y stride " << ycbcr.ystride << std::endl;
        GTEST_COUT << "UV stride " << ycbcr.cstride << std::endl;
        drawYUV420Surface(width, height, format, &ycbcr);
        buffer->unlock();
    }

    return buffer;
}

TEST_F(PostProcessTest, initPostProcess)
{
    EXPECT_NE(mPostProcessManager.get(), nullptr);
}

TEST_F(PostProcessTest, requestPostProcess_NV21)
{
    int w = 1280, h = 720;
    android::sp<android::GraphicBuffer> buffer =
            createYUV420Buffer(HAL_PIXEL_FORMAT_YCrCb_420_SP, w, h);

    std::shared_ptr<sunxi::Layer> layer = std::make_shared<sunxi::Layer>();
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    hwc_frect_t crop{0, 0, static_cast<float>(w), static_cast<float>(h)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerDisplayFrame(hwc_rect{0, 0, w, h});

    hwc_rect_t viewport{0, 0, 1200, 2000};
    sunxi::PostProcess::Output output;
    EXPECT_EQ(mPostProcessManager->tryPostProcess(layer, viewport), 0);
    EXPECT_EQ(mPostProcessManager->getPostProcessOutput(output), 0);

    EXPECT_EQ(output.format, buffer->getPixelFormat());
    EXPECT_NE(output.outbuf, nullptr);
    EXPECT_GE(output.fence, 0);

    EXPECT_EQ(sync_wait(output.fence, 1000), 0);
    close(output.fence);

    char* path;
    asprintf(&path, "pp-input-%dx%d-NV21.bin", w, h);
    dumpBuffer(buffer->getNativeBuffer()->handle, path);
    GTEST_COUT << "post process input : " << path << std::endl;

    asprintf(&path, "pp-output-%dx%d-NV21.bin", output.width, output.height);
    dumpBuffer(output.outbuf, path);
    GTEST_COUT << "post process output: " << path << std::endl;
}

TEST_F(PostProcessTest, requestPostProcess_YV12)
{
    int w = 1280, h = 720;
    android::sp<android::GraphicBuffer> buffer = createYUV420Buffer(HAL_PIXEL_FORMAT_YV12, w, h);

    std::shared_ptr<sunxi::Layer> layer = std::make_shared<sunxi::Layer>();
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    hwc_frect_t crop{0, 0, static_cast<float>(w), static_cast<float>(h)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerDisplayFrame(hwc_rect{0, 0, w, h});

    hwc_rect_t viewport{0, 0, 1200, 2000};
    sunxi::PostProcess::Output output;
    EXPECT_EQ(mPostProcessManager->tryPostProcess(layer, viewport), 0);
    EXPECT_EQ(mPostProcessManager->getPostProcessOutput(output), 0);

    EXPECT_EQ(output.format, buffer->getPixelFormat());
    EXPECT_NE(output.outbuf, nullptr);
    EXPECT_GE(output.fence, 0);

    EXPECT_EQ(sync_wait(output.fence, 1000), 0);
    close(output.fence);

    char* path;
    asprintf(&path, "pp-input-%dx%d-YV12.bin", w, h);
    dumpBuffer(buffer->getNativeBuffer()->handle, path);
    GTEST_COUT << "post process input : " << path << std::endl;

    asprintf(&path, "pp-output-%dx%d-YV12.bin", output.width, output.height);
    dumpBuffer(output.outbuf, path);
    GTEST_COUT << "post process output: " << path << std::endl;
}

TEST_F(PostProcessTest, requestPostProcess_COPY)
{
    mPostProcessManager = sunxi::PostProcessManager::create(sunxi::PostProcess::POST_PROCESS_COPY);
    EXPECT_NE(mPostProcessManager.get(), nullptr);

    int w = 640, h = 360;
    android::sp<android::GraphicBuffer> buffer = createYUV420Buffer(HAL_PIXEL_FORMAT_YV12, w, h);

    std::shared_ptr<sunxi::Layer> layer = std::make_shared<sunxi::Layer>();
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    hwc_frect_t crop{0, 0, static_cast<float>(w), static_cast<float>(h)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerDisplayFrame(hwc_rect{0, 0, w, h});

    hwc_rect_t viewport{0, 0, 1200, 2000};
    sunxi::PostProcess::Output output;
    EXPECT_EQ(mPostProcessManager->tryPostProcess(layer, viewport), 0);
    EXPECT_EQ(mPostProcessManager->getPostProcessOutput(output), 0);

    EXPECT_EQ(output.format, buffer->getPixelFormat());
    EXPECT_NE(output.outbuf, nullptr);
    EXPECT_GE(output.fence, 0);

    EXPECT_EQ(sync_wait(output.fence, 1000), 0);
    close(output.fence);

    char* path;
    asprintf(&path, "ppcopy-input-%dx%d-YV12.bin", w, h);
    dumpBuffer(buffer->getNativeBuffer()->handle, path);
    GTEST_COUT << "post process input : " << path << std::endl;

    asprintf(&path, "ppcopy-output-%dx%d-YV12.bin", output.width, output.height);
    dumpBuffer(output.outbuf, path);
    GTEST_COUT << "post process output: " << path << std::endl;
}

TEST_F(PostProcessTest, requestPostProcess_AISR)
{
    mPostProcessManager = sunxi::PostProcessManager::create(sunxi::PostProcess::POST_PROCESS_SR);
    ASSERT_NE(mPostProcessManager.get(), nullptr);

    int w = 1280, h = 720;
    android::sp<android::GraphicBuffer> buffer = createYUV420Buffer(HAL_PIXEL_FORMAT_YV12, w, h);

    std::shared_ptr<sunxi::Layer> layer = std::make_shared<sunxi::Layer>();
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    hwc_frect_t crop{0, 0, static_cast<float>(w), static_cast<float>(h)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerDisplayFrame(hwc_rect{0, 0, w, h});

    hwc_rect_t viewport{0, 0, 1200, 2000};
    sunxi::PostProcess::Output output;
    EXPECT_EQ(mPostProcessManager->tryPostProcess(layer, viewport), 0);
    EXPECT_EQ(mPostProcessManager->getPostProcessOutput(output), 0);

    EXPECT_EQ(output.format, buffer->getPixelFormat());
    EXPECT_NE(output.outbuf, nullptr);
    EXPECT_GE(output.fence, 0);

    EXPECT_EQ(sync_wait(output.fence, 1000), 0);
    close(output.fence);

    char* path;
    asprintf(&path, "ppsr-input-%dx%d-YV12.bin", w, h);
    dumpBuffer(buffer->getNativeBuffer()->handle, path);
    GTEST_COUT << "post process input : " << path << std::endl;

    asprintf(&path, "ppsr-output-%dx%d-YV12.bin", output.width, output.height);
    dumpBuffer(output.outbuf, path);
    GTEST_COUT << "post process output: " << path << std::endl;
}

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

#include <gtest/gtest.h>

#include <drm_fourcc.h>
#include <errno.h>
#include <hardware/gralloc1.h>
#include <hardware/graphics-sunxi.h>
#include <libyuv.h>
#include <sync/sync.h>
#include <sys/mman.h>
#include <ui/GraphicBuffer.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <algorithm>

#include "AFBCBufferGen.h"
#include "Layer.h"
#include "ScreenTransform.h"
#include "drmClient.h"
#include "drmPipeline.h"
#include "drmVsyncThread.h"
#include "private_handle.h"
#include "utils.h"

#define GTEST_COUT std::cerr << "[ INFO     ] "

using namespace sunxi;

class SunxiDRMTest : public testing::Test
{
public:
    virtual void SetUp() override {
        Debug::get().setDebugTag(0x3FF, true);
        mMaster = DrmClient::create("sunxi-drm");

        EXPECT_NE(mMaster.get(), nullptr);

        std::vector<std::shared_ptr<DrmPipeline>> pipelines = mMaster->getPipelines();
        EXPECT_GT(pipelines.size(), 0);
        EXPECT_NE(pipelines[0], nullptr);
        mPipeline = pipelines[0];
        mPipeline->initBootstrpMode(nullptr);

        mPipelineInfos = mMaster->getAvailablePipelines();
        const DrmPipeline::Info& info = mPipelineInfos[0];
        EXPECT_GT(mPipelineInfos.size(), 0);

        mCrtcWidth  = info.width;
        mCrtcHeight = info.height;
        GTEST_COUT << "CRTC: " << mCrtcWidth << "x" << mCrtcHeight << std::endl;
        mScreenTransform.setFramebufferSize(mCrtcWidth, mCrtcHeight);
        mScreenTransform.setScreenSize(mCrtcWidth, mCrtcHeight);
        mPipeline->setScreenTransform(&mScreenTransform);

        // Guess a primay plane for testing
        uint32_t mask = 0;
        for (auto& feature : info.planeFeatures) {
            if (feature.mask > mask) {
                mask = feature.mask;
                mPrimaryPlaneId = feature.planeId;
            }
        }
    }

    virtual void TearDown() override {
        mMaster = nullptr;
        mPipeline = nullptr;
        mPipelineInfos.clear();
    }

    static android::sp<android::GraphicBuffer> createRGBABuffer(int width, int height);

    std::shared_ptr<Layer> createSimpleRGBALayer(int width, int height)
    {
        std::shared_ptr<Layer> layer = std::make_shared<Layer>();
        layer->setLayerDisplayFrame({0, 0, width, height});

        android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
        mBuffers.push_back(buffer);
        layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

        hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
        layer->setLayerSourceCrop(crop);
        layer->setLayerPlaneAlpha(0.5);
        layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

        return layer;
    }

public:
    std::unique_ptr<DrmClient> mMaster;
    std::vector<DrmPipeline::Info> mPipelineInfos;
    std::shared_ptr<DrmPipeline> mPipeline{nullptr};
    uint32_t mPrimaryPlaneId{0};

    int mCrtcWidth {0};
    int mCrtcHeight{0};
    ScreenTransform mScreenTransform;

    // test buffer cache
    std::vector<android::sp<android::GraphicBuffer>> mBuffers;
};

// helper class
class VsyncReceiver : public drmVsyncThread::EventHandler {
public:
    void onVsync(DisplayToken token, int64_t timestamp) override
    {
        mTimestamps.push_back({token, timestamp});
    }

    struct VsyncData {
        DisplayToken token;
        int64_t timestamp;
    };

    std::vector<VsyncData> mTimestamps;
};

TEST_F(SunxiDRMTest, initCheck)
{
    EXPECT_NE(mMaster.get(), nullptr);
}

TEST_F(SunxiDRMTest, hasAvailableDisplayPipeline)
{
    EXPECT_NE(mMaster.get(), nullptr);
    EXPECT_GT(mPipelineInfos.size(), 0);
}

TEST_F(SunxiDRMTest, avtivePipeline)
{
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);
}

TEST_F(SunxiDRMTest, suspendAndResumePipeline)
{
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    usleep(1000*10);
    arg.active = false;
    arg.composition.clear();
    result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    usleep(1000*10);
    arg.active = true;
    arg.composition.clear();
    result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);
}

TEST_F(SunxiDRMTest, vsyncTimestamp)
{
    EXPECT_NE(mMaster.get(), nullptr);
    std::vector<DrmPipeline::Info> pipelines = mMaster->getAvailablePipelines();
    EXPECT_GT(pipelines.size(), 0);

    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();
    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    const DrmPipeline::Info& pipeline = pipelines[0];
    VsyncReceiver receiver;
    std::shared_ptr<drmVsyncThread> vsync = drmVsyncThread::get(*mMaster);

    vsync->addEventHandler(&receiver, &receiver);
    vsync->setVsyncEnabled(&receiver, true);
    usleep(1000 * 1000);

    EXPECT_GT(receiver.mTimestamps.size(), 30);

    vsync->setVsyncEnabled(&receiver, false);
    GTEST_COUT << "total timestamp: " << receiver.mTimestamps.size() << std::endl;

    size_t stamp_cout = receiver.mTimestamps.size();
    usleep(1000 * 1000);
    EXPECT_EQ(receiver.mTimestamps.size(), stamp_cout);
    GTEST_COUT << "total timestamp: " << receiver.mTimestamps.size() << std::endl;

    receiver.mTimestamps.clear();
    vsync->setVsyncEnabled(&receiver, true);
    usleep(1000 * 1000);
    vsync->setVsyncEnabled(&receiver, false);
    EXPECT_GT(receiver.mTimestamps.size(), 30);
    GTEST_COUT << "total timestamp: " << receiver.mTimestamps.size() << std::endl;

    vsync->removeEventHandler(&receiver);
    drmVsyncThread::destroy();
}

typedef struct RGBColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} RGBColor_t;

RGBColor_t pickColor(int parity)
{
    const RGBColor_t colors[4] = {
        {8,     2, 163},
        {255,  75, 145},
        {255, 118, 118},
        {255, 205,  75},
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

static void drawRGBASurface(void* vaddr, int width, int height, int byteStride)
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

static void drawNV21Surface(int width, int height, android_ycbcr* ycbcr)
{
    int size = width * height * 4;
    void* rgba = malloc(size);
    drawRGBASurface(rgba, width, height, width * 4);

    libyuv::ARGBToNV21(static_cast<const uint8_t*>(rgba), width * 4,
                       static_cast<uint8_t*>(ycbcr->y), ycbcr->ystride,
                       static_cast<uint8_t*>(ycbcr->cb), ycbcr->cstride, width, height);
    free(rgba);
}

static void drawNV12Surface(int width, int height, android_ycbcr* ycbcr)
{
    int size = width * height * 4;
    void* rgba = malloc(size);
    drawRGBASurface(rgba, width, height, width * 4);

    libyuv::ARGBToNV12(static_cast<const uint8_t*>(rgba), width * 4,
                       static_cast<uint8_t*>(ycbcr->y), ycbcr->ystride,
                       static_cast<uint8_t*>(ycbcr->cb), ycbcr->cstride, width, height);
    free(rgba);
}

android::sp<android::GraphicBuffer> SunxiDRMTest::createRGBABuffer(int width, int height)
{
    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_RGBA_8888, usage);

    void* vaddr = 0;
    int32_t bpp, byteStride;
    android::status_t err = buffer->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, &vaddr, &bpp, &byteStride);
    if (err == android::OK) {
        drawRGBASurface(vaddr, width, height, byteStride);
        buffer->unlock();
        return buffer;
    }
    return nullptr;
}

TEST_F(SunxiDRMTest, presentNativeBuffer)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(0.5);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(20 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentYV12)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_YV12, usage);

    android_ycbcr ycbcr;
    android::status_t err = buffer->lockYCbCr(GRALLOC_USAGE_SW_WRITE_OFTEN, &ycbcr);
    if (err == android::OK) {
        int ysize = height * ycbcr.ystride;
        int vsize = height * ycbcr.cstride / 2;
        GTEST_COUT << "Y stride " << ycbcr.ystride << " size " << ysize << std::endl;
        GTEST_COUT << "V stride " << ycbcr.cstride << " size " << vsize << std::endl;
        const native_handle_t* handle = buffer->getNativeBuffer()->handle;
        const int* aligns = getAwByteAlign(from(handle));
        GTEST_COUT << "aligns: " << aligns[0] << " " << aligns[1] << " " << aligns[2] << std::endl;

        memset(ycbcr.y,   76, ysize);
        memset(ycbcr.cb,  84, vsize);
        memset(ycbcr.cr, 255, vsize);
        buffer->unlock();
    }
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentNV21)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_YCrCb_420_SP, usage);

    android_ycbcr ycbcr;
    android::status_t err = buffer->lockYCbCr(GRALLOC_USAGE_SW_WRITE_OFTEN, &ycbcr);
    if (err == android::OK) {
        GTEST_COUT << " Y stride " << ycbcr.ystride << std::endl;
        GTEST_COUT << "UV stride " << ycbcr.cstride << std::endl;
        drawNV21Surface(width, height, &ycbcr);
        buffer->unlock();
    }
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentNV12)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    const int usage = GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_AW_NV12, usage);

    android_ycbcr ycbcr;
    android::status_t err = buffer->lockYCbCr(GRALLOC_USAGE_SW_WRITE_OFTEN, &ycbcr);
    ASSERT_EQ(err, android::OK);
    if (err == android::OK) {
        GTEST_COUT << " Y stride " << ycbcr.ystride << std::endl;
        GTEST_COUT << "UV stride " << ycbcr.cstride << std::endl;
        drawNV12Surface(width, height, &ycbcr);
        buffer->unlock();
    }
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, displayFrame)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width / 2, height / 2});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, sourceCrop)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{128, 128, static_cast<float>(width / 2), static_cast<float>(height / 2)};
    layer->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentNativeBufferWithCrop)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(1350, 1777);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{170, 81, static_cast<float>(1179), static_cast<float>(1696)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(0.5);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentSolidColor)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    hwc_frect_t crop{0, 0, static_cast<float>(16), static_cast<float>(16)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(1.0);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));
    layer->setLayerColor({0xff, 0x00, 0x00, 0xff});
    layer->setLayerCompositionType(static_cast<int>(HWC2::Composition::SolidColor));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentRGBA_AFBC)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    sunxi::AFBCBufferGen bufferGenerator;
    android::sp<android::GraphicBuffer> buffer = bufferGenerator.create(width, height, HAL_PIXEL_FORMAT_RGBA_8888);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(0.5);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, presentYV12_AFBC)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    sunxi::AFBCBufferGen bufferGenerator;
    android::sp<android::GraphicBuffer> buffer = bufferGenerator.create(width, height, HAL_PIXEL_FORMAT_YV12);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(0.5);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, twoOverlayerInOneChannel)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth  / 4;
    int height = mCrtcHeight / 4;
    std::shared_ptr<Layer> layer1 = std::make_shared<Layer>();
    layer1->setLayerDisplayFrame({0, 0, width, height});

    std::shared_ptr<Layer> layer2 = std::make_shared<Layer>();
    int px = mCrtcWidth / 2;
    int py = mCrtcHeight / 2;
    layer2->setLayerDisplayFrame({px, py, px + width, py + height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer1->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    layer2->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer1->setLayerSourceCrop(crop);
    layer2->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer1)));
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer2)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(10 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, FourOverlayerInOneChannel)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth  / 4;
    int height = mCrtcHeight / 4;
    std::shared_ptr<Layer> layer1 = std::make_shared<Layer>();
    layer1->setLayerDisplayFrame({0, 0, width, height});

    std::shared_ptr<Layer> layer2 = std::make_shared<Layer>();
    int px = mCrtcWidth / 2;
    int py = mCrtcHeight / 2;
    layer2->setLayerDisplayFrame({px, py, px + width, py + height});

    std::shared_ptr<Layer> layer3 = std::make_shared<Layer>();
    px = mCrtcWidth / 2;
    py = 0;
    layer3->setLayerDisplayFrame({px, py, px + width, py + height});

    std::shared_ptr<Layer> layer4 = std::make_shared<Layer>();
    px = 0;
    py = mCrtcHeight / 2;
    layer4->setLayerDisplayFrame({px, py, px + width, py + height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer1->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    layer2->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    layer3->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);
    layer4->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer1->setLayerSourceCrop(crop);
    layer2->setLayerSourceCrop(crop);
    layer3->setLayerSourceCrop(crop);
    layer4->setLayerSourceCrop(crop);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer1)));
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer2)));
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer3)));
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer4)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(10 * 1000 * 1000);

    // commit buffer
    DrmPipeline::AtomicCommitArgs presentArg2;
    presentArg2.active.reset();

    LayerData x2;
    x2.planeId = mPrimaryPlaneId;
    x2.zorder = 0;
    x2.images.push_back(std::move(std::make_unique<OutputImage>(layer1)));
    presentArg2.composition.push_back(std::move(x2));

    result = mPipeline->commit(presentArg2);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg2.outFence.get(), -1);
    usleep(10 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, colorEnhance)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    int width  = mCrtcWidth;
    int height = mCrtcHeight;
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerDisplayFrame({0, 0, width, height});

    android::sp<android::GraphicBuffer> buffer = createRGBABuffer(width, height);
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(0.5);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    // active pipeline
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    // colorEnhance setting
    ColorEnhance enhance = {50, 50, 50, 50};
    presentArg.metadata.enhance = enhance;

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);

    GTEST_COUT << "adjust colorEnhance ..." << std::endl;
    ColorEnhance enhance2 = {99, 99, 99, 50};
    presentArg.metadata.enhance = enhance2;

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);

    GTEST_COUT << " reset colorEnhance ..." << std::endl;
    ColorEnhance enhance3 = {50, 50, 50, 50};
    presentArg.metadata.enhance = enhance3;

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(4 * 1000 * 1000);
}

static std::unique_ptr<drm_color_lut> generateGammaTable(float gamma, int size)
{
    int shift = (size == 256) ? 8 : 6;
    std::unique_ptr<drm_color_lut> lut(new drm_color_lut[size]);

    for (int i = 0; i < size; i++) {
        drm_color_lut* p = lut.get() + i;
        float f = (float)pow((i + 0.5f) / size, gamma);
        unsigned v = (uint16_t)(f * size - 0.5f);
        p->red = p->blue = p->green = (v << shift);
    }

    return lut;
}

TEST_F(SunxiDRMTest, gammaLut)
{
    int gammaLutSize = mPipelineInfos[0].GammaLutSize;
    GTEST_COUT << "Gamma LUT size: " << gammaLutSize << std::endl;
    std::unique_ptr<drm_color_lut> lut = generateGammaTable(2.2f, gammaLutSize);

    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    std::shared_ptr<Layer> layer = createSimpleRGBALayer(mCrtcWidth, mCrtcHeight);

    // present buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);

    presentArg.metadata.gamma_lut_size = gammaLutSize;
    presentArg.metadata.gamma_lut = std::move(lut);

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(4 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, writeback)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    std::shared_ptr<Layer> layer = createSimpleRGBALayer(mCrtcWidth, mCrtcHeight);
    android::sp<android::GraphicBuffer> writebackBuffer = new android::GraphicBuffer(mCrtcWidth,
            mCrtcHeight, HAL_PIXEL_FORMAT_BGRA_8888,
            GRALLOC_USAGE_HW_2D | GRALLOC_USAGE_SW_WRITE_OFTEN | GRALLOC_USAGE_SW_READ_OFTEN);

    // present buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    std::unique_ptr<DrmWriteback::Request> wbreq =
            mMaster->getWriteback()->createRequest(writebackBuffer->getNativeBuffer()->handle);
    std::future<int> wbResult = wbreq->result.get_future();
    presentArg.metadata.writeback = wbreq.get();

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);

    EXPECT_EQ(wbResult.get(), 0);
    EXPECT_GT(wbreq->fence, 0);
    EXPECT_EQ(sync_wait(wbreq->fence, 1000), 0);
    close(wbreq->fence);

    char* path;
    asprintf(&path, "SunxiDRMTest-writeback-%dx%d.bin", writebackBuffer->getStride(),
            writebackBuffer->getHeight());
    dumpBuffer(writebackBuffer->getNativeBuffer()->handle, path);
    GTEST_COUT << "writeback: " << path << std::endl;

    usleep(2 * 1000 * 1000);
}

TEST_F(SunxiDRMTest, fpsChange)
{
    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    if (mPipeline->connector()->type() != DRM_MODE_CONNECTOR_DSI)
        GTEST_SKIP();

    std::shared_ptr<Layer> layer = createSimpleRGBALayer(mCrtcWidth, mCrtcHeight);

    // present buffer
    DrmPipeline::AtomicCommitArgs presentArg;
    presentArg.active.reset();

    LayerData x;
    x.planeId = mPrimaryPlaneId;
    x.zorder = 0;
    x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
    presentArg.composition.push_back(std::move(x));

    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);

    // get supported modes
    uint32_t currentModeId = mPipeline->connector()->getActiveModeId();
    std::vector<DrmMode> modes = mPipeline->connector()->getSupportedModes();
    EXPECT_GT(modes.size(), 1);
    auto itr = std::find_if(modes.begin(), modes.end(),
            [&](const DrmMode& m) { return m.getBlobId() != currentModeId; });
    EXPECT_NE(itr, modes.end());

    // switch to new mode
    presentArg.metadata.mode = itr->getBlobId();
    presentArg.metadata.seamless = true;
    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);

    // switch back
    presentArg.metadata.mode = currentModeId;
    presentArg.metadata.seamless = true;
    result = mPipeline->commit(presentArg);
    EXPECT_EQ(result, 0);
    EXPECT_GT(presentArg.outFence.get(), -1);
    usleep(2 * 1000 * 1000);
}

// copy inmage file into texture buffer
static int fill_buffer(void* vaddr, const char* img)
{
    struct stat statbuff;
    if (stat(img, &statbuff) < 0) {
        printf("can not find the image file: %s\n", img);
        return -1;
    }

    int size = statbuff.st_size;
    int fd = open(img, O_RDONLY, 0);
    if (fd == -1) {
        printf("Could not open image, %s(%d)\n", strerror(errno), errno);
        return -1;
    }

    void* src = mmap(nullptr, size, PROT_READ, MAP_SHARED, fd, 0);
    if (src == MAP_FAILED) {
        printf("mmap failed: %sn", strerror(errno));
        close(fd);
        return -1;
    }

    memcpy(vaddr, src, size);
    munmap(src, size);
    close(fd);
    return 0;
}

static uint64_t get_modifier(buffer_handle_t handle)
{
    android::GraphicBufferMapper& mapper = android::GraphicBufferMapper::getInstance();
    if (mapper.getMapperVersion() < android::GraphicBufferMapper::GRALLOC_4) {
        printf("GraphicBufferMapper not support getPixelFormatModifier API yet!\n");
        return -1;
    }

    uint64_t modifier = 0;
    auto status = mapper.getPixelFormatModifier(handle, &modifier);
    if (status != 0) {
        printf("getPixelFormatModifier return error: %d\n", status);
        return -1;
    }

    return modifier;
}

#define SUNXI_YUV_AFBC_MOD   \
    DRM_FORMAT_MOD_ARM_AFBC( \
            AFBC_FORMAT_MOD_BLOCK_SIZE_16x16 | AFBC_FORMAT_MOD_SPARSE | AFBC_FORMAT_MOD_SPLIT)

TEST_F(SunxiDRMTest, presentAFBCVideoFile)
{
    DrmPipeline::Info info = mPipeline->getPipelineInfo();
    auto iter = std::find_if(info.planeFeatures.begin(), info.planeFeatures.end(),
            [&](const DrmPlane::FeatureInfo& f) {
                return (f.mask & (ePlaneFeatureVideo | ePlaneFeatureAFBD)) ==
                       (ePlaneFeatureVideo | ePlaneFeatureAFBD);
            });
    if (iter == info.planeFeatures.end())
        GTEST_SKIP() << "Not any plane support AFBC VIDEO" << std::endl;

    uint32_t afbcPlaneId = iter->planeId;

    int width  = 1920;
    int height = 1080;

    // allocate yuv afbc buffer
    const int afbcSurfaceUsage_YUV =
            android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER |
            GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER | GRALLOC_USAGE_PRIVATE_2;
    android::sp<android::GraphicBuffer> buffer =
            new android::GraphicBuffer(width, height, HAL_PIXEL_FORMAT_YV12, afbcSurfaceUsage_YUV);

    EXPECT_EQ(buffer->initCheck(), android::OK);
    EXPECT_EQ(get_modifier(buffer->getNativeBuffer()->handle), SUNXI_YUV_AFBC_MOD);

    // fill afbc data into afbc buffer
    char* pbuf = NULL;
    EXPECT_EQ(buffer->lock(GRALLOC_USAGE_SW_WRITE_OFTEN, (void**)(&pbuf)), android::OK);
    EXPECT_EQ(fill_buffer(pbuf, "res/1080p-8bit-compress-1frames.yuv"), 0);
    EXPECT_EQ(buffer->unlock(), android::OK);


    // active pipeline
    DrmPipeline::AtomicCommitArgs arg;
    arg.active = true;
    arg.composition.clear();

    int result = mPipeline->commit(arg);
    EXPECT_EQ(result, 0);

    // present android native buffer
    std::shared_ptr<Layer> layer = std::make_shared<Layer>();
    layer->setLayerBuffer(buffer->getNativeBuffer()->handle, -1);

    hwc_frect_t crop{0, 0, static_cast<float>(width), static_cast<float>(height)};
    layer->setLayerSourceCrop(crop);
    layer->setLayerPlaneAlpha(1.0);
    layer->setLayerBlendMode(static_cast<int>(HWC2::BlendMode::Coverage));

    HWC2::Transform transforms[4] = {HWC2::Transform::None, HWC2::Transform::Rotate90,
            HWC2::Transform::Rotate180, HWC2::Transform::Rotate270};

    for (int i = 0; i < 4; i++) {
        int w = width;
        int h = height;

        if (transforms[i] == HWC2::Transform::Rotate90 ||
                transforms[i] == HWC2::Transform::Rotate270)
            std::swap(w, h);

        w = std::min(w, mCrtcWidth);
        h = std::min(h, mCrtcHeight);

        layer->setLayerTransform(static_cast<int>(transforms[i]));
        layer->setLayerDisplayFrame({0, 0, w, h});
        Layer::updateFeatureMask(layer);

        // commit buffer
        DrmPipeline::AtomicCommitArgs presentArg;
        presentArg.active.reset();

        LayerData x;
        x.planeId = afbcPlaneId;
        x.zorder = 0;
        x.images.push_back(std::move(std::make_unique<OutputImage>(layer)));
        presentArg.composition.push_back(std::move(x));

        result = mPipeline->commit(presentArg);
        EXPECT_EQ(result, 0);
        usleep(2 * 1000 * 1000);
    }
}

int main(int argc, char *argv[])
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}


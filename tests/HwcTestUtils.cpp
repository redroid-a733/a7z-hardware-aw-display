/*
 * -*- coding: utf-8 -*-
 *
 * Copyright (C) 2024  yajianz
 *
 * Author: yajianz <yajianz@allwinnertech.com>
 * Create: 2024-01-02 22:05:38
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

#include <hardware/gralloc1.h>
#include <math/mat3.h>
#include <ui/DisplayMode.h>
#include <ui/DisplayState.h>
#include <ui/LayerStack.h>
#include <ui/Size.h>
#include <ui/GraphicBufferMapper.h>
#include <string>

#include "BufferGenerator.h"
#include "HwcTestUtils.h"
#include "TestSurface.h"
#include "awdisp_utils.h"

extern bool gSaveBufferData_;

using namespace android;

namespace sunxi {

std::ostream& operator<<(std::ostream& os, const Color& color)
{
    os << int(color.r) << ", " << int(color.g) << ", " << int(color.b) << ", " << int(color.a);
    return os;
}

const Color Color::RED{255, 0, 0, 255};
const Color Color::GREEN{0, 255, 0, 255};
const Color Color::BLUE{0, 0, 255, 255};
const Color Color::WHITE{255, 255, 255, 255};
const Color Color::BLACK{0, 0, 0, 255};
const Color Color::TRANSPARENT{0, 0, 0, 0};

void RenderUtils::fillANativeWindowBufferColor(const ANativeWindow_Buffer& buffer, const Rect& rect,
                                               const Color& color)
{
    Rect r(0, 0, buffer.width, buffer.height);
    if (!r.intersect(rect, &r)) {
        return;
    }

    int32_t width = r.right - r.left;
    int32_t height = r.bottom - r.top;

    for (int32_t row = 0; row < height; row++) {
        uint8_t* dst =
                static_cast<uint8_t*>(buffer.bits) + (buffer.stride * (r.top + row) + r.left) * 4;
        for (int32_t column = 0; column < width; column++) {
            dst[0] = color.r;
            dst[1] = color.g;
            dst[2] = color.b;
            dst[3] = color.a;
            dst += 4;
        }
    }
}

// Fill a region with the specified color.
void RenderUtils::fillGraphicBufferColor(const sp<GraphicBuffer>& buffer, const Rect& rect,
                                         const Color& color)
{
    Rect r(0, 0, buffer->width, buffer->height);
    if (!r.intersect(rect, &r)) {
        return;
    }

    int32_t width = r.right - r.left;
    int32_t height = r.bottom - r.top;

    uint8_t* pixels;
    buffer->lock(GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_SW_WRITE_OFTEN,
                 reinterpret_cast<void**>(&pixels));

    for (int32_t row = 0; row < height; row++) {
        uint8_t* dst = pixels + (buffer->getStride() * (r.top + row) + r.left) * 4;
        for (int32_t column = 0; column < width; column++) {
            dst[0] = color.r;
            dst[1] = color.g;
            dst[2] = color.b;
            dst[3] = color.a;
            dst += 4;
        }
    }
    buffer->unlock();
}

// Check if a region has the specified color.
void RenderUtils::expectBufferColor(const sp<GraphicBuffer>& outBuffer, uint8_t* pixels,
                                    const Rect& rect, const Color& color, uint8_t tolerance)
{
    int32_t x = rect.left;
    int32_t y = rect.top;
    int32_t width = rect.right - rect.left;
    int32_t height = rect.bottom - rect.top;

    int32_t bufferWidth = int32_t(outBuffer->getWidth());
    int32_t bufferHeight = int32_t(outBuffer->getHeight());
    if (x + width > bufferWidth) {
        x = std::min(x, bufferWidth);
        width = bufferWidth - x;
    }
    if (y + height > bufferHeight) {
        y = std::min(y, bufferHeight);
        height = bufferHeight - y;
    }

    auto colorCompare = [tolerance](uint8_t a, uint8_t b) {
        uint8_t tmp = a >= b ? a - b : b - a;
        return tmp <= tolerance;
    };
    for (int32_t j = 0; j < height; j++) {
        const uint8_t* src = pixels + (outBuffer->getStride() * (y + j) + x) * 4;
        for (int32_t i = 0; i < width; i++) {
            const uint8_t expected[4] = {color.r, color.g, color.b, color.a};
            ASSERT_TRUE(std::equal(src, src + 4, expected, colorCompare))
                    << "pixel @ (" << x + i << ", " << y + j << "): "
                    << "expected (" << color << "), "
                    << "got (" << Color{src[0], src[1], src[2], src[3]} << ")";
            src += 4;
        }
    }
}

// Fill an RGBA_8888 formatted surface with a single color.
void RenderUtils::fillSurfaceRGBA8(const sp<SurfaceControl>& sc, uint8_t r, uint8_t g, uint8_t b,
                                   bool unlock)
{
    ANativeWindow_Buffer outBuffer;
    sp<Surface> s = sc->getSurface();
    ASSERT_TRUE(s != nullptr);
    ASSERT_EQ(NO_ERROR, s->lock(&outBuffer, nullptr));
    uint8_t* img = reinterpret_cast<uint8_t*>(outBuffer.bits);
    for (int y = 0; y < outBuffer.height; y++) {
        for (int x = 0; x < outBuffer.width; x++) {
            uint8_t* pixel = img + (4 * (y * outBuffer.stride + x));
            pixel[0] = r;
            pixel[1] = g;
            pixel[2] = b;
            pixel[3] = 255;
        }
    }
    if (unlock) {
        ASSERT_EQ(NO_ERROR, s->unlockAndPost());
    }
}

void RenderUtils::fillBufferQueueLayerQuadrant(const sp<SurfaceControl>& layer, int32_t bufferWidth,
                                               int32_t bufferHeight, const Color& topLeft,
                                               const Color& topRight, const Color& bottomLeft,
                                               const Color& bottomRight)
{
    ANativeWindow_Buffer buffer;
    sp<Surface> s = layer->getSurface();
    ASSERT_TRUE(s != nullptr);
    ASSERT_EQ(NO_ERROR, s->lock(&buffer, nullptr));
    ASSERT_TRUE(bufferWidth % 2 == 0 && bufferHeight % 2 == 0);

    const int32_t halfW = bufferWidth / 2;
    const int32_t halfH = bufferHeight / 2;
    fillANativeWindowBufferColor(buffer, Rect(0, 0, halfW, halfH), topLeft);
    fillANativeWindowBufferColor(buffer, Rect(halfW, 0, bufferWidth, halfH), topRight);
    fillANativeWindowBufferColor(buffer, Rect(0, halfH, halfW, bufferHeight), bottomLeft);
    fillANativeWindowBufferColor(buffer, Rect(halfW, halfH, bufferWidth, bufferHeight),
                                 bottomRight);

    ASSERT_EQ(NO_ERROR, s->unlockAndPost());
}

TestFrame::TestFrame()
{
    mClient = std::make_unique<SurfaceClient>();
    mClient->queryDisplayDimension(&mDisplayWidth, &mDisplayHeight);
}

TestFrame::~TestFrame()
{

}

std::unique_ptr<TestFrame> TestFrame::create(const TestCaseInfo* args)
{
    std::unique_ptr<TestFrame> frame(new TestFrame());

    frame->createBackgroundSurface(Color::BLACK);

    for (const auto& prop : args->mLayerProps) {
        frame->createSurface(prop, [&](const sp<SurfaceControl>& sc, int w, int h) {
            RenderUtils::fillBufferQueueLayerQuadrant(sc, w, h, Color::RED, Color::GREEN,
                                                      Color::BLUE, Color::WHITE);
        });
    }

    return frame;
}

std::unique_ptr<TestFrame> TestFrame::createYUVTestFrame(const TestCaseInfo* args)
{
    std::unique_ptr<TestFrame> frame(new TestFrame());

    frame->createBackgroundSurface(Color::BLACK);

    BufferGenerator bufGenerator;

    for (const auto& prop : args->mLayerProps) {
        frame->createSurface(prop, [&](const sp<SurfaceControl>& sc, int, int) {
            sp<Surface> surface = sc->getSurface();
            sp<ANativeWindow> window(surface);

            ASSERT_EQ(NO_ERROR, native_window_api_connect(window.get(), NATIVE_WINDOW_API_EGL));
            int fence;
            ANativeWindowBuffer* buffer;
            ASSERT_EQ(NO_ERROR, window->dequeueBuffer(window.get(), &buffer, &fence));

            sp<GraphicBuffer> gbuf = GraphicBuffer::from(buffer);
            bufGenerator.render(gbuf);

            ASSERT_EQ(NO_ERROR, window->queueBuffer(window.get(), buffer, fence));
        });
    }

    return frame;
}


std::unique_ptr<TestFrame> TestFrame::createAFBCTestFrame(const TestCaseInfo* args)
{
    const int afbcSurfaceUsage_YUV =
            android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER |
            GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER | GRALLOC_USAGE_PRIVATE_2;

    const int afbcSurfaceUsage_RGB =
            android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER | GRALLOC_USAGE_PRIVATE_2;

    std::unique_ptr<TestFrame> frame(new TestFrame());

    frame->createBackgroundSurface(Color::BLACK);

    BufferGenerator bufGenerator;

    for (const auto& prop : args->mLayerProps) {
        frame->createSurface(prop, [&](const sp<SurfaceControl>& sc, int, int) {
            int usages =
                    isYuvFormat(prop.PixelFormat) ? afbcSurfaceUsage_YUV : afbcSurfaceUsage_RGB;
            sp<Surface> surface = sc->getSurface();
            sp<ANativeWindow> window(surface);

            ASSERT_EQ(NO_ERROR, native_window_api_connect(window.get(), NATIVE_WINDOW_API_EGL));
            ASSERT_EQ(NO_ERROR, native_window_set_usage(window.get(), usages));

            int fence;
            ANativeWindowBuffer* buffer;
            ASSERT_EQ(NO_ERROR, window->dequeueBuffer(window.get(), &buffer, &fence));

            sp<GraphicBuffer> gbuf = GraphicBuffer::from(buffer);
            bufGenerator.setRenderPattern(0);
            bufGenerator.render(gbuf);

            ASSERT_EQ(NO_ERROR, window->queueBuffer(window.get(), buffer, fence));
        });
    }

    return frame;
}

std::unique_ptr<TestFrame> TestFrame::createPremultTestFrame(const TestCaseInfo* args)
{
    const int afbcSurfaceUsage_YUV =
            android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER |
            GRALLOC1_PRODUCER_USAGE_VIDEO_DECODER | GRALLOC_USAGE_PRIVATE_2;

    const int afbcSurfaceUsage_RGB =
            android::GraphicBuffer::USAGE_HW_TEXTURE | android::GraphicBuffer::USAGE_HW_RENDER | GRALLOC_USAGE_PRIVATE_2;

    std::unique_ptr<TestFrame> frame(new TestFrame());

    frame->createBackgroundSurface(Color::BLACK);

    int layerIndex = 0;
    BufferGenerator bufGenerator;

    for (const auto& prop : args->mLayerProps) {

        std::string name = args->Name + "#" + std::to_string(layerIndex++);

        if (!prop.Afbc) {
            frame->createSurface(prop, [&](const sp<SurfaceControl>& sc, int w, int h) {
                RenderUtils::fillBufferQueueLayerQuadrant(sc, w, h, Color::RED, Color::GREEN,
                                                          Color::BLUE, Color::WHITE);

                if (gSaveBufferData_) {
                    sp<Surface> s = sc->getSurface();
                    sp<Fence> fence;
                    float outTransformMatrix[16];
                    sp<GraphicBuffer> gbuf;
                    s->getLastQueuedBuffer(&gbuf, &fence, outTransformMatrix);
                    dumpBuffer(gbuf.get(), name.c_str());
                }
            });

            continue;
        }

        frame->createSurface(prop, [&](const sp<SurfaceControl>& sc, int, int) {
            int usages =
                    isYuvFormat(prop.PixelFormat) ? afbcSurfaceUsage_YUV : afbcSurfaceUsage_RGB;
            sp<Surface> surface = sc->getSurface();
            sp<ANativeWindow> window(surface);

            ASSERT_EQ(NO_ERROR, native_window_api_connect(window.get(), NATIVE_WINDOW_API_EGL));
            ASSERT_EQ(NO_ERROR, native_window_set_usage(window.get(), usages));

            int fence;
            ANativeWindowBuffer* buffer;
            ASSERT_EQ(NO_ERROR, window->dequeueBuffer(window.get(), &buffer, &fence));

            sp<GraphicBuffer> gbuf = GraphicBuffer::from(buffer);
            bufGenerator.setRenderPattern(prop.Pattern);
            bufGenerator.render(gbuf);

            if (gSaveBufferData_)
                dumpBuffer(gbuf.get(), name.c_str());

            ASSERT_EQ(NO_ERROR, window->queueBuffer(window.get(), buffer, fence));
        });
    }

    return frame;
}

int TestFrame::show()
{
    return 0;
}

/*
 * typedef enum {
 *     HAL_TRANSFORM_FLIP_H = 1,   // (1 << 0)
 *     HAL_TRANSFORM_FLIP_V = 2,   // (1 << 1)
 *     HAL_TRANSFORM_ROT_90 = 4,   // (1 << 2)
 *     HAL_TRANSFORM_ROT_180 = 3,  // (FLIP_H | FLIP_V)
 *     HAL_TRANSFORM_ROT_270 = 7,  // ((FLIP_H | FLIP_V) | ROT_90)
 * } android_transform_t;
 */

static ui::Rotation halTransform2Rotation(int32_t transform)
{
    switch (transform) {
        case 0:
            return ui::Rotation::Rotation0;
        case HAL_TRANSFORM_ROT_90:
            return ui::Rotation::Rotation90;
        case HAL_TRANSFORM_ROT_180:
            return ui::Rotation::Rotation180;
        case HAL_TRANSFORM_ROT_270:
            return ui::Rotation::Rotation270;
        default:
            return ui::Rotation::Rotation0;
    }
}

/*
 *
 * SurfaceComposerClient::Transaction::setMatrix(
 *        const sp<SurfaceControl>& sc, float dsdx, float dtdx, float dtdy, float dsdy);
 *
 *  | dsdx dtdy |
 *  | dtdx dsdy |
 *
 *  store in m[3][3] as below:
 * 
 *  m[0][0] = dsdx; m[1][0] = dtdy; m[2][0] = 0;
 *  m[0][1] = dtdx; m[1][1] = dsdy; m[2][1] = 0;
 *  m[0][2] = 0;    m[1][2] = 0;    m[2][2] = 1;
 *
 */

static void getRotationMatrix(ui::Rotation rotation, int width, int height, float (&m)[3][3])
{
    switch (rotation) {
        case ui::Rotation::Rotation0:
            m[0][0] = 1; m[1][0] = 0; m[2][0] = 0;
            m[0][1] = 0; m[1][1] = 1; m[2][1] = 0;
            m[0][2] = 0; m[1][2] = 0; m[2][2] = 1;
            break;
        case ui::Rotation::Rotation90:
            m[0][0] = 0; m[1][0] = -1; m[2][0] = height;
            m[0][1] = 1; m[1][1] =  0; m[2][1] = 0;
            m[0][2] = 0; m[1][2] =  0; m[2][2] = 1;
            break;
        case ui::Rotation::Rotation180:
            m[0][0] = -1; m[1][0] =  0; m[2][0] = width;
            m[0][1] =  0; m[1][1] = -1; m[2][1] = height;
            m[0][2] =  0; m[1][2] =  0; m[2][2] = 1;
            break;
        case ui::Rotation::Rotation270:
            m[0][0] =  0; m[1][0] = 1; m[2][0] = 0;
            m[0][1] = -1; m[1][1] = 0; m[2][1] = width;
            m[0][2] =  0; m[1][2] = 0; m[2][2] = 1;
            break;
    }
}

/*
 *  outMatrix = scaleMatrix * rotateMatrix
 */
static void applyScalingAndTranslate(ui::Rotation rotation, int width, int height,
                                     android::Rect& displayFrame, float (&m)[3][3])
{
    if (rotation == ui::Rotation::Rotation90 || rotation == ui::Rotation::Rotation270)
        std::swap(width, height);

    float sx = (float)displayFrame.width() / width;
    float sy = (float)displayFrame.height() / height;

    // scale & translate matrix
    float s[3][3];
    s[0][0] = sx; s[1][0] =  0; s[2][0] = displayFrame.left;
    s[0][1] =  0; s[1][1] = sy; s[2][1] = displayFrame.top;
    s[0][2] =  0; s[1][2] =  0; s[2][2] = 1;

    // scaleMatrix * rotateMatrix
    m[0][0] = s[0][0] * m[0][0] + s[1][0] * m[0][1] + s[2][0] * m[0][2];
    m[0][1] = s[0][1] * m[0][0] + s[1][1] * m[0][1] + s[2][1] * m[0][2];
    m[0][2] = 0;

    m[1][0] = s[0][0] * m[1][0] + s[1][0] * m[1][1] + s[2][0] * m[1][2];
    m[1][1] = s[0][1] * m[1][0] + s[1][1] * m[1][1] + s[2][1] * m[1][2];
    m[1][2] = 0;

    m[2][0] = s[0][0] * m[2][0] + s[1][0] * m[2][1] + s[2][0] * m[2][2];
    m[2][1] = s[0][1] * m[2][0] + s[1][1] * m[2][1] + s[2][1] * m[2][2];
    m[2][2] = 1;
}

static vec3 applyTransform(const float* m, const vec3& point)
{
    mat3f matrix{m};
    return matrix * point;
}

android::Rect TestFrame::computeDisplayFrame(const hwc_frect_t& rect)
{
    int logicalWidth = mDisplayWidth;
    int logicalHeight = mDisplayHeight;
    ui::Rotation orientation = mClient->queryPhysicalOrientation();

    if (orientation == ui::Rotation::Rotation90 || orientation == ui::Rotation::Rotation270)
        std::swap(logicalWidth, logicalHeight);

    return android::Rect(rect.left * logicalWidth, rect.top * logicalHeight,
                         rect.right * logicalWidth, rect.bottom * logicalHeight);
}

int TestFrame::createSurface(const LayerProperty& prop, RenderFunc renderFunc, bool opaque)
{
    int width = prop.Width * mDisplayWidth;
    int height = prop.Height * mDisplayHeight;
    android::Rect displayFrame = computeDisplayFrame(prop.DisplayFrame);

    printf("LayerProperty: %.2fx%.2f format=%d\n", prop.Width, prop.Height, prop.PixelFormat);
    printf("DisplaySize  : %dx%d\n", mDisplayWidth, mDisplayHeight);
    printf("DisplayFrame : %s\n", to_string(displayFrame).c_str());
    printf("createSurface: %dx%d format=%d\n", width, height, prop.PixelFormat);
    sp<TestSurface> surface = mClient->createSurface("TestFrame", prop.PixelFormat, width, height,
                                                     opaque ? ISurfaceComposerClient::eOpaque : 0);

    if (surface != nullptr) {
        ui::Rotation dstRotation = halTransform2Rotation(prop.Transform);
        ui::Rotation bufRotation = dstRotation - mClient->queryPhysicalOrientation();
        printf("buffer transform: %s\n", toCString(bufRotation));

        float matrix[3][3];
        getRotationMatrix(bufRotation, width, height, matrix);
        applyScalingAndTranslate(bufRotation, width, height, displayFrame, matrix);

        surface->hide();
        surface->setMatrix(matrix);
        surface->setAlpha(prop.Alpha);

        // print xy in screen coord
        vec3 coord = applyTransform(&(matrix[0][0]), vec3{width, height, 1.0f});
        printf("coord: %f %f\n", coord.x, coord.y);

        Rect crop{static_cast<int>(width * prop.Crop.left),
                  static_cast<int>(height * prop.Crop.top),
                  static_cast<int>(width * prop.Crop.right),
                  static_cast<int>(height * prop.Crop.bottom)};
        surface->setBufferCrop(crop);

        renderFunc(surface->getSurface(), width, height);

        surface->show(prop.Zorder);

        mSurfaces.push_back(surface);
        return 0;
    }

    return -EINVAL;
}

int TestFrame::createBackgroundSurface(const Color& color)
{
    int w = mDisplayWidth;
    int h = mDisplayHeight;

    printf("createSurface: %dx%d format=%d\n", w, h, HAL_PIXEL_FORMAT_RGBA_8888);

    sp<TestSurface> surface = mClient->createSurface("TestFrame.bg", HAL_PIXEL_FORMAT_RGBA_8888, w,
                                                     h, ISurfaceComposerClient::eOpaque);

    EXPECT_NE(surface.get(), nullptr);

    ui::Rotation bufRotation = ui::Rotation::Rotation0 - mClient->queryPhysicalOrientation();
    printf("buffer transform: %s\n", toCString(bufRotation));

    float matrix[3][3];
    getRotationMatrix(bufRotation, w, h, matrix);

    surface->hide();
    surface->setMatrix(matrix);

    RenderUtils::fillSurfaceRGBA8(surface->getSurface(), color);

    surface->show(1);

    mSurfaces.push_back(surface);

    return 0;
}

} // namespace sunxi

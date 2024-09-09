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

#ifndef _SUNXI_HWC_TEST_UTILS_H_
#define _SUNXI_HWC_TEST_UTILS_H_

#include <functional>
#include <memory>

#include <android/native_window.h>
#include <gtest/gtest.h>
#include <gui/SurfaceControl.h>
#include <hardware/graphics-sunxi.h>
#include <ui/GraphicBuffer.h>
#include <ui/Rect.h>
#include <utils/RefBase.h>

#include "LayerTest.h"

namespace sunxi {

struct Color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;

    static const Color RED;
    static const Color GREEN;
    static const Color BLUE;
    static const Color WHITE;
    static const Color BLACK;
    static const Color TRANSPARENT;
};

using android::GraphicBuffer;
using android::Rect;
using android::sp;
using android::SurfaceControl;

class RenderUtils {
public:
    // Fill a region with the specified color.
    static void fillANativeWindowBufferColor(const ANativeWindow_Buffer& buffer, const Rect& rect,
                                             const Color& color);

    // Fill a region with the specified color.
    static void fillGraphicBufferColor(const sp<GraphicBuffer>& buffer, const Rect& rect,
                                       const Color& color);

    // Check if a region has the specified color.
    static void expectBufferColor(const sp<GraphicBuffer>& outBuffer, uint8_t* pixels,
                                  const Rect& rect, const Color& color, uint8_t tolerance);

    static void fillSurfaceRGBA8(const sp<SurfaceControl>& sc, const Color& color,
                                 bool unlock = true)
    {
        fillSurfaceRGBA8(sc, color.r, color.g, color.b, unlock);
    }

    // Fill an RGBA_8888 formatted surface with a single color.
    static void fillSurfaceRGBA8(const sp<SurfaceControl>& sc, uint8_t r, uint8_t g, uint8_t b,
                                 bool unlock = true);

    static void fillBufferQueueLayerQuadrant(const sp<SurfaceControl>& layer, int32_t bufferWidth,
                                             int32_t bufferHeight, const Color& topLeft,
                                             const Color& topRight, const Color& bottomLeft,
                                             const Color& bottomRight);
};

class TestSurface;
class SurfaceClient;

class TestFrame {
public:
    static std::unique_ptr<TestFrame> create(const TestCaseInfo* args);
    static std::unique_ptr<TestFrame> createYUVTestFrame(const TestCaseInfo* args);
    static std::unique_ptr<TestFrame> createAFBCTestFrame(const TestCaseInfo* args);
    static std::unique_ptr<TestFrame> createPremultTestFrame(const TestCaseInfo* args);

    int show();
   ~TestFrame();


private:
    using RenderFunc = std::function<void(const sp<SurfaceControl>&, int, int)>;

    TestFrame();
    int createBackgroundSurface(const Color& color);
    int createSurface(const LayerProperty& prop, RenderFunc renderFunc, bool opaque = false);
    android::Rect computeDisplayFrame(const hwc_frect_t& rect);

    std::unique_ptr<SurfaceClient> mClient;

    // logical display size in pixel
    int mDisplayWidth;
    int mDisplayHeight;

    std::vector<android::sp<TestSurface>> mSurfaces;
};

} // namespace sunxi

#endif

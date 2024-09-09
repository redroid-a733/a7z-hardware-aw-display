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

#include "TestSurface.h"

#include <binder/ProcessState.h>
#include <ui/DisplayMode.h>
#include <ui/DisplayState.h>
#include <ui/LayerStack.h>
#include <ui/Size.h>

namespace sunxi {

SurfaceClient::SurfaceClient()
{
    android::ProcessState::self()->startThreadPool();
    mDefaultDisplay = SurfaceComposerClient::getPhysicalDisplayToken(
            SurfaceComposerClient::getPhysicalDisplayIds().front());
    mComposerClient = new SurfaceComposerClient;

    ui::DisplayState state;
    SurfaceComposerClient::getDisplayState(mDefaultDisplay, &state);
    mPhysicalDisplayRotation = state.orientation;
}

void SurfaceClient::queryDisplayDimension(int* width, int* height)
{
    ui::DisplayMode mode;
    SurfaceComposerClient::getActiveDisplayMode(mDefaultDisplay, &mode);
    const ui::Size& resolution = mode.resolution;

    *width = resolution.getWidth();
    *height = resolution.getHeight();

    printf("Physical Display Info: %dx%d rotation: %s\n", *width, *height,
           toCString(mPhysicalDisplayRotation));
}

ui::Rotation SurfaceClient::queryPhysicalOrientation()
{
    return mPhysicalDisplayRotation;
}

sp<TestSurface> SurfaceClient::createSurface(const char* name, int32_t format, int width,
                                             int height, int32_t flags)
{
    LayerMetadata metadata = LayerMetadata();
    uint32_t outTransformHint;

    sp<SurfaceControl> surface =
            mComposerClient->createSurface(String8(name), width, height, format, flags, nullptr,
                                           metadata, &outTransformHint);

    sp<TestSurface> result(new TestSurface(surface, width, height));
    return result;
}

TestSurface::TestSurface(const sp<SurfaceControl>& surface, int w, int h)
    : mWidth(w),
      mHeight(h),
      mFlingerSurfaceControl(surface)
{
    mFlingerSurface = mFlingerSurfaceControl->getSurface();
}

TestSurface::~TestSurface() = default;

int TestSurface::lock(ANativeWindow_Buffer* outBuffer)
{
    return mFlingerSurface->lock(outBuffer, nullptr);
}

int TestSurface::unlockAndPost()
{
    return mFlingerSurface->unlockAndPost();
}

int TestSurface::setDisplayWindow(android::Rect& win)
{
    int x = win.left;
    int y = win.top;
    float sx = float(win.width())  / mWidth;
    float sy = float(win.height()) / mHeight;


    asTransaction([&](SurfaceComposerClient::Transaction& t) {
            t.setPosition(mFlingerSurfaceControl, x, y);
            t.setMatrix(mFlingerSurfaceControl, sx, 0, 0, sy);
        });

    return 0;
}

int TestSurface::setTransform(ui::Transform::RotationFlags transform)
{
    mTransform = transform;
    //native_window_set_buffers_transform(static_cast<ANativeWindow*>(mFlingerSurface.get()), NATIVE_WINDOW_TRANSFORM_ROT_270);
    //native_window_set_scaling_mode(static_cast<ANativeWindow*>(mFlingerSurface.get()), NATIVE_WINDOW_SCALING_MODE_SCALE_TO_WINDOW);
    //android_native_rect_t crop{0, 0, mWidth, mHeight};
    //native_window_set_crop(static_cast<ANativeWindow*>(mFlingerSurface.get()), &crop);

    return 0;
}

int TestSurface::setBufferCrop(android::Rect& crop)
{
    android_native_rect_t acrop{crop.left, crop.top, crop.right, crop.bottom};
    native_window_set_crop(static_cast<ANativeWindow*>(mFlingerSurface.get()), &acrop);
    return 0;
}

int TestSurface::show(int zorder)
{
    asTransaction([&](SurfaceComposerClient::Transaction& t) {
            t.setDisplayLayerStack(SurfaceComposerClient::getPhysicalDisplayToken(SurfaceComposerClient::getPhysicalDisplayIds().front()), ui::DEFAULT_LAYER_STACK);
            t.setLayer(mFlingerSurfaceControl, zorder)
            .setPosition(mFlingerSurfaceControl, 0, 0)
            //.setTransformToDisplayInverse(mFlingerSurfaceControl, false)
            .setTransform(mFlingerSurfaceControl, mTransform)
            //.setMatrix(mFlingerSurfaceControl, 0.0f, 1.0f, -1.0f, 0.0f)
            //.setPosition(mFlingerSurfaceControl, 1920, 0)
            //.setMatrix(mFlingerSurfaceControl, 0.0f, -1.0f, 1.0f, 0.0f)
            //.setPosition(mFlingerSurfaceControl, 0, 1200)
            .setMatrix(mFlingerSurfaceControl, mMatrix[0][0], mMatrix[0][1], mMatrix[1][0], mMatrix[1][1])
            .setPosition(mFlingerSurfaceControl, mMatrix[2][0], mMatrix[2][1])
            .setAlpha(mFlingerSurfaceControl, mAlpha)
            .show(mFlingerSurfaceControl);
        });

    return 0;
}

int TestSurface::hide()
{
    asTransaction([&](SurfaceComposerClient::Transaction& t) {
            t.hide(mFlingerSurfaceControl);
        });

    return 0;
}

void TestSurface::asTransaction(
        const std::function<void(SurfaceComposerClient::Transaction&)>& exec)
{
    SurfaceComposerClient::Transaction t;
    exec(t);
    t.apply(true);
}

}; // namespace sunxi

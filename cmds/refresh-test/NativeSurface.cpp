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

#include "NativeSurface.h"

#include <ui/DisplayMode.h>
#include <ui/DisplayState.h>
#include <ui/LayerStack.h>
#include <ui/Size.h>

namespace android {

SurfaceClient::SurfaceClient()
    : mDefaultDisplay(SurfaceComposerClient::getPhysicalDisplayToken(SurfaceComposerClient::getPhysicalDisplayIds().front())),
      mComposerClient(new SurfaceComposerClient) {
    queryDisplayDimension(&mDisplayDimension[0], &mDisplayDimension[1]);
}


void SurfaceClient::queryDisplayDimension(int* width, int* height)
{
    ui::DisplayState state;
    SurfaceComposerClient::getDisplayState(mDefaultDisplay, &state);

    ui::DisplayMode mode;
    SurfaceComposerClient::getActiveDisplayMode(mDefaultDisplay, &mode);
    const ui::Size& resolution = mode.resolution;

    *width  = resolution.getWidth();
    *height = resolution.getHeight();

    if (state.orientation == ui::Rotation::Rotation90 || state.orientation == ui::Rotation::Rotation270)
        std::swap(*width, *height);

    printf("queryDisplayDimension: %dx%d\n", *width, *height);
}

sp<NativeSurface> SurfaceClient::createSurface(const char* name)
{
    LayerMetadata metadata = LayerMetadata();
    uint32_t outTransformHint;

    sp<SurfaceControl> surface = mComposerClient->createSurface(
            String8(name), mDisplayDimension[0], mDisplayDimension[1], PIXEL_FORMAT_RGBA_8888, 0, nullptr, metadata, &outTransformHint);
    sp<NativeSurface> result(new NativeSurface(surface, mDisplayDimension[0], mDisplayDimension[1]));

    printf("Transform hit: %u\n", outTransformHint);
    result->setTransform(ui::Transform::ROT_0);

    auto anw = static_cast<ANativeWindow*>(surface->getSurface().get());
    native_window_api_connect(anw, NATIVE_WINDOW_API_CPU);
    native_window_set_usage(anw, GRALLOC_USAGE_SW_READ_OFTEN | GRALLOC_USAGE_SW_WRITE_OFTEN);

    return result;
}

NativeSurface::NativeSurface(const sp<SurfaceControl>& surface, int w, int h)
    : mWidth(w),
      mHeight(h),
      mFlingerSurfaceControl(surface)
{
    mFlingerSurface = mFlingerSurfaceControl->getSurface();
}

NativeSurface::~NativeSurface() {
    mFlingerSurface = nullptr;
    mFlingerSurfaceControl = nullptr;
}

status_t NativeSurface::setDequeueTimeout(nsecs_t timeout)
{
    return mFlingerSurface->setDequeueTimeout(timeout);
}

status_t NativeSurface::setBufferCount(int count)
{
    auto anw = static_cast<ANativeWindow*>(mFlingerSurface.get());
    return ANativeWindow_setBufferCount(anw, count);
}

int NativeSurface::dequeueBuffer(ANativeWindowBuffer** buffer, int* fenceFd)
{
    auto anw = static_cast<ANativeWindow*>(mFlingerSurface.get());
    return anw->dequeueBuffer(anw, buffer, fenceFd);
}

int NativeSurface::queueBuffer(ANativeWindowBuffer* buffer, int fenceFd)
{
    auto anw = static_cast<ANativeWindow*>(mFlingerSurface.get());
    return anw->queueBuffer(anw, buffer, fenceFd);
}

int NativeSurface::lock(ANativeWindow_Buffer* outBuffer)
{
    return mFlingerSurface->lock(outBuffer, nullptr);
}

int NativeSurface::unlockAndPost()
{
    return mFlingerSurface->unlockAndPost();
}

int NativeSurface::setDisplayWindow(android::Rect& win)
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

int NativeSurface::setTransform(ui::Transform::RotationFlags transform)
{
    mTransform = transform;
    //native_window_set_buffers_transform(static_cast<ANativeWindow*>(mFlingerSurface.get()), transform);
    //native_window_set_scaling_mode(static_cast<ANativeWindow*>(mFlingerSurface.get()), NATIVE_WINDOW_SCALING_MODE_SCALE_TO_WINDOW);
    //android_native_rect_t crop{0, 0, mWidth, mHeight};
    //native_window_set_crop(static_cast<ANativeWindow*>(mFlingerSurface.get()), &crop);

    return 0;
}

int NativeSurface::show(int zorder)
{
    asTransaction([&](SurfaceComposerClient::Transaction& t) {
            t.setDisplayLayerStack(SurfaceComposerClient::getPhysicalDisplayToken(SurfaceComposerClient::getPhysicalDisplayIds().front()), ui::DEFAULT_LAYER_STACK);
            t.setLayer(mFlingerSurfaceControl, zorder)
            .setPosition(mFlingerSurfaceControl, 0, 0)
            .setTransformToDisplayInverse(mFlingerSurfaceControl, false)
            .setTransform(mFlingerSurfaceControl, mTransform)
            .show(mFlingerSurfaceControl);
        });

    return 0;
}

int NativeSurface::hide()
{
    asTransaction([&](SurfaceComposerClient::Transaction& t) {
            t.hide(mFlingerSurfaceControl);
        });

    return 0;
}

void NativeSurface::asTransaction(
        const std::function<void(SurfaceComposerClient::Transaction&)>& exec)
{
    SurfaceComposerClient::Transaction t;
    exec(t);
    t.apply(true);
}

}; // namespace android

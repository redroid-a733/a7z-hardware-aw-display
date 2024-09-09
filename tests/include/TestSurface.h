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

#pragma once

#include <android/native_window.h>
#include <gui/ISurfaceComposer.h>
#include <gui/LayerState.h>
#include <gui/Surface.h>
#include <gui/SurfaceComposerClient.h>
#include <private/gui/ComposerService.h>
#include <ui/Rect.h>
#include <ui/Transform.h>
#include <utils/String8.h>

namespace sunxi {

class TestSurface;

using namespace android;

class SurfaceClient {
public:
    SurfaceClient();
    sp<TestSurface> createSurface(const char* name, int32_t format, int width, int height, int32_t flags = 0);
    void queryDisplayDimension(int* width, int* height);
    ui::Rotation queryPhysicalOrientation();

private:
    sp<IBinder> mDefaultDisplay;
    ui::Rotation mPhysicalDisplayRotation{ui::Rotation::Rotation0};
    sp<SurfaceComposerClient> mComposerClient;
};

class TestSurface: public RefBase {
public:
    TestSurface(const sp<SurfaceControl>& surface, int width, int height);
   ~TestSurface();

    int width()  const { return mWidth;  };
    int height() const { return mHeight; };

    int lock(ANativeWindow_Buffer* outBuffer);
    int unlockAndPost();

    void setMatrix(float matrix[3][3]) { memcpy(mMatrix, matrix, sizeof(float)*9); }
    void setAlpha(float alpha) { mAlpha = alpha; }
    int setTransform(ui::Transform::RotationFlags transform);
    int setDisplayWindow(android::Rect& win);
    int setBufferCrop(android::Rect& crop);
    int show(int zorder);
    int hide();

    const sp<SurfaceControl>& getSurface() { return mFlingerSurfaceControl; }

private:
    void asTransaction(const std::function<void(SurfaceComposerClient::Transaction&)>& exec);

private:
    int mWidth;
    int mHeight;
    sp<SurfaceControl> mFlingerSurfaceControl;
    sp<Surface> mFlingerSurface;
    ui::Transform::RotationFlags mTransform{ui::Transform::ROT_0};
    float mAlpha{1.0f};

    float mMatrix[3][3];
};

} // namespace sunxi

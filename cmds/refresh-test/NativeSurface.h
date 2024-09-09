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

namespace android {

class NativeSurface;

class SurfaceClient {
public:
    SurfaceClient();
    sp<NativeSurface> createSurface(const char* name);
    void queryDisplayDimension(int* width, int* height);

private:
    sp<IBinder> mDefaultDisplay;
    int mDisplayDimension[2];
    sp<SurfaceComposerClient> mComposerClient;
};

class NativeSurface: public RefBase {
public:
    NativeSurface(const sp<SurfaceControl>& surface, int width, int height);
   ~NativeSurface();

    int width()  const { return mWidth;  };
    int height() const { return mHeight; };

    status_t setBufferCount(int count);
    status_t setDequeueTimeout(nsecs_t timeout);
    int dequeueBuffer(ANativeWindowBuffer** buffer, int* fenceFd);
    int queueBuffer(ANativeWindowBuffer* buffer, int fenceFd);

    int lock(ANativeWindow_Buffer* outBuffer);
    int unlockAndPost();

    int setTransform(ui::Transform::RotationFlags transform);
    int setDisplayWindow(android::Rect& win);
    int show(int zorder);
    int hide();

private:
    void asTransaction(const std::function<void(SurfaceComposerClient::Transaction&)>& exec);

private:
    int mWidth;
    int mHeight;
    sp<SurfaceControl> mFlingerSurfaceControl;
    sp<Surface> mFlingerSurface;
    ui::Transform::RotationFlags mTransform{ui::Transform::ROT_0};
};

}; // namespace android

/*
 * Copyright (C) 2024  Allwinnertech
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

#ifndef _SUNXI_GL_H_
#define _SUNXI_GL_H_

#include <stdint.h>
#include <stdlib.h>
#include <thread>
#include <vector>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl31.h>
#include <GLES3/gl3ext.h>

#include <math/mat4.h>
#include <system/window.h>
#include <ui/GraphicBuffer.h>
#include <utils/Errors.h>
#include <utils/String8.h>

#include "EGLNativeBufferCache.h"
#include "Engine2.h"
#include "Sphere.h"

class Render {
public:
    Render();
   ~Render();

    android::status_t init(float aspect);
    void draw(android::sp<android::GraphicBuffer>& buffer);

private:
    std::unique_ptr<sunxi::Engine2> mEngine;
    sunxi::EGLNativeBufferCache EglImageCache;

    std::unique_ptr<sunxi::Mesh> mSphere;
    android::mat4 mProjectionMat, mModelMat, mViewMat;
};

#endif

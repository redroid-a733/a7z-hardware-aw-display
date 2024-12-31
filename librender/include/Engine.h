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

#ifndef __SUNXI_LIBRENDER_ENGINE__
#define __SUNXI_LIBRENDER_ENGINE__

#include "EGLUtils.h"

namespace sunxi {

class EGLNativeBuffer;

class Engine {
public:
    Engine();
    virtual ~Engine();

    int initialize();
    int makeCurrent(bool useProtectedContext);
    int destroy();

    void setViewport(int x, int y, int w, int h);
    virtual int blit();
    int swapBuffer();

    virtual int loadProgram(const char *vertex, const char *fragment);
    void deleteProgram();
    void dumpShaderLog(const char* tag, GLuint shader);
    bool checkShaderLinkStatus(GLuint program);

    int bindExternalTexture(EGLNativeBuffer* image);
    void unbindExternalTexture();

    int bindFramebuffer(EGLNativeBuffer* buffer);
    void unbindFramebuffer();

protected:
    EGLContext createEglContext(EGLDisplay display, EGLConfig config,
            EGLContext shareContext, bool protect);
    EGLSurface createDummyEglPbufferSurface(EGLDisplay display, EGLConfig config, bool protect);

protected:
    EGLContext mEglContext = EGL_NO_CONTEXT;
    EGLDisplay mEglDisplay = EGL_NO_DISPLAY;
    EGLSurface mEglSurface = EGL_NO_SURFACE;

    EGLContext mProtectedEglContext = EGL_NO_CONTEXT;
    EGLSurface mProtectedEglSurface = EGL_NO_SURFACE;

    GLuint mShader;
    GLuint mTexMatrixLocation;
    EGLNativeBuffer* mTextureImage;

    bool mInProtectdContext {false};
};

} // namespace sunxi

#endif // __SUNXI_LIBRENDER_ENGINE__

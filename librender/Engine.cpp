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

#include "debug.h"
#include "Engine.h"
#include "EGLNativeBuffer.h"

#include <math/mat4.h>

namespace sunxi {

Engine::Engine()
    : mShader(0), mTexMatrixLocation(0),
      mTextureImage(nullptr)
{

}

Engine::~Engine()
{

}

static EGLint const pbufferAttrs[] = {
    EGL_RED_SIZE,     8,
    EGL_GREEN_SIZE,   8,
    EGL_BLUE_SIZE,    8,
    EGL_ALPHA_SIZE,   8,
    EGL_BUFFER_SIZE, 32,

    EGL_STENCIL_SIZE, 0,
    EGL_DEPTH_SIZE,  24,
    EGL_SAMPLES,      4,
    EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
    EGL_SURFACE_TYPE,    EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
    /*
     * IMG GPU do not recognize this bit !!!
    EGL_FRAMEBUFFER_TARGET_ANDROID, EGL_TRUE,
    */
    EGL_NONE
};

int Engine::initialize()
{
    EGL(eglBindAPI(EGL_OPENGL_ES_API));

    mEglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGL(eglInitialize(mEglDisplay, 0, 0));

    EGL(eglBindAPI(EGL_OPENGL_ES_API));

    int numConfigs = 0;
    int n = 0;
    if (!eglGetConfigs(mEglDisplay, nullptr, 0, &numConfigs)) {
        ALOGE("eglGetConfigs failed");
        return -EINVAL;
    }

    std::vector<EGLConfig> configs(numConfigs);
    EGLBoolean ret = eglChooseConfig(mEglDisplay, pbufferAttrs, configs.data(), numConfigs, &n);
    if (ret == EGL_FALSE || n == 0) {
        ALOGE("eglChooseConfig error, available config count: %d", n);
        return -EINVAL;
    }

    ALOGI("numConfig: %d, use default config", n);
    EGLConfig eglConfig = configs[0];
    android::String8 info = EGLUtils::printEGLConfiguration(mEglDisplay, eglConfig);
    ALOGI("%s", info.c_str());

    mProtectedEglContext = createEglContext(mEglDisplay, eglConfig, nullptr, true);
    ALOGE_IF(mProtectedEglContext == EGL_NO_CONTEXT, "Can't create protected context");

    mEglContext = createEglContext(mEglDisplay, eglConfig, mProtectedEglContext, false);
    ALOGE_IF(mEglContext == EGL_NO_CONTEXT, "Can't create EGL context");

    mEglSurface = createDummyEglPbufferSurface(mEglDisplay, eglConfig, false);
    eglMakeCurrent(mEglDisplay, mEglSurface, mEglSurface, mEglContext);

    mProtectedEglSurface = createDummyEglPbufferSurface(mEglDisplay, eglConfig, true);

    // Initialize protected EGL Context.
    if (mProtectedEglContext != EGL_NO_CONTEXT) {
        EGLBoolean success = eglMakeCurrent(mEglDisplay, mProtectedEglSurface, mProtectedEglSurface,
                mProtectedEglContext);
        ALOGE_IF(!success, "can't make protected context current");
        success = eglMakeCurrent(mEglDisplay, mEglSurface, mEglSurface, mEglContext);
        LOG_ALWAYS_FATAL_IF(!success, "can't make default context current");
    }

    return 0;
}

EGLContext Engine::createEglContext(EGLDisplay display, EGLConfig config,
        EGLContext shareContext, bool protect)
{
    EGLint contextClientVersion = 3;
    std::vector<EGLint> contextAttributes;

    contextAttributes.reserve(7);
    contextAttributes.push_back(EGL_CONTEXT_CLIENT_VERSION);
    contextAttributes.push_back(contextClientVersion);
    if (protect) {
        contextAttributes.push_back(EGL_PROTECTED_CONTENT_EXT);
        contextAttributes.push_back(EGL_TRUE);
    }
    contextAttributes.push_back(EGL_NONE);

    EGLContext context = eglCreateContext(display, config, shareContext, contextAttributes.data());
    if (context == EGL_NO_CONTEXT) {
        ALOGD("eglCreateContext return error, protected=%d", protect);
    }

    return context;
}

EGLSurface Engine::createDummyEglPbufferSurface(EGLDisplay display, EGLConfig config, bool protect)
{
    std::vector<EGLint> attributes;

    attributes.reserve(7);
    attributes.push_back(EGL_WIDTH);
    attributes.push_back(1);
    attributes.push_back(EGL_HEIGHT);
    attributes.push_back(1);
    if (protect) {
        attributes.push_back(EGL_PROTECTED_CONTENT_EXT);
        attributes.push_back(EGL_TRUE);
    }
    attributes.push_back(EGL_NONE);

    return eglCreatePbufferSurface(display, config, attributes.data());
}

int Engine::makeCurrent(bool useProtectedContext)
{
    const EGLSurface surface = useProtectedContext ? mProtectedEglSurface: mEglSurface;
    const EGLContext context = useProtectedContext ? mProtectedEglContext: mEglContext;
    EGL(eglMakeCurrent(mEglDisplay, surface, surface, context));

    mInProtectdContext = useProtectedContext;

    return 0;
}

int Engine::destroy()
{
    EGL(eglMakeCurrent(mEglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT));
    EGL(eglDestroyContext(mEglDisplay, mEglContext));
    EGL(eglDestroySurface(mEglDisplay, mEglSurface));
    EGL(eglTerminate(mEglDisplay));

    mEglDisplay = EGL_NO_DISPLAY;
    mEglContext = EGL_NO_CONTEXT;
    mEglSurface = EGL_NO_SURFACE;

    return 0;
}

void Engine::dumpShaderLog(const char* tag, GLuint shader)
{
#define INFO_LOG_SIZE (512)

    int success = 0;
    GLchar log[INFO_LOG_SIZE];
    GL(glGetShaderiv(shader, GL_COMPILE_STATUS, &success));
    if (!success) {
        glGetShaderInfoLog(shader, INFO_LOG_SIZE, NULL, log);
        ALOGD("[%s] Shader Failed to compile:\n%s", tag, log);
    }
}

bool Engine::checkShaderLinkStatus(GLuint program)
{
    GLint linkStatus = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linkStatus);
    if (linkStatus != GL_TRUE) {
        GLint bufLength = 0;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &bufLength);
        if (bufLength) {
            char* buf = (char*) malloc(bufLength);
            if (buf) {
                glGetProgramInfoLog(program, bufLength, NULL, buf);
                fprintf(stderr, "Could not link program:\n%s\n", buf);
                free(buf);
            }
        }
        glDeleteProgram(program);
        program = 0;
    }

    return linkStatus;
}

int Engine::loadProgram(const char *vertex, const char *fragment)
{
    mShader = glCreateProgram();

    GLuint v = glCreateShader(GL_VERTEX_SHADER);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER);

    GL(glShaderSource(v, 1, &vertex, nullptr));
    GL(glCompileShader(v));
    dumpShaderLog("vertex", v);

    GL(glShaderSource(f, 1, &fragment, 0));
    GL(glCompileShader(f));
    dumpShaderLog("fragment", f);

    GL(glAttachShader(mShader, v));
    GL(glAttachShader(mShader, f));

    GL(glLinkProgram(mShader));

    if (checkShaderLinkStatus(mShader) != true)
        return -1;

    // get shader texture sampler location
    mTexMatrixLocation = EGLUtils::getUniformLocation(mShader, "texMatrix");

    GL(glDetachShader(mShader, v));
    GL(glDetachShader(mShader, f));

    GL(glDeleteShader(v));
    GL(glDeleteShader(f));

    return 0;
}

void Engine::deleteProgram()
{
    GL(glDeleteProgram(mShader));
}

void Engine::setViewport(int x, int y, int w, int h)
{
    GL(glViewport(x, y, w, h));
}

int Engine::bindExternalTexture(EGLNativeBuffer* image)
{
    mTextureImage = image;

    GL(glActiveTexture(GL_TEXTURE0));
    image->bindAsTexture();

    return 0;
}

void Engine::unbindExternalTexture()
{
    if (mTextureImage != nullptr) {
        uint32_t texName = mTextureImage->getTexture();
        mTextureImage = nullptr;
        GL(glDeleteTextures(1, &texName));
    }
}

int Engine::bindFramebuffer(EGLNativeBuffer* image)
{
    image->bindAsFramebuffer();

    return 0;
}

void Engine::unbindFramebuffer()
{
    GL(glBindRenderbuffer(GL_RENDERBUFFER, 0));
}

int Engine::blit()
{
    GL(glDisable(GL_BLEND));
    GL(glClearColor(1.0f, 0.0f, 0.0f, 1.0f));
    GL(glClear(GL_COLOR_BUFFER_BIT));
    GL(glUseProgram(mShader));

    // update texture uv matrix
    if (mTextureImage)
        GL(glUniformMatrix4fv(mTexMatrixLocation, 1, GL_FALSE,
                    mTextureImage->getTextureMatrix()->asArray()));

    GL(glDrawArrays(GL_TRIANGLE_FAN, 0, 4));
    GL(glFlush());
    return 0;
}

int Engine::swapBuffer()
{
    /*
     * no need to swap buffer, which will emit a EGL_BAD_SURFACE error
     * on protected context
     *
     * EGL(eglSwapBuffers(mEglDisplay,
     *      mInProtectdContext ? mProtectedEglSurface : mEglSurface));
     */

    GL(glFinish());

    return 0;
}

} // namespace sunxi

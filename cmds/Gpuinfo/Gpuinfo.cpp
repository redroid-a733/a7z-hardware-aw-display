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

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <GLES3/gl31.h>
#include <GLES3/gl3ext.h>
#include <vulkan/vulkan.h>

#include <stdio.h>
#include <utils/String8.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using android::String8;

static int initEglEnv();
static void destroyEglEnv();
static String8 queryGLInfo();

int main(int, char**)
{
    uint32_t apiVersion = 0;
    VkResult result = vkEnumerateInstanceVersion(&apiVersion);
    if (result != VK_SUCCESS)
        printf("no vulkan supported!\n");
    printf("\nVulkan Version = %d.%d\n", VK_API_VERSION_MAJOR(apiVersion), VK_API_VERSION_MINOR(apiVersion));

    std::ifstream t("/sys/module/mali_kbase/version");
    if (t.is_open()) {
        std::stringstream buffer;
        buffer << t.rdbuf();
        std::string driverVersion(buffer.str());
        printf("Mali GPU DDK version: %s\n", driverVersion.c_str());
    }

    initEglEnv();
    String8 info = queryGLInfo();
    printf("%s\n", info.c_str());
    destroyEglEnv();

    return 0;
}

static EGLContext createEglContext(EGLDisplay display, EGLConfig config,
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
        printf("eglCreateContext return error, protected=%d\n", protect);
    }

    return context;
}

static EGLContext eglContext = EGL_NO_CONTEXT;
static EGLDisplay eglDisplay = EGL_NO_DISPLAY;

static int initEglEnv()
{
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
        EGL_RECORDABLE_ANDROID, EGL_TRUE,
        EGL_FRAMEBUFFER_TARGET_ANDROID, EGL_TRUE,
        EGL_NONE
    };

    eglBindAPI(EGL_OPENGL_ES_API);
    eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(eglDisplay, 0, 0);

    int numConfigs = 0;
    int n = 0;
    if (!eglGetConfigs(eglDisplay, nullptr, 0, &numConfigs)) {
        printf("eglGetConfigs failed\n");
        return -EINVAL;
    }

    std::vector<EGLConfig> configs(numConfigs);
    if (eglChooseConfig(eglDisplay, pbufferAttrs, configs.data(), numConfigs, &n) == EGL_FALSE) {
        return -EINVAL;
    }
    EGLConfig eglConfig = configs[0];

    eglContext = createEglContext(eglDisplay, eglConfig, nullptr, false);
    if (eglContext == EGL_NO_CONTEXT) {
        printf("Can't create EGL context\n");
        return -EINVAL;
    }

    EGLBoolean success = eglMakeCurrent(eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, eglContext);
    if(!success)
        printf("can't make protected context current\n");

    return 0;
}

static void destroyEglEnv()
{
    eglMakeCurrent(eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(eglDisplay, eglContext);
    eglTerminate(eglDisplay);
}

static String8 printGLString(const char* name, GLenum s) {
    String8 msg;
    const char* v = reinterpret_cast<const char*>(glGetString(s));
    msg.appendFormat("GL %s = %s\n", name, v);
    return msg;
}

static String8 printEglExtensions()
{
    const char* v = eglQueryString(eglDisplay, EGL_EXTENSIONS);
    String8 msg;
    msg.appendFormat("EGL_EXTENSIONS = %s\n", v);
    return msg;
}

static String8 queryGLInfo() {
    String8 result;
    result += printGLString("Version", GL_VERSION);
    result += printGLString("Vendor", GL_VENDOR);
    result += printGLString("Renderer", GL_RENDERER);
    result += printGLString("Extensions", GL_EXTENSIONS);
    result += printEglExtensions();
    return result;
}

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

#include <stdint.h>
#include <iostream>

#include <math/TVecHelpers.h>
#include <math/quat.h>
#include <utils/Timers.h>

#include "Box.h"
#include "EGLUtils.h"
#include "SimpleRender.h"

SimpleRender::SimpleRender() {}
SimpleRender::~SimpleRender() {}

const char* fullscreen_vertex_shader2 =""
"#version 300 es                                                 \n"
"precision highp float;                                          \n"
"layout(location = 0) in vec3 aPos;                              \n"
"                                                                \n"
"uniform mat4 model;                                             \n"
"uniform mat4 view;                                              \n"
"uniform mat4 projection;                                        \n"
"                                                                \n"
"void main()                                                     \n"
"{                                                               \n"
"    gl_Position = projection * view * model * vec4(aPos, 1.0);  \n"
"}                                                               \n";

const char* fragment_shader2 =""
"#version 300 es                                                 \n"
"#extension GL_OES_EGL_image_external_essl3 : enable             \n"
"#extension GL_EXT_YUV_target : enable                           \n"
"precision highp float;                                          \n"
"uniform vec2 screen_size;                                       \n"
"uniform vec2 coffset;                                           \n"
"out vec4 fs_color;                                              \n"
"                                                                \n"
"void main()                                                     \n"
"{                                                               \n"
"    fs_color = vec4(1.0, 1.0, 0.5, 1.0);                        \n"
"    fs_color.r = gl_FragCoord.x / screen_size.x;                \n"
"    fs_color.g = gl_FragCoord.y / screen_size.y;                \n"
"    fs_color.r = fs_color.r + coffset.x;                        \n"
"    if (fs_color.r > 1.0) fs_color.r = (2.0 - fs_color.r);      \n"
"    fs_color.g = fs_color.g + coffset.y;                        \n"
"    if (fs_color.g > 1.0) fs_color.g = (2.0 - fs_color.g);      \n"
"    //fs_color = fs_color * 0.5 + 0.5;                          \n"
"}                                                               \n";

android::status_t SimpleRender::init()
{
    // init render engine
    mEngine = std::make_unique<sunxi::Engine2>();
    mEngine->initialize();
    int err = mEngine->loadProgram(fullscreen_vertex_shader2, fragment_shader2);
    if (err != 0) {
        printf("Link shader program failed!\n");
        exit(1);
    }
    android::String8 info = sunxi::EGLUtils::printGLInfo();
    printf("OpenGL ES info:\n%s\n", info.c_str());

    mBox = std::make_unique<Box>();
    mEngine->uploadBuffers(mBox.get());

    return android::OK;
}

void SimpleRender::draw(android::sp<android::GraphicBuffer>& buffer)
{
    sunxi::EGLNativeBuffer* img = EglImageCache.wrap(buffer->getNativeBuffer()->handle);
    mEngine->makeCurrent(false);
    mEngine->bindFramebuffer(img);
    mEngine->setViewport(0, 0, img->getWidth(), img->getHeight());
    mEngine->setWindowSize(img->getWidth(), img->getHeight());

    float now = systemTime(SYSTEM_TIME_MONOTONIC) / 1000000000.0f;
    float dalte = (sin(now) + 1.0f) / 2.0f;
    mEngine->setUniform2fv("coffset", dalte, dalte);

    mEngine->blit();
    mEngine->swapBuffer();
}


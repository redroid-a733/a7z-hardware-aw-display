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

#include "EGLUtils.h"
#include "Sphere.h"
#include "render.h"

Render::Render() {}
Render::~Render() {}

const char* fullscreen_vertex_shader =""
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

const char* fragment_shader =""
"#version 300 es                                                 \n"
"#extension GL_OES_EGL_image_external_essl3 : enable             \n"
"#extension GL_EXT_YUV_target : enable                           \n"
"precision highp float;                                          \n"
"out vec4 fs_color;                                              \n"
"                                                                \n"
"void main()                                                     \n"
"{                                                               \n"
"    fs_color = vec4(1.0, 0.5, 0.31, 1.0);                       \n"
"}                                                               \n";

android::status_t Render::init(float aspect)
{
    // init render engine
    mEngine = std::make_unique<sunxi::Engine2>();
    mEngine->initialize();
    int err = mEngine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        printf("Link shader program failed!\n");
        exit(1);
    }
    android::String8 info = sunxi::EGLUtils::printGLInfo();
    printf("OpenGL ES info:\n%s\n", info.c_str());

    mSphere = std::make_unique<Sphere>();
    printf("Total indices: %zu\n", mSphere->indices.size());

    mProjectionMat = android::mat4::perspective(30.0f, aspect, 0.1f, 100.0f);
    mEngine->setProjectionMatrix(mProjectionMat);

    std::cout << "Projection Matrix: " << std::endl;
    std::cout << mProjectionMat << std::endl;

    android::vec3 eye{0, 0, 3.0f};
    android::vec3 center{0, 0, 0};
    android::vec3 up{0, 1.0f, 0};
    android::mat4 view = android::mat4::lookAt(eye, center, up);
    mEngine->setViewMatrix(view);

    std::cout << "View Matrix: " << std::endl;
    std::cout << view << std::endl;

    mEngine->uploadBuffers(mSphere.get());

    return android::OK;
}

void Render::draw(android::sp<android::GraphicBuffer>& buffer)
{
    sunxi::EGLNativeBuffer* img = EglImageCache.wrap(buffer->getNativeBuffer()->handle);
    mEngine->makeCurrent(false);
    mEngine->bindFramebuffer(img);
    mEngine->setViewport(0, 0, img->getWidth(), img->getHeight());
    mEngine->blit();
    mEngine->swapBuffer();
}


/*
 * Copyright (C) 2024  Allwinnertech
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

#include <gtest/gtest.h>

#include "BufferGenerator.h"
#include "EGLNativeBufferCache.h"
#include "Engine.h"
#include "HwcTestUtils.h"
#include "awdisp_utils.h"
#include "debug.h"

namespace sunxi {

class RenderEngine : public Engine {
public:
    RenderEngine();
   ~RenderEngine();

    void bindVec4(GLint location, float v[4]) const;
    void bindVec3(GLint location, const float* v, uint32_t count) const;
    void bindInt32(GLint location, const int v) const;
    void setColorSpace(int cs);
    void setRenderPattern(int pattern);

    int draw(float width, float height);

private:
    // 0 -- yuv color space, 1 -- rgb color space
    int mColorSpace{0};
    int mPattern{0};
};

RenderEngine::RenderEngine() : Engine() {}

RenderEngine::~RenderEngine()
{

}

int RenderEngine::draw(float width, float height)
{
    GL(glDisable(GL_BLEND));
    GL(glClearColor(1.0f, 0.0f, 0.0f, 1.0f));
    GL(glClear(GL_COLOR_BUFFER_BIT));
    GL(glUseProgram(mShader));

    float size[4] = {width, height, 0, 0};
    bindVec4(0, size);

    bindInt32(1, mColorSpace);
    bindInt32(2, mPattern);

    GL(glDrawArrays(GL_TRIANGLE_FAN, 0, 4));
    GL(glFlush());

    return 0;
}

void RenderEngine::bindVec4(GLint location, float v[4]) const
{
    GL(glUniform4f(location, v[0], v[1], v[2], v[3]));
}

void RenderEngine::bindVec3(GLint location, const float* v, uint32_t count) const
{
    glUniform3fv(location, count, v);
}

void RenderEngine::bindInt32(GLint location, const int v) const
{
    glUniform1i(location, v);
}

void RenderEngine::setColorSpace(int cs)
{
    mColorSpace = cs;
}

void RenderEngine::setRenderPattern(int pattern)
{
    mPattern = pattern;
}

const char* vertex_shader =
        ""
        "#version 300 es                                                            \n"
        "precision highp float;                                                     \n"
        "out vec2 uv;                                                               \n"
        "void main()                                                                \n"
        "{                                                                          \n"
        "    vec2 positions[4];                                                     \n"
        "    positions[0] = vec2(-1.0f,  1.0f);                                     \n"
        "    positions[1] = vec2(-1.0f, -1.0f);                                     \n"
        "    positions[2] = vec2( 1.0f, -1.0f);                                     \n"
        "    positions[3] = vec2( 1.0f,  1.0f);                                     \n"
        "    vec2 uvs[4];                                                           \n"
        "    uvs[0] = vec2(0.0f,  0.0f);                                            \n"
        "    uvs[1] = vec2(0.0f,  1.0f);                                            \n"
        "    uvs[2] = vec2(1.0f,  1.0f);                                            \n"
        "    uvs[3] = vec2(1.0f,  0.0f);                                            \n"
        "    gl_Position = vec4(positions[gl_VertexID], -1.0f, 1.0f);               \n"
        "    vec4 texCoords = vec4(uvs[gl_VertexID], 0.0f, 1.0f);                   \n"
        "    uv = texCoords.st;                                                     \n"
        "}                                                                          \n";

const char* fragment_shader =
        ""
        "#version 300 es                                                            \n"
        "#extension GL_OES_EGL_image_external_essl3 : enable                        \n"
        "#extension GL_EXT_YUV_target : enable                                      \n"
        "precision highp float;                                                     \n"
        "precision highp sampler2D;                                                 \n"
        "                                                                           \n"
        "layout(location = 0) uniform vec4 resolution;                              \n"
        "layout(location = 1) uniform int output_rgb;                               \n"
        "layout(location = 2) uniform int pattern;                                  \n"
        "                                                                           \n"
        "uniform __samplerExternal2DY2YEXT externalTexture;                         \n"
        "                                                                           \n"
        "in vec2 uv;                                                                \n"
        "out vec4 fs_color;                                                         \n"
        "                                                                           \n"
        "void main()                                                                \n"
        "{                                                                          \n"
        "    vec2 flipped = vec2(uv.x, 1.0 - uv.y);                                 \n"
        "    float xstep = resolution.x / 16.0f;                                    \n"
        "    float colorg = floor(gl_FragCoord.x / xstep) / 16.0f;                  \n"
        "    colorg = min(colorg, 1.0f);                                            \n"
        "    vec4 yuvTex = vec4(1.0f, colorg, 0.1f, 1.0f);                          \n"
        "    if (pattern == 1)                                                      \n"
        "       yuvTex = vec4(1.0f, 1.0f, 1.0f, 1.0f);                              \n"
        "    if (pattern == 2)                                                      \n"
        "       yuvTex = vec4(0.5f, 0.5f, 0.5f, 0.5f);                              \n"
        "    vec3 rgbTex = vec3(yuvTex.x, yuvTex.y, yuvTex.z);                      \n"
        "    if (output_rgb == 0)                                                   \n"
        "       rgbTex = rgb_2_yuv(yuvTex.xyz, itu_709);                            \n"
        "    fs_color = vec4(rgbTex, yuvTex.a);                                     \n"
        "}                                                                          \n";

BufferGenerator::BufferGenerator()
{
    mEngine = std::make_unique<RenderEngine>();
    EXPECT_NE(mEngine.get(), nullptr);

    mEngine->initialize();
    EXPECT_EQ(mEngine->loadProgram(vertex_shader, fragment_shader), 0);

    mCache = std::make_unique<EGLNativeBufferCache>();
    EXPECT_NE(mCache.get(), nullptr);
}

BufferGenerator::~BufferGenerator()
{
    mEngine->destroy();
}

int BufferGenerator::render(android::sp<android::GraphicBuffer>& buffer)
{
    sunxi::EGLNativeBuffer* fb = mCache->wrap(buffer);

    mEngine->makeCurrent(false);
    mEngine->bindFramebuffer(fb);
    mEngine->setViewport(0, 0, fb->getWidth(), fb->getHeight());
    mEngine->setColorSpace(isYuvFormat(buffer->getPixelFormat()) ? 0 : 1);
    mEngine->setRenderPattern(mPattern);
    mEngine->draw(fb->getWidth(), fb->getHeight());
    mEngine->swapBuffer();

    return 0;
}

} // namespace sunxi


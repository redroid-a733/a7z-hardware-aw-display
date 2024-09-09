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

#include "postprocess-dummy.h"

namespace sunxi {

const char* fullscreen_vertex_shader =
        ""
        "#version 300 es                                                            \n"
        "precision highp float;                                                     \n"
        "out vec2 uv;                                                               \n"
        "uniform mat4 texMatrix;                                                    \n"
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
        "    uv = (texMatrix * texCoords).st;                                       \n"
        "}                                                                          \n";

const char* fragment_shader =
        ""
        "#version 300 es                                                            \n"
        "#extension GL_OES_EGL_image_external_essl3 : enable                        \n"
        "#extension GL_EXT_YUV_target : enable                                      \n"
        "precision highp float;                                                     \n"
        "precision highp sampler2D;                                                 \n"
        "uniform __samplerExternal2DY2YEXT externalTexture;                         \n"
        "                                                                           \n"
        "in vec2 uv;                                                                \n"
        "layout(yuv) out vec4 fs_color;                                             \n"
        "                                                                           \n"
        "void main()                                                                \n"
        "{                                                                          \n"
        "    vec2 flipped = vec2(uv.x, 1.0 - uv.y);                                 \n"
        "    fs_color = texture(externalTexture, flipped);                          \n"
        "}                                                                          \n";

PostProcessDummy::PostProcessDummy()  = default;
PostProcessDummy::~PostProcessDummy() = default;

int PostProcessDummy::initialize()
{
    mRenderEngine = std::make_unique<Engine>();
    mRenderEngine->initialize();

    int err = mRenderEngine->loadProgram(fullscreen_vertex_shader, fragment_shader);
    if (err != 0) {
        ALOGE("postprocess-dummy: link shader program failed!");
        return -1;
    }
    return 0;
}

int PostProcessDummy::terminated()
{
    mRenderEngine->unbindExternalTexture();
    mRenderEngine->unbindFramebuffer();

    mInputTextureCache.clear();
    mOutputCache.clear();

    mRenderEngine->deleteProgram();
    mRenderEngine->destroy();

    return 0;
}

static inline int  width(const hwc_rect_t& rect) { return std::max(0, (rect.right  - rect.left)); }
static inline int height(const hwc_rect_t& rect) { return std::max(0, (rect.bottom - rect.top )); }

bool PostProcessDummy::capable(const Input& in, Output& out)
{
    out.width  =  width(in.displayFrame) & (~0x3); // width and height should be aligned by 4
    out.height = height(in.displayFrame) & (~0x3); // width and height should be aligned by 4
    out.format = in.format;

    if (in.transform == HWC_TRANSFORM_ROT_90 || in.transform == HWC_TRANSFORM_ROT_270)
        std::swap(out.width, out.height);

    return true;
}

int PostProcessDummy::perform(const Input& in, ANativeWindowBuffer* outBuf)
{
    mInputTextureCache.updateProtectedProperty(false);
    mOutputCache.updateProtectedProperty(false);

    auto texture = createInputTexture(in.source);
    auto framebuffer = createOutputBuffer(outBuf);

    texture->setTextureCrop(in.crop);

    mRenderEngine->makeCurrent(false);
    mRenderEngine->bindExternalTexture(texture);
    mRenderEngine->bindFramebuffer(framebuffer);
    mRenderEngine->setViewport(0, 0, framebuffer->getWidth(), framebuffer->getHeight());
    mRenderEngine->blit();
    mRenderEngine->swapBuffer();

    return 0;
}

EGLNativeBuffer* PostProcessDummy::createOutputBuffer(ANativeWindowBuffer* outBuf)
{
    android::sp<android::GraphicBuffer> gbuf = android::GraphicBuffer::from(outBuf);
    return mOutputCache.wrap(gbuf);
}

EGLNativeBuffer* PostProcessDummy::createInputTexture(buffer_handle_t handle)
{
    return mInputTextureCache.wrap(handle);
}

} // namespace sunxi

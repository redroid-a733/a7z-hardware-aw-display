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

#include "scale_helper.h"

namespace sunxi {

const char* scale_vertex_shader =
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

const char* scale_fragment_shader =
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

ScaleHelper::ScaleHelper()  = default;
ScaleHelper::~ScaleHelper() = default;

int ScaleHelper::initialize()
{
    mRenderEngine = std::make_unique<Engine>();
    mRenderEngine->initialize();

    int err = mRenderEngine->loadProgram(scale_vertex_shader, scale_fragment_shader);
    if (err != 0) {
        ALOGE("postprocess-dummy: link shader program failed!");
        return -1;
    }
    return 0;
}

int ScaleHelper::terminated()
{
    mRenderEngine->unbindExternalTexture();
    mRenderEngine->unbindFramebuffer();

    mInputTextureCache.clear();
    mOutputCache.clear();

    mRenderEngine->deleteProgram();
    mRenderEngine->destroy();

    return 0;
}

bool ScaleHelper::capable(const PostProcess::Input& in, PostProcess::Output& out)
{
    (void)(in);
    (void)(out);
    return true;
}

int ScaleHelper::perform(const PostProcess::Input& in, ANativeWindowBuffer* outBuf)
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

EGLNativeBuffer* ScaleHelper::createOutputBuffer(ANativeWindowBuffer* outBuf)
{
    android::sp<android::GraphicBuffer> gbuf = android::GraphicBuffer::from(outBuf);
    return mOutputCache.wrap(gbuf);
}

EGLNativeBuffer* ScaleHelper::createInputTexture(buffer_handle_t handle)
{
    return mInputTextureCache.wrap(handle);
}

} // namespace sunxi

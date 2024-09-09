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

const char* fullscreen_vertex_shader = ""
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

#if 0
const char* fullscreen_vertex_shader = ""
"#version 300 es                                                            \n"
"precision highp float;                                                     \n"
"out vec2 uv;                                                               \n"
"void main()                                                                \n"
"{                                                                          \n"
"    vec2 positions[3];                                                     \n"
"    positions[0] = vec2(-1.0f,  3.0f);                                     \n"
"    positions[1] = vec2(-1.0f, -1.0f);                                     \n"
"    positions[2] = vec2( 3.0f, -1.0f);                                     \n"
"    vec2 uvs[3];                                                           \n"
"    uvs[0] = vec2(0.0f, -1.0f);                                            \n"
"    uvs[1] = vec2(0.0f,  1.0f);                                            \n"
"    uvs[2] = vec2(2.0f,  1.0f);                                            \n"
"    gl_Position = vec4(positions[gl_VertexID], -1.0f, 1.0f);               \n"
"    uv = uvs[gl_VertexID];                                                 \n"
"}\n";
#endif

#if 0
const char* fragment_shader = ""
"#version 300 es                                                            \n"
"#extension GL_OES_EGL_image_external_essl3 : enable\n"
"#extension GL_EXT_YUV_target : enable\n"
"precision highp float;                                                     \n"
"precision highp sampler2D;                                                 \n"
"uniform __samplerExternal2DY2YEXT externalTexture;                         \n"
"                                                                           \n"
"in vec2 uv;                                                                \n"
"out vec4 fs_color;                                                         \n"
"                                                                           \n"
"void main()                                                                \n"
"{                                                                          \n"
"    vec2 flipped = vec2(uv.x, 1.0 - uv.y);                                 \n"
"    vec4 yuvTex = texture(externalTexture, flipped);                       \n"
"    vec3 rgbTex = yuv_2_rgb(yuvTex.xyz, itu_709);                          \n"
"    fs_color = vec4(rgbTex, 1.0);                                          \n"
"}                                                                          \n";
#endif

#ifdef AFBC_CONVERT
const char* fragment_shader = ""
"#version 300 es                                                            \n"
"#extension GL_OES_EGL_image_external_essl3 : enable\n"
"#extension GL_EXT_YUV_target : enable\n"
"precision highp float;                                                     \n"
"precision highp sampler2D;                                                 \n"
"uniform __samplerExternal2DY2YEXT externalTexture;                         \n"
"                                                                           \n"
"in vec2 uv;                                                                \n"
"out vec4 fs_color;                                                         \n"
"                                                                           \n"
"void main()                                                                \n"
"{                                                                          \n"
"    vec2 flipped = vec2(uv.x, 1.0 - uv.y);                                 \n"
"    vec4 yuvTex = texture(externalTexture, flipped);                       \n"
"    vec3 rgbTex = rgb_2_yuv(yuvTex.xyz, itu_709);                          \n"
"    fs_color = vec4(rgbTex, 1.0);                                          \n"
"}                                                                          \n";
#else

const char* fragment_shader = ""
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
#endif

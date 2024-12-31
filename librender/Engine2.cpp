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

#include "Engine2.h"
#include "GLES3/gl3.h"
#include "debug.h"

namespace sunxi {

Engine2::Engine2()
    : Engine(),
      mModelMatLocation(0),
      mViewMatLocation(0),
      mProjectionMatLocation(0),
      mScreenSizeLocation(0)
{
}
Engine2::~Engine2() {}

int Engine2::loadProgram(const char* vertex, const char* fragment)
{
    if (Engine::loadProgram(vertex, fragment) == 0) {
        mModelMatLocation = EGLUtils::getUniformLocation(mShader, "model");
        mViewMatLocation = EGLUtils::getUniformLocation(mShader, "view");
        mProjectionMatLocation = EGLUtils::getUniformLocation(mShader, "projection");
        mScreenSizeLocation = EGLUtils::getUniformLocation(mShader, "screen_size");
    }

    return 0;
}

void Engine2::setModelMatrix(const mat4& model)
{
    mModelMatrix = model;
}

void Engine2::setViewMatrix(const mat4& view)
{
    mViewMatrix = view;
}

void Engine2::setProjectionMatrix(const mat4& projection)
{
    mProjectionMatrix = projection;
}

void Engine2::setWindowSize(int w, int h)
{
    mScreenSize[0] = w;
    mScreenSize[1] = h;
}

void Engine2::setUniform2fv(const char* name, float x, float y)
{
    GLuint cl = EGLUtils::getUniformLocation(mShader, name);
    float dat[2] = {x, y};
    GL(glUniform2fv(cl, 1, dat));
}

int Engine2::uploadBuffers(const Mesh* mesh)
{
    GL(glGenVertexArrays(1, &mVAO));
    GL(glGenBuffers(1, &mVBO));
    GL(glGenBuffers(1, &mEBO));

    GL(glBindVertexArray(mVAO));
    GL(glBindBuffer(GL_ARRAY_BUFFER, mVBO));
    GL(glBufferData(GL_ARRAY_BUFFER, mesh->vertices.size() * sizeof(Vertex), mesh->vertices.data(),
            GL_STATIC_DRAW));
    GL(glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0));

    GL(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mEBO));
    GL(glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh->indices.size() * sizeof(GLuint),
            mesh->indices.data(), GL_STATIC_DRAW));
    GL(glEnableVertexAttribArray(0));

    mIndicesCount = (GLsizei)mesh->indices.size();

    //GL(glPolygonModeNV(GL_FRONT_AND_BACK, GL_LINE_NV));
    return 0;
}

int Engine2::blit()
{
    //GL(glDisable(GL_BLEND));
    GL(glClearColor(0.0f, 0.0f, 0.0f, 1.0f));
    GL(glClear(GL_COLOR_BUFFER_BIT));
    GL(glUseProgram(mShader));

    GL(glUniformMatrix4fv(mProjectionMatLocation, 1, GL_FALSE, mProjectionMatrix.asArray()));
    GL(glUniformMatrix4fv(mViewMatLocation, 1, GL_FALSE, mViewMatrix.asArray()));
    GL(glUniformMatrix4fv(mModelMatLocation, 1, GL_FALSE, mModelMatrix.asArray()));
    GL(glUniform2fv(mScreenSizeLocation, 1, mScreenSize));

    GL(glBindVertexArray(mVAO));
    GL(glDrawElements(GL_TRIANGLES, mIndicesCount, GL_UNSIGNED_INT, (void*)0));

    GL(glFlush());

    return 0;
}

} // namespace sunxi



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

#include <math/mat4.h>

#include "Engine.h"
#include "Mesh.h"

namespace sunxi {

using android::mat4;

class Engine2 : public Engine {
public:
    Engine2();
   ~Engine2();

    int loadProgram(const char* vertex, const char* fragment) override;
    int uploadBuffers(const Mesh* mesh);
    int blit() override;

    void setModelMatrix(const mat4& model);
    void setViewMatrix(const mat4& view);
    void setProjectionMatrix(const mat4& projection);
    void setWindowSize(int w, int h);
    void setUniform2fv(const char* name, float x, float y);

private:
    GLuint mVBO, mVAO, mEBO;
    GLuint mModelMatLocation, mViewMatLocation, mProjectionMatLocation;
    GLuint mScreenSizeLocation;

    mat4 mModelMatrix;
    mat4 mViewMatrix;
    mat4 mProjectionMatrix;

    GLsizei mIndicesCount;
    float mScreenSize[2];
};

} // namespace sunxi

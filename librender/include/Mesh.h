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

#ifndef _MESH_H_
#define _MESH_H_

#include <assert.h>
#include <cmath>
#include <vector>

namespace sunxi {

struct Vec2 {
    Vec2(float x = 0.0, float y = 0.0) : x(x), y(y) {}
    float x, y;
};

struct Vec3 {
    Vec3(float x = 0.0, float y = 0.0, float z = 0.0) : x(x), y(y), z(z) {}
    float x, y, z;
    Vec3 normalize() const
    {
        float len = sqrt(x * x + y * y + z * z);
        assert(len != 0);
        return Vec3{x / len, y / len, z / len};
    }
};

struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec2 texCoord;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
};

} // namespace sunxi

#endif

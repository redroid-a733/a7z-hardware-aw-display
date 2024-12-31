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

#ifndef _SPHERE_H_
#define _SPHERE_H_

#include "Mesh.h"

class Box : public sunxi::Mesh {
public:
    Box() { generateData(); }
   ~Box(){};

private:
    void generateData()
    {

        float vs[4][4] = {
            {-0.9f, -0.9f, 1.0f, 1.0f},
            { 0.9f, -0.9f, 0.0f, 1.0f},
            { 0.9f,  0.9f, 0.0f, 0.0f},
            {-0.9f,  0.9f, 1.0f, 0.0f},
        };

        for (int i = 0; i < 4; i++) {
            sunxi::Vertex vertex;
            vertex.position = sunxi::Vec3(vs[i][0], vs[i][1], 0.0f);
            vertex.normal = vertex.position.normalize();
            vertex.texCoord = sunxi::Vec2(vs[i][2], vs[i][3]);
            vertices.push_back(vertex);
        }

        indices.push_back(0);
        indices.push_back(1);
        indices.push_back(2);
        indices.push_back(0);
        indices.push_back(2);
        indices.push_back(3);
    }
};

#endif

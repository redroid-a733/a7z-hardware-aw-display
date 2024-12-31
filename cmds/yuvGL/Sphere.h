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

class Sphere : public sunxi::Mesh {
public:
    Sphere(float radius = 1.0f, int xSegNum = 180, int ySegNum = 180)
        : m_radius(radius), m_xSegNum(xSegNum), m_ySegNum(ySegNum)
    {
        generateData();
    }
   ~Sphere(){};

private:
    void generateData()
    {
        const float PI = static_cast<float>(3.141592653589793);
        const float HalfPI = float(PI / 2.0);
        float dYaw = 2.0f * PI / float(m_xSegNum);
        float dPitch = PI / float(m_ySegNum);
        for (int i = 0; i <= m_xSegNum; ++i) {
            float yaw = i * dYaw;
            float U = (float)i / (float)m_xSegNum;
            for (int j = 0; j <= m_ySegNum; ++j) {
                float pitch = -HalfPI - j * dPitch;
                float V = (float)j / (float)m_ySegNum;
                float x = m_radius * cos(pitch) * cos(yaw);
                float y = m_radius * cos(pitch) * sin(yaw);
                float z = m_radius * sin(pitch);

                sunxi::Vertex vertex;
                vertex.position = sunxi::Vec3(x, y, z);
                vertex.normal = vertex.position.normalize();
                vertex.texCoord = sunxi::Vec2(U, V);
                vertices.push_back(vertex);
            }
        }

        for (int i = 0; i < m_xSegNum; ++i) {
            for (int j = 0; j < m_ySegNum; ++j) {
                indices.push_back(i * (m_ySegNum + 1) + j);
                indices.push_back((i + 1) * (m_ySegNum + 1) + j);
                indices.push_back(i * (m_ySegNum + 1) + j + 1);

                indices.push_back(i * (m_ySegNum + 1) + j + 1);
                indices.push_back((i + 1) * (m_ySegNum + 1) + j);
                indices.push_back((i + 1) * (m_ySegNum + 1) + j + 1);
            }
        }
    }

private:
    float m_radius;
    int m_xSegNum;
    int m_ySegNum;
};

#endif

/*
 * Copyright (C) 2023  Allwinnertech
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

#ifndef AFBC_BUFFER_GEN_H_
#define AFBC_BUFFER_GEN_H_

namespace sunxi {

class AFBCBufferGen {
public:
    AFBCBufferGen();
    android::sp<android::GraphicBuffer> create(int width, int height, int format);

private:
    int setupRGBATexSurface(android::GraphicBuffer* gbuf);
};

}; // namespace sunxi
#endif

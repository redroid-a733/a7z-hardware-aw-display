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

#ifndef _SUNXI_BUFFER_GENERATOR_H_
#define _SUNXI_BUFFER_GENERATOR_H_

#include <ui/GraphicBuffer.h>

namespace sunxi {

class RenderEngine;
class EGLNativeBufferCache;

class BufferGenerator {
public:
    BufferGenerator();
   ~BufferGenerator();

    void setRenderPattern(int pattern) { mPattern = pattern; }
    int render(android::sp<android::GraphicBuffer>& buffer);

private:
    std::unique_ptr<RenderEngine> mEngine;
    std::unique_ptr<EGLNativeBufferCache> mCache;
    int mPattern{0};
};

} // namespace sunxi

#endif

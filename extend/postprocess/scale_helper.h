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

#ifndef _SUNXI_SCALE_HEPLER_H_
#define _SUNXI_SCALE_HEPLER_H_

#include <postprocess/postprocess.h>

#include "EGLNativeBufferCache.h"
#include "Engine.h"

namespace sunxi {

class ScaleHelper {
public:
    ScaleHelper();
   ~ScaleHelper();

    int initialize();
    int terminated();
    bool capable(const PostProcess::Input& in, PostProcess::Output& out);
    int perform(const PostProcess::Input& in, ANativeWindowBuffer* outBuf);


private:
    std::unique_ptr<Engine> mRenderEngine;
    /*
     * EGLNativeBufferCache wrapper the buffer_handle_t or GraphicBuffer as EglImage.
     */
    EGLNativeBufferCache mInputTextureCache;
    EGLNativeBufferCache mOutputCache;
    EGLNativeBuffer* createInputTexture(buffer_handle_t handle);
    EGLNativeBuffer* createOutputBuffer(ANativeWindowBuffer* buffer);
};

} // namespace sunxi
#endif

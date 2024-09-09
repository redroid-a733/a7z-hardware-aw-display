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

#ifndef _SUNXI_POSTPROCESS_DUMMY_H_
#define _SUNXI_POSTPROCESS_DUMMY_H_

#include <postprocess/postprocess.h>

#include "EGLNativeBufferCache.h"
#include "Engine.h"

namespace sunxi {

class PostProcessDummy : public PostProcess {
public:
    PostProcessDummy();
   ~PostProcessDummy();

    int initialize() override;
    int terminated() override;
    bool capable(const Input& in, Output& out) override;
    int perform(const Input& in, ANativeWindowBuffer* outBuf) override;
    void disable() override { }

private:
    struct GeometryInfo {
        hwc_rect_t crop;
        hwc_rect_t displayFrame;
    };

    EGLNativeBuffer* createInputTexture(buffer_handle_t handle);
    EGLNativeBuffer* createOutputBuffer(ANativeWindowBuffer* buffer);

private:
    std::unique_ptr<Engine> mRenderEngine;
    /*
     * EGLNativeBufferCache wrapper the buffer_handle_t or GraphicBuffer as EglImage.
     */
    EGLNativeBufferCache mInputTextureCache;
    EGLNativeBufferCache mOutputCache;
};

} // namespace sunxi
#endif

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

#ifndef __SUNXI_LIBRENDER_EGL_NATIVE_BUFFER__
#define __SUNXI_LIBRENDER_EGL_NATIVE_BUFFER__

#include <cutils/native_handle.h>
#include <ui/GraphicBuffer.h>
#include <ui/Rect.h>
#include <math/mat4.h>
#include <hardware/hwcomposer2.h>

#include "EGLUtils.h"

namespace sunxi {

class EGLNativeBuffer {
public:
    explicit EGLNativeBuffer(const android::sp<android::GraphicBuffer>&, bool inProtectedContext);
    EGLNativeBuffer(const android::sp<android::GraphicBuffer>&, native_handle_t*, bool inProtectedContext);
   ~EGLNativeBuffer();

    int getWidth();
    int getHeight();
    unsigned int getTexture() { return mTexture; }
    unsigned int getFramebuffer();
    int bindAsTexture();
    int bindAsFramebuffer();

    void setTextureCrop(const hwc_rect_t& crop);
    const android::mat4* getTextureMatrix() const;
    android::sp<android::GraphicBuffer>& graphicBuffer() { return mGraphicBuffer; }

    static EGLNativeBuffer *from(const native_handle_t* src, bool inProtectedContext);
    static void clear();

private:
    android::sp<android::GraphicBuffer> mGraphicBuffer;
    native_handle_t* mShadowHandle {nullptr};
    EGLImageKHR mEGLImage;
    int mWidth;
    int mHeight;
    uint mTexture;
    uint mRenderbufferID;
    uint mFramebufferID;

    android::Rect mCrop;
    android::mat4 mTextureMatrix;
};

}; // namespace sunxi

#endif  //__SUNXI_LIBRENDER_EGL_NATIVE_BUFFER__



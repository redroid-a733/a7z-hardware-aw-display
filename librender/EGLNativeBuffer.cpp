/*
 * Copyright (c) 2016-2017, The Linux Foundation. All rights reserved.
 * Not a Contribution.
 *
 * Copyright 2015 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "debug.h"
#include "EGLNativeBuffer.h"
#include "private_handle.h"

#include <stdio.h>
#include <cutils/native_handle.h>
#include <ui/GraphicBuffer.h>
#include <map>

namespace sunxi {

static void dumpBufferHandleInfo2(buffer_handle_t buf)
{
    const private_handle_t* handle = sunxi::from(buf);
    if (handle == nullptr) {
        ALOGE("request dump null buffer");
        return;
    }
    ALOGD("buffer_handle_t: %dx%d stride %d format %d",
            handle->width, handle->height, handle->stride, handle->format);
}

static EGLImageKHR createEGLImage(
    const android::sp<android::GraphicBuffer>& graphicBuffer, bool protect = false)
{
    EGLint attrs[] = {
        protect ? EGL_PROTECTED_CONTENT_EXT : EGL_NONE,
        protect ? EGL_TRUE : EGL_NONE,
        EGL_NONE,
    };

    EGLImageKHR eglImage = eglCreateImageKHR(
            eglGetCurrentDisplay(), (EGLContext)EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID,
            (EGLClientBuffer)(graphicBuffer->getNativeBuffer()), attrs);

    if (eglImage == EGL_NO_IMAGE_KHR) {
        EGLint error = eglGetError();
        ALOGE("failed to create EGLImage: %#x (%s), protected: %d",
                error, EGLUtils::strerror(error), protect);
    }

    return eglImage;
}

EGLNativeBuffer::EGLNativeBuffer(const android::sp<android::GraphicBuffer>& graphicBuffer, native_handle_t* handle, bool inProtectedContext)
    : mGraphicBuffer(graphicBuffer),
      mShadowHandle(handle),
      mTexture(0),
      mRenderbufferID(0),
      mFramebufferID(0),
      mCrop(),
      mTextureMatrix()
{
    int target = GL_TEXTURE_EXTERNAL_OES;

    GL(glGenTextures(1, &mTexture));
    GL(glActiveTexture(GL_TEXTURE0));
    GL(glBindTexture(target, mTexture));

    this->mEGLImage = createEGLImage(graphicBuffer, inProtectedContext);

    GL(glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL(glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL(glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL(glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));

    GL(glEGLImageTargetTexture2DOES(target,(GLeglImageOES)mEGLImage));

    this->mWidth  = graphicBuffer->getWidth();
    this->mHeight = graphicBuffer->getHeight();

	glBindTexture(target, 0);
}

EGLNativeBuffer::EGLNativeBuffer(const android::sp<android::GraphicBuffer>& graphicBuffer, bool inProtectedContext)
    : EGLNativeBuffer(graphicBuffer, nullptr, inProtectedContext)
{ }

EGLNativeBuffer::~EGLNativeBuffer()
{
    if (mTexture != 0) {
        GL(glDeleteTextures(1, &mTexture));
        mTexture = 0;
    }

    if (mRenderbufferID != 0) {
        GL(glDeleteRenderbuffers(1, &mRenderbufferID));
        mRenderbufferID = 0;
    }

    if (mFramebufferID != 0) {
        GL(glDeleteFramebuffers(1, &mFramebufferID));
        mFramebufferID = 0;
    }

    if (mEGLImage != 0) {
        eglDestroyImageKHR(eglGetCurrentDisplay(), mEGLImage);
        mEGLImage = 0;
    }

    if (mShadowHandle) {
        native_handle_close (mShadowHandle);
        native_handle_delete(mShadowHandle);
        mShadowHandle = nullptr;
    }
}

int EGLNativeBuffer::getWidth()  { return mWidth;  }
int EGLNativeBuffer::getHeight() { return mHeight; }

int EGLNativeBuffer::bindAsTexture()
{
    GL(glBindTexture(GL_TEXTURE_EXTERNAL_OES, mTexture));
    return mTexture;
}

int EGLNativeBuffer::bindAsFramebuffer()
{
    if (mFramebufferID == 0) {
        GL(glGenFramebuffers(1, &mFramebufferID));

#ifdef TO_RENDERBUFFER
        GL(glGenRenderbuffers(1, &mRenderbufferID));
        GL(glBindRenderbuffer(GL_RENDERBUFFER, mRenderbufferID));
        GL(glEGLImageTargetRenderbufferStorageOES(GL_RENDERBUFFER, mEGLImage));

        GL(glBindFramebuffer(GL_FRAMEBUFFER, mFramebufferID));
        GL(glFramebufferRenderbuffer(
                    GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, mRenderbufferID));
#else
        GL(glBindFramebuffer(GL_FRAMEBUFFER, mFramebufferID));
        GL(glFramebufferTexture2D(
                    GL_FRAMEBUFFER,
                    GL_COLOR_ATTACHMENT0,
                    GL_TEXTURE_EXTERNAL_OES,
                    mTexture,
                    0));
#endif
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            ALOGE("%s Framebuffer Invalid !!!", __FUNCTION__);
        }
    }

    GL(glBindFramebuffer(GL_FRAMEBUFFER, mFramebufferID));
    return mFramebufferID;
}

void EGLNativeBuffer::setTextureCrop(const hwc_rect_t& crop)
{
    mCrop = android::Rect(
            crop.left, crop.top, crop.right, crop.bottom);

    float tx = 0.0f, ty = 0.0f, sx = 1.0f, sy = 1.0f;

    if (mCrop.width() < mWidth) {
        tx = (float(mCrop.left)) / mWidth;
        sx = (float(mCrop.width())) / mWidth;
    }

    if (mCrop.height() < mHeight) {
        ty = (float(mHeight - mCrop.bottom)) / mHeight;
        sy = (float(mCrop.height())) / mHeight;
    }

    android::mat4 texmatrix(
            sx,  0, 0, 0,
             0, sy, 0, 0,
             0,  0, 1, 0,
            tx, ty, 0, 1);

    mTextureMatrix = texmatrix;
}

const android::mat4* EGLNativeBuffer::getTextureMatrix() const
{
    return &mTextureMatrix;
}

EGLNativeBuffer *EGLNativeBuffer::from(const native_handle_t* src, bool inProtectedContext)
{
    uint64_t flags = android::GraphicBuffer::USAGE_HW_TEXTURE |
        android::GraphicBuffer::USAGE_SW_READ_NEVER |
        android::GraphicBuffer::USAGE_SW_WRITE_NEVER;

    if (inProtectedContext)
        flags |= android::GraphicBuffer::USAGE_PROTECTED;

    const private_handle_t* phandle = (const private_handle_t *)src;

#if 1
    native_handle_t* shadow = native_handle_clone(src);
    //((private_handle_t *)shadow)->attr_base = (void*)-1;

    android::sp<android::GraphicBuffer> graphicBuffer =
        new android::GraphicBuffer(
                phandle->width,
                phandle->height,
                phandle->format,
                1,
                flags,
                phandle->stride,
                const_cast<native_handle_t *>(shadow),
                false);

    EGLNativeBuffer *out = new EGLNativeBuffer(graphicBuffer, shadow, inProtectedContext);

#else
    native_handle_t* tmphandle = native_handle_clone(src);
    ((private_handle_t *)tmphandle)->attr_base = (void*)-1;

    flags |= phandle->usage;
    android::sp<android::GraphicBuffer> graphicBuffer =
        new android::GraphicBuffer(
                const_cast<native_handle_t *>(tmphandle),
                android::GraphicBuffer::CLONE_HANDLE,
                phandle->width,
                phandle->height,
                phandle->format,
                1,
                flags,
                phandle->stride);

    const private_handle_t* newhandle = (const private_handle_t *)(graphicBuffer->getNativeBuffer()->handle);
    native_handle_close(tmphandle);
    native_handle_delete(tmphandle);

    EGLNativeBuffer *out = new EGLNativeBuffer(graphicBuffer, inProtectedContext);
#endif

    dumpBufferHandleInfo2(graphicBuffer->getNativeBuffer()->handle);
    return out;
}

} // namespace sunxi

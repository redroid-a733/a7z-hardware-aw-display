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

#include <fcntl.h>
#include <cutils/native_handle.h>
#include <ui/GraphicBuffer.h>

#include "EGLNativeBuffer.h"
#include "EGLNativeBufferCache.h"
#include "private_handle.h"

namespace sunxi {

EGLNativeBufferCache::DeleteCallback::DeleteCallback() = default;

void EGLNativeBufferCache::DeleteCallback::operator()(
        IonBufferId_t&, EGLNativeBuffer*& buffer)
{
    if (buffer != nullptr) {
        delete buffer;
    }
}

EGLNativeBufferCache::EGLNativeBufferCache(int size)
{
    mNativeBufferCache = new android::LruCache<IonBufferId_t, EGLNativeBuffer*>(size);
    mCallback = new DeleteCallback();
    mNativeBufferCache->setOnEntryRemovedListener(mCallback);
}

EGLNativeBufferCache::~EGLNativeBufferCache()
{
    if (mNativeBufferCache != nullptr) {
        mNativeBufferCache->clear();
        delete mNativeBufferCache;
        mNativeBufferCache = 0;
    }

    if (mCallback != nullptr) {
        delete mCallback;
        mCallback = 0;
    }
}

void EGLNativeBufferCache::clear()
{
    mNativeBufferCache->clear();
}

void EGLNativeBufferCache::updateProtectedProperty(bool protect)
{
    if (mInProtectedContext != protect) {
        mInProtectedContext = protect;
        mNativeBufferCache->clear();
    }
}

EGLNativeBuffer* EGLNativeBufferCache::wrap(const native_handle_t* src)
{
    IonBufferId_t id = getBufferUniqueId(src);
    EGLNativeBuffer* buffer = mNativeBufferCache->get(id);

    if (buffer == 0) {
        buffer = EGLNativeBuffer::from(src, mInProtectedContext);
        mNativeBufferCache->put(id, buffer);
    }

    return buffer;
}

EGLNativeBuffer* EGLNativeBufferCache::wrap(const android::sp<android::GraphicBuffer>& buf)
{
    const native_handle_t* handle = buf->getNativeBuffer()->handle;
    IonBufferId_t id = getBufferUniqueId(handle);

    EGLNativeBuffer* buffer = mNativeBufferCache->get(id);

    if (buffer == nullptr) {
        buffer = new EGLNativeBuffer(buf, mInProtectedContext);
        mNativeBufferCache->put(id, buffer);
    }

    return buffer;
}

EGLNativeBufferCache::IonBufferId_t EGLNativeBufferCache::getBufferUniqueId(const native_handle_t *handle) {
    private_handle_t *phandle = (private_handle_t *)handle;
    return phandle->aw_buf_id;
}

size_t EGLNativeBufferCache::size() const
{
    return mNativeBufferCache->size();
}

}

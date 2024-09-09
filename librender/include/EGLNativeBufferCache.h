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

#ifndef __SUNXI_LIBRENDER_EGL_NATIVE_BUFFER_CACHE__
#define __SUNXI_LIBRENDER_EGL_NATIVE_BUFFER_CACHE__

#include <utils/LruCache.h>
#include <cutils/native_handle.h>

#include "EGLNativeBuffer.h"

namespace sunxi {

class EGLNativeBufferCache
{
public:
    explicit EGLNativeBufferCache(int size = 32);
   ~EGLNativeBufferCache();

    void clear();
    EGLNativeBuffer* wrap(const native_handle_t*);
    EGLNativeBuffer* wrap(const android::sp<android::GraphicBuffer>&);

    void updateProtectedProperty(bool protect);
    size_t size() const;

private:
    typedef int64_t IonBufferId_t;
    static inline IonBufferId_t getBufferUniqueId(const native_handle_t *handle);

private:
    class DeleteCallback : public android::OnEntryRemoved<IonBufferId_t, EGLNativeBuffer*> {
    public:
        DeleteCallback();
        void operator()(IonBufferId_t&, EGLNativeBuffer*& eglImage);
    };

    android::LruCache<IonBufferId_t, EGLNativeBuffer*>* mNativeBufferCache;
    DeleteCallback* mCallback;

    bool mInProtectedContext {false};
};

}; // namespace sunxi

#endif  // __SUNXI_LIBRENDER_EGL_NATIVE_BUFFER_CACHE__

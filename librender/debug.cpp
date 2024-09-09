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

#include <log/log.h>
#include "EGLUtils.h"

void debugCheckGLError(const char *file, int line)
{
    for (GLint error = glGetError(); error != GL_NO_ERROR; error = glGetError()) {
        ALOGE("glError=%d (%s) %s:%d\n",
                error, sunxi::EGLUtils::strerrorGL(error), file, line);
    }
}

void debugCheckEGLError(const char *file, int line)
{
    for (EGLint error = eglGetError(); error != EGL_SUCCESS; error = eglGetError()) {
        ALOGE("eglError=%d (%s) %s:%d\n",
                error, sunxi::EGLUtils::strerror(error), file, line);
    }
}


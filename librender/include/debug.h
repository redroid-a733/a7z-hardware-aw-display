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

#ifndef __LIBRENDER_DEBUG_H__
#define __LIBRENDER_DEBUG_H__

#include <stdint.h>

#if defined(CHECK_GL_ERRORS)
#define  GL(func) func;
#define EGL(func) func;
#else
#define  GL(func) func;  debugCheckGLError(__FILE__, __LINE__);
#define EGL(func) func; debugCheckEGLError(__FILE__, __LINE__);
#endif

void  debugCheckGLError(const char *file, int line);
void debugCheckEGLError(const char *file, int line);

#endif  //__LIBRENDER_DEBUG_H__


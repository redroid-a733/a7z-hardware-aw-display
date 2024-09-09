
/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef _SUNXI_DRM_HELPER_H_
#define _SUNXI_DRM_HELPER_H_

#include <drm_fourcc.h>
#include <string>

#define DRM_FORMAT_MOD_VENDOR_PVR 0x92
#define DRM_FORMAT_MOD_PVR_FBCDC(x_) fourcc_mod_code(PVR, x_)
#define DRM_BIT_MASK_EQ(val_, mask_) (((val_) & (mask_)) == (mask_))

namespace sunxi {

uint32_t toDRMFourcc(int format);
bool drmFormatFilter(int format);
std::string fourccToString(uint32_t fourcc);

const char* drmConnectorName(unsigned int type);
const char* drmConnectionName(unsigned int status);
const char* drmEncoderName(unsigned int type);

} // namespace sunxi

#endif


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
#include <sunxi_drm.h>
#include <atomic>
#include <string>

#define DRM_FORMAT_MOD_VENDOR_PVR 0x92
#define DRM_FORMAT_MOD_PVR_FBCDC(x_) fourcc_mod_code(PVR, x_)
#define DRM_BIT_MASK_EQ(val_, mask_) (((val_) & (mask_)) == (mask_))

namespace sunxi {

/*
 * helper class to record the drm component usage state.
 */
class Usage {
public:
    void attach() { mState.store(ATTACH); }
    void detach() { mState.store(DETACH); }
    bool busy() const { return mState.load() == ATTACH; }

    void removing() { mState.store(REMOVING); }

    enum {
        DETACH   = 0,
        ATTACH   = 1,
        REMOVING = 2,
    };

private:
    std::atomic<int> mState{DETACH};
};

uint32_t toDRMFourcc(int format);
bool drmFormatFilter(int format);
std::string fourccToString(uint32_t fourcc);

const char* drmConnectorName(unsigned int type);
const char* drmConnectionName(unsigned int status);
const char* drmEncoderName(unsigned int type);

std::string crtcFeatureToString(const de_disp_feature& feature);

unsigned int drmColorSpaceType(unsigned int type);
unsigned int drmColorRangeType(unsigned int type);
unsigned int drmTransferType(unsigned int type);

} // namespace sunxi

#endif

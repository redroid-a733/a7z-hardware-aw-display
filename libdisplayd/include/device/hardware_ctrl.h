/*
 * Copyright (C) 2017 The Android Open Source Project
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

#ifndef __HARDWARE_CTRL_H__
#define __HARDWARE_CTRL_H__

#include "utils.h"
#include "debug.h"

class HardwareCtrl {
public:
    HardwareCtrl(int hardwareId);
   ~HardwareCtrl();

    int getMode();
    int setMode(int mode);
    int hardwareId() const {return mHardwareId;};
    int HdmicheckModeSupport(int mode);
    int DpcheckModeSupport(int mode);
    int getDeviceConfig(struct disp_device_config *config);
    int setDeviceConfig(struct disp_device_config *config);
    int getDeviceFps();
    int getDeviceOutputWidth();
    int getDeviceOutputHeight();

    std::shared_ptr<disp_hw_info> getDisplayEngineFeature() {
        return mDeFeature;
    }
private:
    int dispioctl(int request, unsigned long arg1,
                  unsigned long arg2 = 0, unsigned long arg3 = 0) const;
    void getDeFeature();
    const int mHardwareId;
    int mDispFd;
    std::shared_ptr<struct disp_hw_info> mDeFeature;
};

#endif

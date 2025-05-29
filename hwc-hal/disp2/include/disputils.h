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

#ifndef _disp_utils_
#define _disp_utils_

#include <vector>

#include <linux/fb.h>
#include "hardware/sunxi_display2.h"

// dev_composer defines -->
struct syncinfo {
    int fd;
    unsigned int count;
};
// dev_composer defines <--

// disp sync opt
int createSyncTimeline(int disp);
int createSyncpt(int disp, syncinfo *info);
int destroySyncTimeline(int disp);

// disp device opt
int submitLayer(int disp, unsigned int syncnum,
        disp_layer_config2 *configs, int configCount);
int vsyncCtrl(int disp, int enable);
int blankCtrl(int disp, int enable);
int switchDisplay(int disp, int type, int mode = 0);

int getDeFrequency();
int setcolorMatrix(int disp, long long *matrix);
int getFramebufferVarScreenInfo(struct fb_var_screeninfo* info);
int getDisplayOutputType(int disp);
int getDeFeature(std::shared_ptr<struct disp_hw_info>& feature);
int getDisplayOutputSize(int disp, int* width, int* height);
int getDisplayVsyncTimestamp(int32_t *disp, int64_t* timestamp);
const char* outputType2Name(int type);
std::vector<struct disp_channel_linebuf_feature> getChannelLineBufferInfo(
        const struct disp_hw_info* hwinfo, int hwindex);

bool checkNeedLimitPolicy();

// writeback to buffer.
int captureStart(int disp, struct disp_capture_init_info *info);
int captureStop(int disp);
int captureCommit2(int disp, struct disp_capture_info2* info);
int getDeviceConfig(int disp, struct disp_device_config* config);
int getDeviceFps(int disp, int *fps);

#endif

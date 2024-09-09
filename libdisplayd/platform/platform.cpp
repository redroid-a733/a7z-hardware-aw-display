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

#include <string.h>
#include <cutils/properties.h>
#include <sys/stat.h>
#include "debug.h"
#include "platform.h"
#include "device/device_hdmi.h"
#include "device/device_cvbs.h"
#include "device/device_lcd.h"
#include "device/device_edp.h"
#include "device/device_dp.h"
#include "output_policy.h"
#include "utils.h"
DeviceControler* createDevice(int displayEnginePortId, int type,
        sunxi::IHWCPrivateService& client)
{
    dd_info("createDevice: type=%d on port %d", type, displayEnginePortId);
    switch (type) {
        case DISP_OUTPUT_TYPE_HDMI:
            return new HdmiDevice(displayEnginePortId, client);
        case DISP_OUTPUT_TYPE_TV:
            return new CvbsDevice(displayEnginePortId, client);
        case DISP_OUTPUT_TYPE_LCD:
            return new LcdDevice(displayEnginePortId, client);
        case DISP_OUTPUT_TYPE_EDP:
            return new EdpDevice(displayEnginePortId, client);
        case DISP_OUTPUT_TYPE_DP:
            return new DpDevice(displayEnginePortId, client);
        default:
            break;
    }
    return nullptr;
}

static char* platformGetDeviceConnectStatePath(int type)
{
    static char hdmiPath[64] = {0};
    static char cvbsPath[64] = {0};
    static char edpPath[64] = {0};
    static char dpPath[64] = {0};

    if (type == DISP_OUTPUT_TYPE_HDMI && hdmiPath[0])
        return hdmiPath;
    if (type == DISP_OUTPUT_TYPE_TV && cvbsPath[0])
        return cvbsPath;
    if (type == DISP_OUTPUT_TYPE_EDP && edpPath[0])
        return edpPath;
    if (type == DISP_OUTPUT_TYPE_DP && dpPath[0])
        return dpPath;

    int fd;
    char path[64];
    char buf[32] = {0};
    for (int i = 0; i < 16; i++) {
        sprintf(path, "/sys/class/extcon/extcon%d/state", i);
        fd = open(path, O_RDONLY, 0);
        if (fd > 0) {
            if (read_from_file(path, buf, 32) > 0) {
                if (strstr(buf, "HDMI") != NULL)
                    memcpy(hdmiPath, path, strlen(path) + 1);
                else if (strstr(buf, "CVBS") != NULL)
                    memcpy(cvbsPath, path, strlen(path) + 1);
                else if (strstr(buf, "DP") != NULL)
                    memcpy(dpPath, path, strlen(path) + 1);

                /* EDP is not support for extcon before linux-5.20, use DP to work */
                if (strstr(buf, "EDP") != NULL)
                    memcpy(edpPath, path, strlen(path) + 1);
                else if (strstr(buf, "DP") != NULL)
                    memcpy(edpPath, path, strlen(path) + 1);
            }
            close(fd);
        }
        if (hdmiPath[0] != 0 && cvbsPath[0] != 0 && edpPath[0] != 0 && dpPath[0] != 0)
            goto OUT;
    }
    if (type == DISP_OUTPUT_TYPE_HDMI && !hdmiPath[0]) {
        dd_error("get hdmi connect state node fail");
        return nullptr;
    }
    if (type == DISP_OUTPUT_TYPE_TV && !cvbsPath[0]) {
        dd_error("get cvbs connect state node fail");
        return nullptr;
    }

    if (type == DISP_OUTPUT_TYPE_EDP && !edpPath[0]) {
        dd_error("get edp connect state node fail");
        return nullptr;
    }

    if (type == DISP_OUTPUT_TYPE_DP && !dpPath[0]) {
        dd_error("get edp connect state node fail");
        return nullptr;
    }

OUT:
        dd_info("platformGetDeviceConnectStatePath:\n"
                  "    hdmi: %s\n    cvbs: %s\n   edp: %s  dp: %s\n",
                  hdmiPath, cvbsPath, edpPath, dpPath);

        if (type == DISP_OUTPUT_TYPE_HDMI)
            return hdmiPath;
        if (type == DISP_OUTPUT_TYPE_TV)
            return cvbsPath;
        if (type == DISP_OUTPUT_TYPE_EDP)
            return edpPath;
        if (type == DISP_OUTPUT_TYPE_DP)
            return dpPath;

        dd_error("type err: (%d)", type);
        return nullptr;
}

int platformGetDeviceConnectState(int type)
{
    int connected = 0;
    switch (type) {
    case DISP_OUTPUT_TYPE_HDMI:
    case DISP_OUTPUT_TYPE_TV:
    case DISP_OUTPUT_TYPE_DP:
        connected = getConnectStateFromFile(platformGetDeviceConnectStatePath(type));
        break;
    case DISP_OUTPUT_TYPE_LCD:
    case DISP_OUTPUT_TYPE_EDP:
        connected = 1;
        break;
    default:
        connected = -1;
    }
    if (connected < 0) {
        dd_error("platformGetDeviceConnectState failed");
        connected = 0;
    }
    return connected;
}

/*
 * Copyright (C) 2020 The Android Open Source Project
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
#include "utils.h"
#include "platform.h"
#include "device/device_dp.h"

#define DP_EDID_TIMING "/sys/devices/virtual/edp0/edp0/attr/timings_edid"

DpDevice::DpDevice(int displayEngineIndex, sunxi::IHWCPrivateService& client)
  : DeviceControler(displayEngineIndex, DISP_OUTPUT_TYPE_DP, client)
{
    dd_info("Device edp init");
}

DpDevice::~DpDevice()
{

}

#if 0
static int read_from_file(const char *path, char *buf, size_t size)
{
    int fd = open(path, O_RDONLY, 0);
    if (fd == -1) {
        dd_error("Could not open '%s', %s(%d)", path, strerror(errno), errno);
        return -errno;
    }
    ssize_t count = read(fd, buf, size);
    close(fd);
    return count;
}
#endif

int DpDevice::getSupportModeList(std::vector<int>& out)
{
    for (size_t i = 0; i < NELEM(_dp_supported_modes); i++) {
        int mode = _dp_supported_modes[i];
        if (isSupportMode(mode))
            out.push_back(mode);
    }
    return 0;
}

int DpDevice::getSupportVendorPreferenceMode(int *mode)
{
    int perfect = DEFAULT_DP_OUTPUT_MODE;
    for (size_t i = 0; i < NELEM(_dp_perfect_modes); i++) {
        if (isSupportMode(_dp_perfect_modes[i])) {
            perfect = _dp_perfect_modes[i];
            break;
        }
    }
    *mode = perfect;
    return 0;
}

int DpDevice::getSupportPixelFormat(std::vector<int>& out)
{
    out.clear();
    return 0;
}

int DpDevice::getSupportDataspace(std::vector<int>& out)
{
    out.clear();
    return 0;
}

void DpDevice::userSetting2Config(struct disp_device_config *config)
{
    config->type = DISP_OUTPUT_TYPE_EDP;
    config->mode = (enum disp_tv_mode)performOptimalMode();
    config->format = DISP_CSC_TYPE_RGB;
    config->bits   = DISP_DATA_8BITS;
    config->eotf   = DISP_EOTF_GAMMA22;
    config->range  = DISP_COLOR_RANGE_16_235;
}

bool DpDevice::isSupportMode(int mode)
{
    if (DpcheckModeSupport(mode) == 1)
        return true;
    return false;
}

int DpDevice::getEdidMode()
{
    char info[64];
    char *mode_char;
    int mode;

    int length = read_from_file(DP_EDID_TIMING, info, sizeof(info));
    if (length > 0) {
        dd_info("read dp edid timing, size=%d", length);
    }

    mode_char = strstr(info, "tv_mode");
    dd_debug("edid timing mode:%s", mode_char);
    mode_char = strchr(mode_char, ' ');
    mode_char++;
    mode = strtod(mode_char, NULL);
    dd_debug("parse edid mode result:%d", mode);

    return mode;
}

int DpDevice::performOptimalMode()
{
    int savedmode = mDeviceConfig.get().mode;
    int perfect;

    if (getDpUserSetting() == DP_AUTO_MODE) {
        dd_info("performOptimalMode: dp mode user setting auto, try perfect modes");
        int edidMode = getEdidMode();
        if (isSupportMode(edidMode))
            return edidMode;

        goto try_perfect_mode;
    }

    if (mDeviceConfig.get().type != DISP_OUTPUT_TYPE_DP) {
        dd_info("performOptimalMode: saved mode is invalid, try perfect modes");
        goto try_perfect_mode;
    }

    if (isSupportMode(savedmode)) {
        dd_info("performOptimalMode: use saved dp mode(%d)", savedmode);
        return savedmode;
    }

try_perfect_mode:
    getSupportVendorPreferenceMode(&perfect);
    dd_info("performOptimalMode: use perfect dp mode(%d)", perfect);
    return perfect;
}

int DpDevice::performOptimalConfig(int enable)
{
    //return performDefaultConfig(enable);
    if (enable == 0) {
        mConnectState.setPending(0);
        mConnectState.latch();
        return 0;
    }
    if (platformGetDeviceConnectState(mType) == 0) {
        /* Not connected yet, just return */
        dd_info("DP performDefaultConfig: not connected yet");
        return 0;
    }

    struct disp_device_config config;
    userSetting2Config(&config);
    hwcBlank(1);
    setDeviceConfig(&config);
    setClientDisplayMode(config.mode);
    hwcBlank(0);

    dumpDeviceConfig("DP performOptimalConfig config", &config);
    updateDisplayAttribute(&config);

    mConnectState.setPending(1);
    mConnectState.latch();

    return 0;
}

int DpDevice::performDefaultConfig(int enable)
{
    if (enable == 0) {
        mConnectState.setPending(0);
        mConnectState.latch();
        return 0;
    }
    if (platformGetDeviceConnectState(mType) == 0) {
        /* Not connected yet, just return */
        dd_info("Dp performDefaultConfig: not connected yet");
        return 0;
    }

    int dirty = 0;
    struct disp_device_config config;
    struct disp_device_config newconfig;
    getDeviceConfig(&config);
    newconfig = config;

    if (config.type != DISP_OUTPUT_TYPE_EDP) {
        dirty++;
        /* eDP/DP use the same driver in kernel */
        newconfig.type = DISP_OUTPUT_TYPE_EDP;

        //TODO
        newconfig.format = DISP_CSC_TYPE_RGB;
        newconfig.bits   = DISP_DATA_8BITS;
        newconfig.eotf   = DISP_EOTF_GAMMA22;
        newconfig.range  = DISP_COLOR_RANGE_16_235;
        dd_info("Current output type (%d), switch to dp output", config.type);
    }

    if (dirty || !isSupportMode(config.mode)) {
        dirty++;
        newconfig.mode = (enum disp_tv_mode)performOptimalMode();
        dd_info("Current mode (%d) not supported, change to new mode (%d)",
                config.mode, newconfig.mode);
    }

    if (dirty) {
        hwcBlank(1);
        setDeviceConfig(&newconfig);
        setClientDisplayMode(newconfig.mode);
        hwcBlank(0);
    }
    dd_info("performDefaultConfig dirty=%d", dirty);
    dumpDeviceConfig("Old config", &config);
    dumpDeviceConfig("New config", &newconfig);
    updateDisplayAttribute(&newconfig);

    mConnectState.setPending(1);
    mConnectState.latch();
    return 0;
}

void DpDevice::dumpDeviceConfig(const char *prefix, struct disp_device_config *config)
{
    dd_info("%s: type[%d] mode[%d] pixelformat[%d] bits[%d] eotf[%d] colorspace[%d]",
            prefix,
            config->type, config->mode, config->format, config->bits,
            config->eotf, config->cs);
}


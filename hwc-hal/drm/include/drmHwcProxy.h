/*
 * Copyright (C) 2023  Allwinnertech
 * Author: yajianz <yajianz@allwinnertech.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _SUNXI_DRM_HWC_PROXY_H_
#define _SUNXI_DRM_HWC_PROXY_H_

#include <cutils/native_handle.h>
#include <drm_mode.h>
#include <hardware/hwcomposer_defs.h>
#include <vector>

#include "drmPipeline.h"

namespace sunxi {

class DrmDeviceFactory;

class DrmHwcProxy {
public:
    explicit DrmHwcProxy(DrmDeviceFactory& factory);

    int setDebugArgs(int display, int cmd, int arg0, int arg1);
    int setEnhanceDemo(int display, bool enable);
    int setColorEnhance(int display, ColorEnhance& enhance);
    int setGammaLut(int display, drm_color_lut* lut, int size);
    int setPostprocess(int display, bool enabled);
    int setWhitePoint(int display, hwc_color_t whitepoint);
    int setSmartBacklight(int display, bool enabled);
    int setSmartBacklightDemo(int display, bool enabled);

    // Get drm pipeline info: crtc & connector & planes
    int getPipelineInfo(int display, DrmPipeline::Info* info);
    std::vector<DrmMode> getSupportedModes(int display);
    int setMode(int display, uint32_t modeBlobId, const drmModeModeInfoPtr timing);

    int writeback(int display, buffer_handle_t outbuf, int* fence);
    int setMargin(int display, int l, int r, int t, int b);
    int getMargin(int display, int *l, int *r, int *t, int *b);
    int getPixelFormatBitMasks(int display, std::map<std::string, uint64_t>& bitmask);
    int getSupportedPixelFormats(int display);
    int getPixelFormat(int display);
    int setPixelFormat(int display, int pixelFormat);
    int getDynamicRangeBitMasks(int display, std::map<std::string, uint64_t>& bitmask);
    int getSupportedDynamicRange(int display);
    int getDynamicRange(int display);
    int setDynamicRange(int display, int dynamicRange);
    int forceRepluginExternalDisplay(void);

    struct DrmPriorityInfo {
        int connectorType;
        int connectorId;
        int priority;
    };
    int getConnectorPriority(std::vector<DrmPriorityInfo>& info);
    int setConnectorPriority(const std::vector<DrmPriorityInfo>& info);
    int forceRefreshDisplay(void);
    std::string getDynamicLogoName(int display);
    int setDynamicLogoName(int display, const std::string& logo);

private:
    void notifyVendorDebugRequest(int display, int tag, int data);

private:
    DrmDeviceFactory& mDevicePool;
};

} // namespace sunxi
#endif

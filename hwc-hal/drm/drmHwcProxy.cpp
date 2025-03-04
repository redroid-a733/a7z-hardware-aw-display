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

#include "drmHwcProxy.h"
#include "drmDeviceFactory.h"
#include "drmDisplay.h"
#include "hwcdebug_defs.h"

namespace sunxi {

DrmHwcProxy::DrmHwcProxy(DrmDeviceFactory& factory)
    : mDevicePool(factory)
{ }

int DrmHwcProxy::setDebugArgs(int display, int cmd, int arg0, int arg1)
{
    DLOGD("setDebugArgs: display.%d, cmd=%d, arg0=%d, arg1=%d", display, cmd, arg0, arg1);
    switch (cmd) {
        case HWCDEBUG_LOG_TAG:
            DLOGI("tag=%08x", arg1);
            Debug::get().setDebugTag(arg1, true);
            break;
        case HWCDEBUG_DUMP_BUF:
            DumpBufferRequest::get().updateRequest(display, arg0, arg1);
            break;
        case 0x0020DEAD:
            notifyVendorDebugRequest(display, arg0, arg1);
            break;
        case 0x0030DEAD:
            PerfRequest::get().toggleRequest();
            break;
        default:
            DLOGW("unknow request cmd=%08x", cmd);
            return -1;
    }

    return 0;
}

void DrmHwcProxy::notifyVendorDebugRequest(int display, int tag, int data)
{
    switch (tag) {
        case FREEZE_OUTPUT:
            mDevicePool.freezeOuput(display, data == 1 ? true : false);
            break;
        case AUTOSWITCH_COMPOSITION:
            mDevicePool.autoswitchComposition(display, data == 1 ? true : false);
            break;
        case SET_COMPOSITION_STRATEGY:
            mDevicePool.setCompositionStrategy(display, data);
            break;
        case HOTPLUG_EVENT_INJECT:
            // data: connect event, 1 - plugin, 0 - plugout
            mDevicePool.hotplugEventInject(display, data);
            break;
        default:
            DLOGW("unknow vendor debug request: %d", tag);
            break;
    }
}

int DrmHwcProxy::setColorEnhance(int display, ColorEnhance& enhance)
{
    return mDevicePool.setColorEnhance(display, enhance);
}

int DrmHwcProxy::setEnhanceDemo(int display, bool enable)
{
    return mDevicePool.setEnhanceDemo(display, enable);
}

int DrmHwcProxy::setGammaLut(int display, drm_color_lut* lut, int size)
{
    return mDevicePool.setGammaLut(display, lut, size);
}

int DrmHwcProxy::setPostprocess(int display, bool enabled)
{
    int ret = 0;
    bool found = false;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            ret = device->setPostprocess(enabled);
            found = true;
        }
    });

    return found ? ret : -EINVAL;
}

/**
 * @brief adjust sRGB gamut white point
 *
 * @param display
 * @param whitepoint ARGB value of whitepoint in sRGB
 * @return 0 on success
 */
int DrmHwcProxy::setWhitePoint(int display, hwc_color_t whitepoint)
{
    return mDevicePool.setWhitePoint(display, whitepoint);
}

int DrmHwcProxy::setSmartBacklight(int display, bool enabled)
{
    return mDevicePool.setSmartBacklight(display, enabled);
}

int DrmHwcProxy::setSmartBacklightDemo(int display, bool enabled)
{
    return mDevicePool.setSmartBacklightDemo(display, enabled);
}

int DrmHwcProxy::getPipelineInfo(int display, DrmPipeline::Info* info)
{
    bool found = false;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            *info = device->pipeline().getPipelineInfo();
            found = true;
        }
    });

    return found ? 0 : -EINVAL;
}

std::vector<DrmMode> DrmHwcProxy::getSupportedModes(int display)
{
    std::vector<DrmMode> modes;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            modes = device->pipeline().connector()->getSupportedModes();
        }
    });
    return modes;
}

int DrmHwcProxy::writeback(int display, buffer_handle_t outbuf, int* fence)
{
    return mDevicePool.writeback(display, outbuf, fence);
}

int DrmHwcProxy::setMode(int display, uint32_t modeBlobId, const drmModeModeInfoPtr timing)
{
    return mDevicePool.setMode(display, modeBlobId, timing);
}

int DrmHwcProxy::setMargin(int display, int l, int r, int t, int b)
{
    return mDevicePool.setDeviceOutputMargin(display, l, r, t, b);
}

int DrmHwcProxy::getMargin(int display, int *l, int *r, int *t, int *b)
{
    return mDevicePool.getDeviceOutputMargin(display, l, r, t, b);
}

int DrmHwcProxy::getPixelFormatBitMasks(int display, std::map<std::string, uint64_t>& bitmask)
{
    int ret;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            ret = device->pipeline().connector()->getPixelFormatBitMasks(bitmask);
        }
    });
    return ret;
}

int DrmHwcProxy::getSupportedPixelFormats(int display)
{
    int supportedPixelFormats = 0;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            supportedPixelFormats = device->pipeline().connector()->getSupportedPixelFormats();
        }
    });
    return supportedPixelFormats;
}

int DrmHwcProxy::getPixelFormat(int display)
{
    int pixelFormat = 0;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            pixelFormat = device->pipeline().connector()->getPixelFormat();
        }
    });
    return pixelFormat;
}

int DrmHwcProxy::setPixelFormat(int display, int pixelFormat)
{
    return mDevicePool.setPixelFormat(display, pixelFormat);
}

int DrmHwcProxy::getDynamicRangeBitMasks(int display, std::map<std::string, uint64_t>& bitmask)
{
    int ret;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            ret = device->pipeline().connector()->getDynamicRangeBitMasks(bitmask);
        }
    });
    return ret;
}

int DrmHwcProxy::getSupportedDynamicRange(int display)
{
    int dynamicRangeSupported = 0;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            dynamicRangeSupported = device->pipeline().connector()->getSupportedDynamicRange();
        }
    });
    return dynamicRangeSupported;
}

int DrmHwcProxy::getDynamicRange(int display)
{
    int dynamicRange = 0;
    mDevicePool.traverseDevices([&](int32_t id, DrmDisplay* device) {
        if (id == display) {
            dynamicRange = device->pipeline().connector()->getDynamicRange();
        }
    });
    return dynamicRange;
}

int DrmHwcProxy::setDynamicRange(int display, int dynamicRange)
{
    return mDevicePool.setDynamicRange(display, dynamicRange);
}

int DrmHwcProxy::forceRepluginExternalDisplay(void)
{
    mDevicePool.hotplugEventInject(1, 0);
    mDevicePool.hotplugEventInject(1, 1);
    return 0;
}

int DrmHwcProxy::getConnectorPriority(std::vector<DrmPriorityInfo>& info)
{
    return mDevicePool.getConnectorPriority(info);
}

int DrmHwcProxy::setConnectorPriority(const std::vector<DrmPriorityInfo>& info)
{
    return mDevicePool.setConnectorPriority(info);
}

int DrmHwcProxy::forceRefreshDisplay(void)
{
    return mDevicePool.refreshEventInject();
}

std::string DrmHwcProxy::getDynamicLogoName(int display)
{
    return mDevicePool.getDynamicLogoName(display);
}

int DrmHwcProxy::setDynamicLogoName(int display, const std::string& logo)
{
    return mDevicePool.setDynamicLogoName(display, logo);
}

} // namespace sunxi

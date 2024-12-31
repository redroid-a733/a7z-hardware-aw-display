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

#ifndef _DRM_UTILS_H_
#define _DRM_UTILS_H_

#include <drm_mode.h>
#include "drm/include/drmMode.h"

#include <aidl/android/hardware/common/NativeHandle.h>
#include <aidl/vendor/display/config/AspectRatio.h>
#include <aidl/vendor/display/config/Dataspace.h>
#include <aidl/vendor/display/config/DisplayPortType.h>
#include <aidl/vendor/display/config/DrmConnectorInfo.h>
#include <aidl/vendor/display/config/DrmModeInfo.h>
#include <aidl/vendor/display/config/EnhanceItem.h>
#include <aidl/vendor/display/config/HdcpAuthorizedStatus.h>
#include <aidl/vendor/display/config/HdcpLevel.h>
#include <aidl/vendor/display/config/LayerMode.h>
#include <aidl/vendor/display/config/PixelFormat.h>
#include <aidl/vendor/display/config/SNRInfo.h>
#include <aidl/vendor/display/config/ScreenMargin.h>

namespace sunxi {

#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

::aidl::vendor::display::config::DisplayPortType drmConnector2PortType(int type);
int drmMode2DispMode(const DrmMode& mode);
int drmMode2DispMode(const drmModeModeInfo& info);
int dispModeMatchDrmMode(int dispMode, const DrmMode& mode);
int getMaxScreenSizeBlobId(std::vector<sunxi::DrmMode>& modes);
::aidl::vendor::display::config::PixelFormat drmMaskName2PixelFormat(const std::string& name);
const std::string PixelFormat2DrmMaskName(::aidl::vendor::display::config::PixelFormat format);
::aidl::vendor::display::config::Dataspace drmMaskName2Dataspace(const std::string& name);
const std::string dataspace2DrmMaskName(::aidl::vendor::display::config::Dataspace mode);

} // namespace sunxi

#endif

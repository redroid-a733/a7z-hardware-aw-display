// FIXME: license file, or use the -l option to generate the files with the header.

// FIXME Remove this file if you don't need to translate types in this backend.

#pragma once

#include "vendor/display/config/1.0/types.h"
#include "vendor/display/config/AspectRatio.h"
#include "vendor/display/config/Dataspace.h"
#include "vendor/display/config/DisplayPortType.h"
#include "vendor/display/config/DrmConnectorInfo.h"
#include "vendor/display/config/DrmModeInfo.h"
#include "vendor/display/config/EnhanceItem.h"
#include "vendor/display/config/HdcpAuthorizedStatus.h"
#include "vendor/display/config/HdcpLevel.h"
#include "vendor/display/config/Hwc2_eink_refresh_mode_t.h"
#include "vendor/display/config/LayerMode.h"
#include "vendor/display/config/PixelFormat.h"
#include "vendor/display/config/SNRFeatureMode.h"
#include "vendor/display/config/SNRInfo.h"
#include "vendor/display/config/ScreenMargin.h"
#include <limits>

namespace android::h2a {

__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::ScreenMargin& in, vendor::display::config::ScreenMargin* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::SNRInfo& in, vendor::display::config::SNRInfo* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::DrmModeInfo& in, vendor::display::config::DrmModeInfo* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::DrmConnectorInfo& in, vendor::display::config::DrmConnectorInfo* out);

}  // namespace android::h2a

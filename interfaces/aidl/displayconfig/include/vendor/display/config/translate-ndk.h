// FIXME: license file, or use the -l option to generate the files with the header.

// FIXME Remove this file if you don't need to translate types in this backend.

#pragma once

#include "aidl/vendor/display/config/AspectRatio.h"
#include "aidl/vendor/display/config/Dataspace.h"
#include "aidl/vendor/display/config/DisplayPortType.h"
#include "aidl/vendor/display/config/DrmConnectorInfo.h"
#include "aidl/vendor/display/config/DrmModeInfo.h"
#include "aidl/vendor/display/config/EnhanceItem.h"
#include "aidl/vendor/display/config/HdcpAuthorizedStatus.h"
#include "aidl/vendor/display/config/HdcpLevel.h"
#include "aidl/vendor/display/config/Hwc2_eink_refresh_mode_t.h"
#include "aidl/vendor/display/config/LayerMode.h"
#include "aidl/vendor/display/config/PixelFormat.h"
#include "aidl/vendor/display/config/SNRFeatureMode.h"
#include "aidl/vendor/display/config/SNRInfo.h"
#include "aidl/vendor/display/config/ScreenMargin.h"
#include "vendor/display/config/1.0/types.h"
#include <limits>

namespace android::h2a {

__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::ScreenMargin& in, aidl::vendor::display::config::ScreenMargin* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::SNRInfo& in, aidl::vendor::display::config::SNRInfo* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::DrmModeInfo& in, aidl::vendor::display::config::DrmModeInfo* out);
__attribute__((warn_unused_result)) bool translate(const ::vendor::display::config::V1_0::DrmConnectorInfo& in, aidl::vendor::display::config::DrmConnectorInfo* out);

}  // namespace android::h2a

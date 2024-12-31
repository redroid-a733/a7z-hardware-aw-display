
#ifndef _modes_h_
#define _modes_h_

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
#include <aidl/vendor/display/config/IDisplayConfig2.h>
#include <android/binder_manager.h>
using ::aidl::vendor::display::config::Dataspace;
using ::aidl::vendor::display::config::PixelFormat;
#else
#include <vendor/display/config/1.0/IDisplayConfig.h>
using ::vendor::display::config::V1_0::Dataspace;
using ::vendor::display::config::V1_0::PixelFormat;
#endif

struct modename {
    int vendorid;
    const char *name;
};

const std::vector<modename>& getModeList();
modename getModenameByVendorId(uint32_t id);
const char* layerModeName(int id);
const char* dataspaceName(Dataspace mode);
const char* pixelformtName(PixelFormat id);

#endif

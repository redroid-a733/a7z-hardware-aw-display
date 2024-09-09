#ifndef HWC3_MOCK_UTILS_H_
#define HWC3_MOCK_UTILS_H_

#include "Layer.h"

namespace sunxi {

const char* getHalPixelFormatString(int format)
{
    switch (format) {
        case HAL_PIXEL_FORMAT_RGBA8888: return "RGBA8888";
        case HAL_PIXEL_FORMAT_YV12: return "YV12";
        case HAL_PIXEL_FORMAT_NV21: return "NV21";
        default: return "unknow";
    }
}

} // namespace sunxi

#endif

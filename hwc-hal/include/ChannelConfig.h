/*
 * Copyright (C) 2025  Allwinnertech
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


#ifndef ANDROI_HWC_CHANNEL_CONFIG_H_
#define ANDROI_HWC_CHANNEL_CONFIG_H_

#include <memory>
#include <android-base/unique_fd.h>
#include "sunxi_hwc_types.h"

namespace sunxi {

class Layer;

const int SLOT_PER_CHANNEL = 4;
const int INVALID_CHANNEL = -1;
const int INVALID_SLOT = -1;

struct OutputBuffer;

struct RotatedBuffer {
    const struct OutputBuffer* buffer;
    android::base::unique_fd fence;
    hwc_rect_t crop;
};

struct PostProcessBuffer {
    buffer_handle_t buffer;
    int width;
    int height;
    android::base::unique_fd fence;
};

struct ChannelConfig {
    // Hardware index of this channel
    size_t Index;

    // Declare if is video channel
    bool VideoChannel;
    bool AFBDChannel;

    float ScaleX, ScaleY;

    ImageSplitMode SplitMode;

    struct Slot {
        // Declare if the slot is in use
        bool Enable;
        bool DimLayer;
        size_t Z;
        std::shared_ptr<Layer> InputLayer;

        std::optional<RotatedBuffer> rotBuffer;
        std::optional<PostProcessBuffer> ppBuffer;
    } Slots[SLOT_PER_CHANNEL];

    // Reset hardware channel as disbale status
    inline ChannelConfig() {
        Index = 0;
        VideoChannel = false;
        AFBDChannel = false;
        for (size_t i = 0; i < SLOT_PER_CHANNEL; ++i) {
            Slots[i].Enable = false;
            Slots[i].DimLayer = false;
            Slots[i].Z = 0;
            Slots[i].InputLayer.reset();
        }
    }
};

} // namespace sunxi

#endif

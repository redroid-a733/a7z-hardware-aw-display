/*
 * Copyright (C) 2024  Allwinnertech
 * Author: SWC-GTD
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

#ifndef _HWC_COMPRESS_BUFFER_H_
#define _HWC_COMPRESS_BUFFER_H_

#include <cutils/native_handle.h>
#include <hardware/graphics-sunxi.h>
#include <system/graphics.h>
#include "Layer.h"
#include "private_handle.h"

#if (defined(_board_petrel_)              \
    || defined(_board_apollo_)            \
    || defined(_board_diana_)             \
    || (TARGET_BOARD_PLATFORM == cupid)   \
    || (TARGET_BOARD_PLATFORM == eros)    \
    || (TARGET_BOARD_PLATFORM == saturn ) \
    || (TARGET_BOARD_PLATFORM == mercury) \
    || (TARGET_BOARD_PLATFORM == jupiter))
#define GRALLOC_SUNXI_METADATA_BUF
#endif

static inline bool isAfbcBuffer(buffer_handle_t buf)
{
#ifdef GRALLOC_SUNXI_METADATA_BUF
    if (buf != nullptr) {
        private_handle_t* handle = (private_handle_t*)buf;
        int metadata_fd = handle->metadata_fd;
        unsigned int flag = handle->ion_metadata_flag;
        if ((0 <= metadata_fd) && (flag & SUNXI_METADATA_FLAG_AFBC_HEADER)) {
            return true;
        }
    }
#endif
    return false;
}

static inline bool isAfbcBuffer(const std::shared_ptr<sunxi::Layer>& layer)
{
    if (layer && layer->bufferHandle()) {
        return isAfbcBuffer(layer->bufferHandle());
    }
    return false;
}

#endif

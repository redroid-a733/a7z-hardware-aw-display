/*
 * Copyright (C) 2023  Allwinnertech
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

#ifndef _SUNXI_HWC_OUTPUT_BUFFER_H_
#define _SUNXI_HWC_OUTPUT_BUFFER_H_

#include "uniquefd.h"
#include "IonBuffer.h"

namespace sunxi {

enum OutputBufferFlag {
    OUTPUT_BUF_DEFAULT = 0,
    OUTPUT_BUF_PROTECT = 1 << 0,
    OUTPUT_BUF_MASK = OUTPUT_BUF_PROTECT,
};

typedef struct OutputBuffer {
    const PrivateBuffer_t* buffer;
    uniquefd acquireFence;
    int width;
    int height;
    int align;
    int format;
    int maskFlag;
} OutputBuffer_t;

} // namespace sunxi
//
#endif

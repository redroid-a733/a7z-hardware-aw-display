/*
 * Copyright (C) 2024  Allwinnertech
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

#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "postprocess-copy.h"

namespace sunxi {

PostProcessCopy::PostProcessCopy()  = default;
PostProcessCopy::~PostProcessCopy() = default;

int PostProcessCopy::initialize()
{
    return 0;
}

int PostProcessCopy::terminated()
{
    return 0;
}

static inline int  width(const hwc_rect_t& rect) { return std::max(0, (rect.right  - rect.left)); }
static inline int height(const hwc_rect_t& rect) { return std::max(0, (rect.bottom - rect.top )); }

bool PostProcessCopy::capable(const Input& in, Output& out)
{
    out.width  = width(in.displayFrame)  & (~0x3);  // width and height should be aligned by 4
    out.height = height(in.displayFrame) & (~0x3); // width and height should be aligned by 4
    out.format = in.format;
    return true;
}

static void* map_dmabuf(int fd, int size)
{
    void* vaddr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (vaddr == MAP_FAILED) {
        ALOGE("mmap failed: %s", strerror(errno));
        return NULL;
    }
    return vaddr;
}

static void unmap_dmabuf(void* vaddr, int size)
{
    munmap(vaddr, size);
}

int PostProcessCopy::perform(const Input& in, ANativeWindowBuffer* outBuf)
{
    int size = outBuf->width * outBuf->height * 3 / 2;

    int ifd = in.source->data[0];
    int ofd = outBuf->handle->data[0];

    void* src = map_dmabuf(ifd, size);
    void* dst = map_dmabuf(ofd, size);

    if (!src || !dst) {
        ALOGE("map dmabuf failed, skip copy!");
        return -1;
    }

    memcpy(dst, src, size);

    unmap_dmabuf(src, size);
    unmap_dmabuf(dst, size);

    return 0;
}

} // namespace sunxi

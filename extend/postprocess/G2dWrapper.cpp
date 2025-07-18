#define LOG_NDEBUG 0
#include <sys/stat.h>
#include <unistd.h>
#include <utils/SystemClock.h>
#include "sunxi_g2d.h"
#include "G2dWrapper.h"

namespace sunxi {

#define ALIGN(x, a) (((x) + (a)-1L) & ~((a)-1L))

G2dWrapper::G2dWrapper(int device) {
    mDevice = device;
    if (mDevice == 1) {
        if (mScaler == nullptr) {
            mScaler = new Scaler2D();
        }
    } else if (mDevice == 2) {
        if (clContext == nullptr) {
            clContext = aw_create_opencl_context();
            aw_create_opencl_upsample_program(clContext);
        }
    } else {
        if ((mG2dFd = open("/dev/g2d", O_RDWR)) == -1) {
            ALOGE("open g2d device fail!\n");
        }
    }
}

G2dWrapper::~G2dWrapper() {
    if (mDevice == 1) {
        if (mScaler) {
            delete mScaler;
            mScaler = nullptr;
        }
    } else if (mDevice == 2) {
        if (clContext) {
            aw_destroy_opencl_upsample_program(clContext);
            aw_destroy_opencl_context(clContext);
            clContext = nullptr;
        }
    } else {
        if (mG2dFd > 0) {
            close(mG2dFd);
            mG2dFd = -1;
        }
    }
}

static inline int  width(const hwc_rect_t& rect) { return std::max(0, (rect.right  - rect.left)); }
static inline int height(const hwc_rect_t& rect) { return std::max(0, (rect.bottom - rect.top )); }

static inline void* map_dmabuf(int fd, int size)
{
    void* vaddr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (vaddr == MAP_FAILED) {
        ALOGE("mmap failed: %s", strerror(errno));
        return NULL;
    }
    return vaddr;
}

static inline void unmap_dmabuf(void* vaddr, int size)
{
    munmap(vaddr, size);
}

int G2dWrapper::demo(const PostProcess::Input& in, ANativeWindowBuffer* outBuf) {
    if (mDevice == 1) {
        if (!mScaler) {
            ALOGE("GPU scaler not initialize\n");
            return -1;
        }
    } else {
        if (mG2dFd == -1) {
            return -1;
        }
    }

    int fd_in = in.source->data[0];
    int fd_out = outBuf->handle->data[0];
    int src_width = width(in.crop);
    int src_height = height(in.crop);
    int src_width_align = in.width;
    int src_height_align = in.height;
    int dst_width = outBuf->width;
    int dst_height = outBuf->height;
    int dst_width_align = outBuf->stride;
    int dst_height_align = outBuf->height;

    int padding = ALIGN(src_width >> 7, 2);
    int slide_width = src_width - 2 * padding;
    int interval = 5000 / slide_width; // 5s for one pixel per ms
    int inWidth = (android::uptimeMillis() / interval) % (slide_width * 2 - 2) + 1; // every interval change ont pixel
    if (inWidth > slide_width) inWidth = 2 * slide_width - inWidth;
    if (inWidth > slide_width) inWidth = slide_width;
    if (inWidth <= 0) inWidth = 1;
    inWidth += padding;
    ALOGV("g2d scale (%dx%d -> %dx%d).\n", src_width, src_height, dst_width, dst_height);
    ALOGV("align (%dx%d -> %dx%d).\n", src_width_align, src_height_align, dst_width_align, dst_height_align);

    int x = dst_width * inWidth / src_width;
    int size = (dst_width_align * dst_height_align * 3) >> 1;
    unsigned char* buf = (unsigned char*) map_dmabuf(fd_out, size);
    for (int y = 0; y < dst_height; y++) {
        buf[y * dst_width_align + x] = (unsigned char) std::min((int)buf[y * dst_width_align + x] + 0x30, 0xFF);
        if (x + 1 < dst_width) buf[y * dst_width_align + x + 1] = (unsigned char) std::min((int)buf[y * dst_width_align + x + 1] + 0x30, 0xFF);
        if (x + 2 < dst_width) buf[y * dst_width_align + x + 2] = (unsigned char) std::min((int)buf[y * dst_width_align + x + 2] + 0x30, 0xFF);
    }
    unmap_dmabuf(buf, size);
    usleep(6000);
    if (mDevice == 1) {
        if (mScaler) {
            return mScaler->renderPlannerYUVChannel(fd_in, src_width_align, src_height_align, in.format, fd_out, dst_width_align, dst_height_align, outBuf->format,
                    in.crop.left, in.crop.top, in.crop.left + inWidth, in.crop.bottom, dst_width * inWidth / src_width, dst_height, COLOR_CHANNEL_Y);
        }
    }

    g2d_blt_h blit;
    memset(&blit, 0, sizeof(g2d_blt_h));
    blit.flag_h = G2D_BLT_NONE_H;
    blit.src_image_h.use_phy_addr = 0;
    blit.src_image_h.fd = fd_in;
    blit.dst_image_h.use_phy_addr = 0;
    blit.dst_image_h.fd = fd_out;
    blit.src_image_h.bbuff = 1;
    blit.src_image_h.format = G2D_FORMAT_Y8;
    blit.src_image_h.width = src_width_align;
    blit.src_image_h.height = src_height_align;
    /* 如果不需要下采样，不需要设置resize参数 */
    // blit.src_image_h.resize.w = ;
    // blit.src_image_h.resize.h = ;
    blit.src_image_h.clip_rect.x = in.crop.left;
    blit.src_image_h.clip_rect.y = in.crop.top;
    blit.src_image_h.clip_rect.w = inWidth;
    blit.src_image_h.clip_rect.h = src_height;
    blit.dst_image_h.bbuff = 1;
    blit.dst_image_h.format = G2D_FORMAT_Y8;
    blit.dst_image_h.width = dst_width_align;
    blit.dst_image_h.height = dst_height_align;
    blit.dst_image_h.clip_rect.x = 0;
    blit.dst_image_h.clip_rect.y = 0;
    blit.dst_image_h.clip_rect.w = dst_width * inWidth / src_width;
    blit.dst_image_h.clip_rect.h = dst_height;
    int ret = 0;
	if (ioctl(mG2dFd, G2D_CMD_BITBLT_H, (unsigned long)(&blit)) < 0) {
        ALOGE("ioctl G2D_CMD_BITBLT_H error.\n");
        ret = -1;
    }
    return ret;
}

int G2dWrapper::demo2(const PostProcess::Input& in, ANativeWindowBuffer* outBuf) {
    if (mDevice == 1) {
        if (!mScaler) {
            ALOGE("GPU scaler not initialize\n");
            return -1;
        }
    } else {
        if (mG2dFd == -1) {
            return -1;
        }
    }

    int fd_in = in.source->data[0];
    int fd_out = outBuf->handle->data[0];
    int src_width = width(in.crop);
    int src_height = height(in.crop);
    int src_width_align = in.width;
    int src_height_align = in.height;
    int dst_width = outBuf->width;
    int dst_height = outBuf->height;
    int dst_width_align = outBuf->stride;
    int dst_height_align = outBuf->height;

    int inWidth = src_width / 2; // every interval change ont pixel
    ALOGV("g2d scale (%dx%d -> %dx%d).\n", src_width, src_height, dst_width, dst_height);
    ALOGV("align (%dx%d -> %dx%d).\n", src_width_align, src_height_align, dst_width_align, dst_height_align);

    if (mDevice == 1) {
        if (mScaler) {
            return mScaler->renderPlannerYUVChannel(fd_in, src_width_align, src_height_align, in.format, fd_out, dst_width_align, dst_height_align, outBuf->format,
                    in.crop.left + inWidth, in.crop.top, in.crop.right, in.crop.bottom, dst_width * inWidth / src_width, dst_height, COLOR_CHANNEL_Y | COLOR_CHANNEL_U | COLOR_CHANNEL_V);
        }
    }

    g2d_blt_h blit;
    memset(&blit, 0, sizeof(g2d_blt_h));
    blit.flag_h = G2D_BLT_NONE_H;
    blit.src_image_h.use_phy_addr = 0;
    blit.src_image_h.fd = fd_in;
    blit.dst_image_h.use_phy_addr = 0;
    blit.dst_image_h.fd = fd_out;
    blit.src_image_h.bbuff = 1;
    blit.src_image_h.format = G2D_FORMAT_YUV420_PLANAR;
    blit.src_image_h.width = src_width_align;
    blit.src_image_h.height = src_height_align;
    /* 如果不需要下采样，不需要设置resize参数 */
    // blit.src_image_h.resize.w = ;
    // blit.src_image_h.resize.h = ;
    blit.src_image_h.clip_rect.x = in.crop.left + inWidth;
    blit.src_image_h.clip_rect.y = in.crop.top;
    blit.src_image_h.clip_rect.w = inWidth;
    blit.src_image_h.clip_rect.h = src_height;
    blit.dst_image_h.bbuff = 1;
    blit.dst_image_h.format = G2D_FORMAT_YUV420_PLANAR;
    blit.dst_image_h.width = dst_width_align;
    blit.dst_image_h.height = dst_height_align;
    blit.dst_image_h.clip_rect.x = 0;
    blit.dst_image_h.clip_rect.y = 0;
    blit.dst_image_h.clip_rect.w = dst_width * inWidth / src_width;
    blit.dst_image_h.clip_rect.h = dst_height;
    int ret = 0;
	if (ioctl(mG2dFd, G2D_CMD_BITBLT_H, (unsigned long)(&blit)) < 0) {
        ALOGE("ioctl G2D_CMD_BITBLT_H error.\n");
        ret = -1;
    }
    usleep(2000);
    return ret;
}

int G2dWrapper::scaleUv(const PostProcess::Input& in, ANativeWindowBuffer* outBuf) {
    int fd_in = in.source->data[0];
    int fd_out = outBuf->handle->data[0];
    if (mDevice == 1) {
        if (mScaler) {
            return mScaler->renderPlannerYUVChannel(fd_in, in.width, in.height, in.format, fd_out, outBuf->stride, outBuf->height, outBuf->format,
                    in.crop.left, in.crop.top, in.crop.right, in.crop.bottom, outBuf->width, outBuf->height, COLOR_CHANNEL_U | COLOR_CHANNEL_V);
        } else {
            ALOGE("GPU scaler not initialize\n");
            return -1;
        }
    } else if (mDevice == 2) {
        if (clContext) {
            ALOGV("Run device %d begin\n", mDevice);
            unsigned int in_size = (in.width * in.height * 3) >> 1;
            unsigned int out_size = (outBuf->stride * outBuf->height * 3) >> 1;
            int scale = outBuf->width / width(in.crop);
            Aw_Opencl_Buffer *clInBuf = aw_create_opencl_buffer(clContext, fd_in, in_size);
            Aw_Opencl_Buffer *clOutBuf = aw_create_opencl_buffer(clContext, fd_out, out_size);
            aw_run_opencl_upsample(clContext, clInBuf, in.width * in.height, in.width / 2,
                    clOutBuf, outBuf->stride * outBuf->height, outBuf->stride / 2,
                    width(in.crop) / 2, height(in.crop) / 2, scale);
            aw_run_opencl_upsample(clContext, clInBuf, in.width * in.height * 5 / 4, in.width / 2,
                    clOutBuf, outBuf->stride * outBuf->height * 5 / 4, outBuf->stride / 2,
                    width(in.crop) / 2, height(in.crop) / 2, scale);
            aw_run_opencl_upsample_finish(clContext);
            aw_destroy_opencl_buffer(clInBuf);
            aw_destroy_opencl_buffer(clOutBuf);
            ALOGV("Run device %d end\n", mDevice);
            return 0;
        } else {
            ALOGE("Device %d not initialize\n", mDevice);
            return -1;
        }
    } else {
        if (mG2dFd == -1) {
            return -1;
        }
    }

    int src_width = width(in.crop) >> 1;
    int src_height = height(in.crop) >> 1;
    int src_width_align = in.width >> 1;
    int src_height_align = in.height >> 1;
    int dst_width = outBuf->width >> 1;
    int dst_height = outBuf->height >> 1;
    int dst_width_align = outBuf->stride >> 1;
    int dst_height_align = outBuf->height >> 1;

    ALOGV("g2d scale (%dx%d -> %dx%d).\n", src_width, src_height, dst_width, dst_height);
    ALOGV("align (%dx%d -> %dx%d).\n", src_width_align, src_height_align, dst_width_align, dst_height_align);
    g2d_blt_h blit;
    memset(&blit, 0, sizeof(g2d_blt_h));
    blit.flag_h = G2D_BLT_NONE_H;
    blit.src_image_h.use_phy_addr = 0;
    blit.src_image_h.fd = fd_in;
    blit.dst_image_h.use_phy_addr = 0;
    blit.dst_image_h.fd = fd_out;
    blit.src_image_h.bbuff = 1;
    blit.src_image_h.format = G2D_FORMAT_Y8;
    blit.src_image_h.width = src_width_align;
    blit.src_image_h.height = src_height_align * 6;
    /* 如果不需要下采样，不需要设置resize参数 */
    // blit.src_image_h.resize.w = ;
    // blit.src_image_h.resize.h = ;
    blit.src_image_h.clip_rect.x = (in.crop.left >> 1);
    blit.src_image_h.clip_rect.y = src_height_align * 4 + (in.crop.top >> 1);
    blit.src_image_h.clip_rect.w = src_width;
    blit.src_image_h.clip_rect.h = src_height;
    blit.dst_image_h.bbuff = 1;
    blit.dst_image_h.format = G2D_FORMAT_Y8;
    blit.dst_image_h.width = dst_width_align;
    blit.dst_image_h.height = dst_height_align * 6;
    blit.dst_image_h.clip_rect.x = 0;
    blit.dst_image_h.clip_rect.y = dst_height_align * 4;
    blit.dst_image_h.clip_rect.w = dst_width;
    blit.dst_image_h.clip_rect.h = dst_height;
    int ret = 0;
    if (ioctl(mG2dFd, G2D_CMD_BITBLT_H, (unsigned long)(&blit)) < 0) {
        ALOGE("ioctl G2D_CMD_BITBLT_H error.\n");
        ret = -1;
    }
    blit.src_image_h.clip_rect.y += src_height_align;
    blit.dst_image_h.clip_rect.y += dst_height_align;
    if (ioctl(mG2dFd, G2D_CMD_BITBLT_H, (unsigned long)(&blit)) < 0) {
        ALOGE("ioctl G2D_CMD_BITBLT_H error.\n");
        ret = -1;
    }
    return ret;
}

} // namespace sunxi

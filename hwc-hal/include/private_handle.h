#ifndef SUNXI_PRIVATE_HANDLE_H
#define SUNXI_PRIVATE_HANDLE_H

#include <hardware/graphics-sunxi.h>
#include GPU_PUBLIC_INCLUDE

namespace sunxi {

static inline const private_handle_t* from(buffer_handle_t buf) {
    return (const private_handle_t*)(buf);
}

#ifdef SUNXI_ALIGNMENT_CONVENTIONS

/**
 * @brief Get alignment for each plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @return const int[3] corresponding to y/u/v planes.
 */
static inline const int* getAwByteAlign(const private_handle_t* handle)
{
    static int RGBAlign_[3] = {2, 2, 2};
    static int YUVAlign_[3] = {16, 16, 16};

    switch (handle->format) {
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
        case HAL_PIXEL_FORMAT_AW_P010_UV:
        case HAL_PIXEL_FORMAT_AW_P010_VU:
        case HAL_PIXEL_FORMAT_YV12:
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
            return YUVAlign_;
        default:
            return RGBAlign_;
    }
}

/**
 * @brief Get byte stride of the 1st plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @return line stride in unit of byte
 */
static inline int getAllocStride(const private_handle_t* handle, int)
{
    return handle->aw_plane_info[0].byte_stride;
}

/**
 * @brief Get allocate width of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return allocate width
 */
static inline int getAllocWidth(const private_handle_t* handle, int plane = 0)
{
    if (plane == 0)
        return handle->aw_plane_info[plane].aligned_width;

    int factor;
    switch(handle->format) {
        // 2 plane
        case HAL_PIXEL_FORMAT_YCrCb_420_SP:
        case HAL_PIXEL_FORMAT_AW_NV12:
        case HAL_PIXEL_FORMAT_AW_NV12_10bit:
        case HAL_PIXEL_FORMAT_AW_NV21_10bit:
        case HAL_PIXEL_FORMAT_AW_P010_UV:
        case HAL_PIXEL_FORMAT_AW_P010_VU:
            factor = 2;
            break;
        // 3 plane
        case HAL_PIXEL_FORMAT_YV12:
        case HAL_PIXEL_FORMAT_AW_I420_10bit:
        case HAL_PIXEL_FORMAT_AW_YV12_10bit:
        default:
            factor = 1;
            break;
    }
    return handle->aw_plane_info[plane].aligned_width / factor;
}

/**
 * @brief Get allocate height of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return allocate height
 */
static inline int getAllocHeight(const private_handle_t* handle, int plane = 0)
{
    return handle->aw_plane_info[plane].aligned_height;
}

/**
 * @brief Get aligned width of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return buffer aligned width
 */
static inline int computeAlignedWidth(const private_handle_t* handle, int)
{
    return handle->aw_plane_info[0].aligned_width;
}

/**
 * @brief Get aligned height of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return buffer aligned height
 */
static inline int computeAlignedHeight(const private_handle_t* handle, int)
{
    return handle->aw_plane_info[0].aligned_height;
}

static inline int getBufferSize(const private_handle_t* handle, int)
{
    return handle->size;
}

static inline int getBufferUniqueId(const private_handle_t* handle)
{
    return handle->aw_buf_id;
}

/**
 * @brief Get byte stride of the target plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @param index plane index
 * @return line stride in unit of byte
 */
static inline int getPlanePitches(const private_handle_t* handle, int index)
{
    return handle->aw_plane_info[index].byte_stride;
}

/**
 * @brief Get offset of the target plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @param index plane index
 * @return plane offsets in unit of byte
 */
static inline int getPlaneOffsets(const private_handle_t* handle, int index)
{
    return handle->aw_plane_info[index].offset;
}

#else

#include "Formats.h"
#define SUNXI_BUF_ALIGN(x, a) (((x) + (a) - 1L) & ~((a) - 1L))

/**
 * @brief Get alignment for each plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @return const int[3] corresponding to y/u/v planes.
 */
static inline const int* getAwByteAlign(const private_handle_t* handle)
{
    return handle->aw_byte_align;
}

/**
 * @brief Get byte stride of the 1st plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @param bpp byte per pixel
 * @return line stride in unit of byte
 */
static inline int getAllocStride(const private_handle_t* handle, int bpp)
{
    return SUNXI_BUF_ALIGN(handle->width * bpp, handle->aw_byte_align[0]);
}

/**
 * @brief Get allocate width of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return allocate width
 */
static inline int getAllocWidth(const private_handle_t* handle, int plane = 0)
{
    return plane > 0 ? handle->stride / 2 : handle->stride;
}

/**
 * @brief Get allocate height of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @return allocate height
 */
static inline int getAllocHeight(const private_handle_t* handle, int plane = 0)
{
    return plane > 0 ? handle->height / 2 : handle->height;
}

/**
 * @brief Get aligned width of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @param bpp byte per pixel
 * @return buffer aligned width
 */
static inline int computeAlignedWidth(const private_handle_t* handle, int bpp)
{
    return SUNXI_BUF_ALIGN(handle->width * bpp, handle->aw_byte_align[0]) / bpp;
}

/**
 * @brief Get aligned height of the 1st plane (in pixel)
 *
 * @param handle buffer_handle_t to the target buffer
 * @param bpp byte per pixel
 * @return buffer aligned height
 */
static inline int computeAlignedHeight(const private_handle_t* handle, int bpp)
{
    return SUNXI_BUF_ALIGN(handle->height * bpp, handle->aw_byte_align[0]) / bpp;
}

static inline int getBufferSize(const private_handle_t* handle, int bpp)
{
    int size = handle->stride * handle->height * bpp / 8;
    return size;
}

#undef SUNXI_BUF_ALIGN

static inline int getBufferUniqueId(const private_handle_t* handle)
{
    return handle->aw_buf_id;
}

/**
 * @brief Get byte stride of the target plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @param index plane index
 * @return line stride in unit of byte
 */
static inline int getPlanePitches(const private_handle_t* handle, int index)
{
    return hal_format_plane_pitches(
            handle->format, handle->width, handle->height, &handle->aw_byte_align, index);
}

/**
 * @brief Get offset of the target plane
 *
 * @param handle buffer_handle_t to the target buffer
 * @param index plane index
 * @return plane offsets in unit of byte
 */
static inline int getPlaneOffsets(const private_handle_t* handle, int index)
{
    return hal_format_plane_offsets(
            handle->format, handle->width, handle->height, &handle->aw_byte_align, index);
}

#endif // SUNXI_ALIGNMENT_CONVENTIONS

} // namespace sunxi

#endif

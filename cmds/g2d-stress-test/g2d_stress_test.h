#ifdef __cplusplus
extern "C" {
#endif

#ifndef __G2D_HAL_H__
#define __G2D_HAL_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sunxi_g2d.h"

#define G2D_DEVICE_PATH "/dev/g2d"

/* some debug method. */
#define G2D_HAL_INFO(fmt, args...) \
    do {\
        printf("[G2D INFO] (%s) line:%d: " fmt "\n", __func__, __LINE__, ##args);\
    } while (0)

#define G2D_HAL_ERR(fmt, args...) \
    do {\
        printf("[G2D ERR] (%s) line:%d: " fmt "\n", __func__, __LINE__, ##args);\
    } while (0)

typedef enum {
    OK,
    PARAM_INVALID = -1,
    G2D_DEV_ERR,

} g2d_status;

/*
 * When g2d_layer as output, the coor is not used.
 */
struct g2d_layer {
    // 0:buffer_mode, 1:color_mode.
    // Rotation channel does not support color mode.
    int               bcolor;

    /* color mode */
    unsigned int      color;

    /* buffer mode */
    g2d_fmt_enh          format;
    __u32             width;
    __u32             height;
    g2d_color_gmt     gamut;
    enum color_range  color_range;
    g2d_rect          clip_rect;
    g2d_coor          coor;
    __u32             laddr[3];
    __u32             haddr[3];
    __u32             align[3];
    int               fd;             // dma-buf fd
};

/**
 * version: 2.0
 *
 * G2D IP desc:
 *    mixer:
 *
 *    vi_channel(scaler inside)------\
 *                                     blender --> output
 *    ui_channel ---\                /
 *    ui_channel ---->  rop  -------/
 *    ui_channel ---/
 *
 *    rotator:
 *    rot_channel ----> output
 *
 *    usage:
 *        You can config all of modules in IP by using module's struct.
 *        Something worth talking about that the output module is just a layer.
 */

/*
 * channel and blender can do premultiply. They are usually opened together.
 * Therefore, this structure is defined uniformly and placed in the channel by
 * default.
 */
struct alpha_premul {
    int                  bpremul;
    __u8                  alpha;
    g2d_alpha_mode_enh    mode;
};

struct g2d_scaler {
    unsigned int width;
    unsigned int height;
};

struct vi_channel {
    struct g2d_layer input;
    struct alpha_premul premul;
    struct g2d_scaler resize;
};

struct ui_channel {
    struct g2d_layer input;
    struct alpha_premul premul;
};

struct rot_channel {
    struct g2d_layer input;
    g2d_blt_flags_h flag;
#ifdef G2D_LBC_SUPPORT
    bool        enable;
    __u32    lbc_cmp_ratio;
    bool    enc_is_lossy;
    bool    dec_is_lossy;
#endif
};

// We only use ui_channel[2] to handle pic,
// so the rop module does not need to be configured
struct rop {
    unsigned int dwval;
};

struct g2d_blender {
    g2d_bld_cmd_flag  bld_cmd;
    g2d_ck            ck_para;
    unsigned int      bg_color;

};

/*
 * The following are the functions currently provided by G2D, which are composed
 * of modules.
 */

struct g2d_rotate {
    struct rot_channel rot_ch; // coor is invalid.
    struct g2d_layer output;
};

struct g2d_scale {
    struct vi_channel vi_ch;
    struct g2d_layer output;
};

// This implament can do scale, fillcolor, blend in one time.
struct g2d_blend {
    struct vi_channel vi_ch;
    struct ui_channel ui_ch;
    struct g2d_blender bld;
    struct g2d_layer  output;
};

int g2d_device_open();
void g2d_device_close();

g2d_status g2d_do_rotate(struct g2d_rotate *p_rotate);
g2d_status g2d_do_scale(struct g2d_scale *p_scale);
g2d_status g2d_do_blend(struct g2d_blend *p_blend);

/* +++++++++++++++++++++++++++++++++ */

#endif  // __G2D_HAL_H__
#ifdef __cplusplus
}
#endif



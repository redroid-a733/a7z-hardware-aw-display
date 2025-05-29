#include <stdlib.h>
#include <sys/ioctl.h>
#include <string.h>
#include <fcntl.h>

#include "debug.h"
#include "sunxi_drm.h"
#include "hardwares/driver_api.h"

#define DISP_MASK 0xf

static int devfd = -1;
static int drmfd = -1;

static int get_dispdev_fd(void) {
    if (devfd < 0) {
        devfd = open("/dev/disp", O_RDWR);
        if (drmfd < 0)
            drmfd = open("/dev/dri/card0", O_RDWR);
    }
    return devfd > 0 ? devfd : drmfd;
}

static int drm_pq_gamma_proc(int cmd, unsigned long *arg_in)
{
    unsigned long arg[4];
    struct gamma_para para;

    para.cmd = cmd == DISP_LCD_SET_GAMMA_TABLE ? PQ_WRITE_AND_UPDATE : PQ_READ;
    para.lut = (void *)arg_in[1];
    para.size = (unsigned int)arg_in[2] / sizeof(u32);
    arg[0] = PQ_GAMMA;
    arg[1] = arg_in[0];//hw id
    arg[2] = (unsigned long)&para;
    arg[3] = arg_in[2];
    return ioctl(drmfd, DRM_IOCTL_SUNXI_PQ_PROC, arg);
}

static int drm_pq_fcm_proc(int cmd, unsigned long *arg_in)
{
    UNUSED(cmd);
    unsigned long arg[4];
    arg[0] = PQ_FCM;
    arg[1] = arg_in[1];
    arg[2] = arg_in[2];
    arg[3] = sizeof(struct fcm_info);
    return ioctl(drmfd, DRM_IOCTL_SUNXI_PQ_PROC, arg);
}

static int drm_pq_lcd_para_proc(int cmd, unsigned long *arg_in)
{
    unsigned long arg[4];

    UNUSED(cmd);
    arg[0] = arg_in[0];
    arg[1] = arg_in[1];
    arg[2] = arg_in[2];
    arg[3] = sizeof(struct fcm_info);
    return ioctl(drmfd, DRM_IOCTL_SUNXI_PQ_PROC, arg);
}

static int drm_pq_csc_proc(int cmd, unsigned long *arg_in)
{
    UNUSED(cmd);
    int sub_cmd;
    int is_read;
    int choice;
    struct csc_info *info;
    unsigned long arg[4];
    struct matrix_user *m;
    struct enhance_data *e = (void *)arg_in[2];
    int ret;

    info = malloc(sizeof(*info));
    memset(info, 0, sizeof(*info));
    sub_cmd = e->cmd;
    is_read = e->read;
    info->cmd = is_read ? PQ_READ : PQ_WRITE_AND_UPDATE;
    /* 0: bcsh, 1: r2y matrix 2: y2r matrix*/
    if (sub_cmd == 1 || sub_cmd == 2) {
        m = (void *)arg_in[2];
        info->dirty = MATRIX_DIRTY;
        choice = m->choice;
        info->matrix.type = choice;
        if (sub_cmd == 2)
            info->matrix.type += R2Y_ENHANCE;
        memcpy(&info->matrix.matrix, &m->matrix, sizeof(m->matrix));
    } else if (sub_cmd == 0) {
        info->dirty = BCSH_DIRTY;
        info->enhance.contrast = e->contrast;
        info->enhance.brightness = e->brightness;
        info->enhance.saturation = e->saturation;
        info->enhance.hue = e->hue;
    } else {
        free(info);
        return -1;
    }

    arg[0] = PQ_COLOR_MATRIX;
    arg[1] = arg_in[1];
    arg[2] = (unsigned long)info;
    arg[3] = sizeof(*info);

    ret = ioctl(drmfd, DRM_IOCTL_SUNXI_PQ_PROC, arg);
    if (is_read) {
        if (sub_cmd == 0) {
            e->contrast = info->enhance.contrast;
            e->brightness = info->enhance.brightness;
            e->saturation = info->enhance.saturation;
            e->hue = info->enhance.hue;
        } else {
            memcpy(&m->matrix, &info->matrix.matrix, sizeof(m->matrix));
        }
    }

    free(info);
    return ret;
}

int pq_ioctl(int request, unsigned long *arg)
{
    int cmd_map[] = {DISP_PQ_PROC, DISP_LCD_SET_GAMMA_TABLE,
                     DISP_LCD_GET_GAMMA_TABLE, DISP_LCD_GAMMA_CORRECTION_ENABLE,
                     PQ_COLOR_MATRIX, DISP_RELOAD_LCD,};
    bool found = false;
    int *cmd;

    get_dispdev_fd();
    for (int i = 0; i < sizeof(cmd_map) / sizeof(cmd_map[0]); i++) {
        if (cmd_map[i] == request) {
            found = true;
            break;
        }
    }
    if (!found) {
        dloge("not support ioctl cmd %d\n", request);
        return -1;
    }
    if (devfd > 0) {
        return ioctl(devfd, request, arg);
    } else if (drmfd > 0) {
        if (request == DISP_LCD_GAMMA_CORRECTION_ENABLE)
            return 0;
        if (request == DISP_LCD_SET_GAMMA_TABLE || request == DISP_LCD_GET_GAMMA_TABLE)
            return drm_pq_gamma_proc(request, arg);
        if (arg[0] == PQ_FCM)
            return drm_pq_fcm_proc(request, arg);
        if (arg[0] == PQ_COLOR_MATRIX)
            return drm_pq_csc_proc(request, arg);
        if (request == DISP_RELOAD_LCD)
            return drm_pq_lcd_para_proc(request, arg);
        cmd = (void *)arg[2];
        if (arg[1] & (1 << 4)) {
            *cmd = PQ_READ;
        } else {
            *cmd = PQ_WRITE_AND_UPDATE;
        }
        arg[1] &= DISP_MASK;
        return ioctl(drmfd, DRM_IOCTL_SUNXI_PQ_PROC, arg);
    }
    dloge("disp dev not found\n");
    return -1;
}



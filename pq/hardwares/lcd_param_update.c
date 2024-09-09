/*
 * Copyright (C) 2023  Allwinnertech
 * Author: xiaozhineng <xiaozhineng@allwinnertech.com>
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
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "debug.h"
#include "fcm/fcm.h"
#include "hardwares/driver_api.h"
#include "pqal.h"
#include "sockets/protocol.h"
#include "pqdata/config.h"
#include "lcd_param_update.h"

static int get_dispdev_fd(void) {
    static int devfd = -1;
    if (devfd < 0) {
        devfd = open("/dev/disp", O_RDWR);
    }
    return devfd;
}

int set_lcd_timing(const char* data, int size)
{
    const struct hardware_data* hwdat = pq_hardware_data();
    unsigned long arg[4] = {0};

    if (size < sizeof(lcd_screen_param_t)) {
        dloge("packet size error, size=%d sizeof(para)=%zu", size, sizeof(lcd_screen_param_t));
        return -1;
    }
    dloge("lcd_timing packet size=%d sizeof(para)=%zu", size, sizeof(lcd_screen_param_t));

    lcd_screen_param_t* lcd_timing = malloc(sizeof(lcd_screen_param_t));
    memcpy(lcd_timing, data, sizeof(lcd_screen_param_t));
    dloge("lcd_timing->lcd_node=%d", lcd_timing->lcd_node);
    for (int i = 0; i < LCD_REG_COUNT; i++) {
        dloge("lcd_timing->value[%d]=%d", i, lcd_timing->value[i]);
    }

    arg[0] = (unsigned long)PQ_SET_REG;
    arg[1] = (unsigned long)lcd_timing->lcd_node;
    arg[2] = (unsigned long)lcd_timing;
    arg[3] = (unsigned long)sizeof(lcd_screen_param_t);
    int ret = ioctl(get_dispdev_fd(), DISP_RELOAD_LCD, (unsigned long)arg);
    if (ret) {
        dloge("DISP_PQ_PROC failed: %d port=%d", ret, hwdat->port);
        free(lcd_timing);
        return -1;
    }

    free(lcd_timing);
    return 0;
}

int get_lcd_timing(char* data, int size)
{
    const struct hardware_data* hwdat = pq_hardware_data();
    unsigned long arg[4] = {0};

    if (size < sizeof(lcd_screen_param_t)) {
        dloge("packet size error, size=%d sizeof(para)=%zu", size, sizeof(lcd_screen_param_t));
        return -1;
    }
    dloge("lcd_timing packet size=%d sizeof(para)=%zu", size, sizeof(lcd_screen_param_t));

    lcd_screen_param_t* lcd_timing = malloc(sizeof(lcd_screen_param_t));

    memcpy(lcd_timing, data, sizeof(lcd_screen_param_t));
    dloge("lcd_timing->lcd_node=%d", lcd_timing->lcd_node);
    lcd_timing->id = LCD_PARAM_UPDATE;

    arg[0] = (unsigned long)PQ_GET_REG;
    arg[1] = (unsigned long)lcd_timing->lcd_node;
    arg[2] = (unsigned long)lcd_timing;
    arg[3] = (unsigned long)sizeof(lcd_screen_param_t);
    int ret = ioctl(get_dispdev_fd(), DISP_RELOAD_LCD, (unsigned long)arg);
    if (ret) {
        dloge("DISP_PQ_PROC failed: %d port=%d", ret, hwdat->port);
        free(lcd_timing);
        return -1;
    }

    for (int i = 0; i < LCD_REG_COUNT; i++) {
        dloge("disp: lcd_timing->value[%d]=%d", i, lcd_timing->value[i]);
    }
    memcpy(data, lcd_timing, sizeof(lcd_screen_param_t));
    free(lcd_timing);
    return 0;

}

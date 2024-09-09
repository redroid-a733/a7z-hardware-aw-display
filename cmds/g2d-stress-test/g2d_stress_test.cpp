/*
 * g2d_hal/g2d_hal.c
 *
 * Copyright (c) 2007-2022 Allwinnertech Co., Ltd.
 * Author: libairong <libairong@allwinnertech.com>
 *
 * g2d hal
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 */
#include <iostream>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>

#include "g2d_stress_test.h"
#include <BufferAllocator/BufferAllocator.h>

struct DmaBuffer {
    int handle = -1;
    uint32_t size = 0;
    void* vaddr = nullptr;
};

enum device_status {
    ABNORMAL = 0,  // ABNORMAL Must be 0.
    NORMAL,
};

struct g2d_device_info {
    int g2d_fd;
    enum device_status status;
};

static struct g2d_device_info device_info;

int g2d_device_open() {
    if (device_info.g2d_fd == 0) {
        device_info.g2d_fd = open(G2D_DEVICE_PATH, O_RDWR);

        if (device_info.g2d_fd < 0) {
            device_info.g2d_fd = 0;
            device_info.status = ABNORMAL;
            G2D_HAL_ERR("Open G2D device failed!");
            return -1;
        }
    }

    device_info.status = NORMAL;
    return OK;
}

void g2d_device_close() {
    if (device_info.g2d_fd != 0) {
        close(device_info.g2d_fd);
        device_info.status = ABNORMAL;
    }
}

g2d_status g2d_ioctl(int fd, int req, void* arg) {
    int ret = ioctl(fd, req, arg);

    if (ret < 0) {
        G2D_HAL_ERR("ioctl %d failed with code : %d\n", req, ret);
        return PARAM_INVALID;
    }

    return OK;
}

int g2d_do_rotate(int input_fd, int output_fd) {
    g2d_blt_h blt;
    int ret;

    // check device.
    if (device_info.status != NORMAL)
        return G2D_DEV_ERR;
    memset(&blt, 0, sizeof(g2d_blt_h));

    blt.flag_h = G2D_ROT_90;
    /* configure src image */
    blt.src_image_h.bbuff            = 1;
    blt.src_image_h.fd           = input_fd;
    blt.src_image_h.use_phy_addr = 0;
    blt.src_image_h.format       = G2D_FORMAT_YUV420UVC_U1V1U0V0;
    blt.src_image_h.laddr[0]     = 0;
    blt.src_image_h.laddr[1]     = 0;
    blt.src_image_h.laddr[2]     = 0;
    blt.src_image_h.haddr[0]     = 0;
    blt.src_image_h.haddr[1]     = 0;
    blt.src_image_h.haddr[2]     = 0;
    blt.src_image_h.width        = 2048;
    blt.src_image_h.height       = 2048;
    blt.src_image_h.align[0]     = 0;
    blt.src_image_h.align[1]     = 0;
    blt.src_image_h.align[2]     = 0;
    blt.src_image_h.clip_rect.x  = 0;
    blt.src_image_h.clip_rect.y  = 0;
    blt.src_image_h.clip_rect.w  = 2048;
    blt.src_image_h.clip_rect.h  = 2048;
    blt.src_image_h.coor.x       = 0;
    blt.src_image_h.coor.y       = 0;
    blt.src_image_h.gamut        = G2D_BT601;
    blt.src_image_h.color_range  = COLOR_RANGE_0_255;

    /* configure dst image */
    blt.dst_image_h.bbuff            = 1;
    blt.dst_image_h.format       = G2D_FORMAT_YUV420UVC_U1V1U0V0;
    blt.dst_image_h.fd           = output_fd;
    blt.dst_image_h.use_phy_addr = 0;
    blt.dst_image_h.laddr[0]     = 0;
    blt.dst_image_h.laddr[1]     = 0;
    blt.dst_image_h.laddr[2]     = 0;
    blt.dst_image_h.haddr[0]     = 0;
    blt.dst_image_h.haddr[1]     = 0;
    blt.dst_image_h.haddr[2]     = 0;
    blt.dst_image_h.width        = 2048;
    blt.dst_image_h.height       = 2048;
    blt.dst_image_h.align[0]     = 0;
    blt.dst_image_h.align[1]     = 0;
    blt.dst_image_h.align[2]     = 0;
    blt.dst_image_h.clip_rect.x  = 0;
    blt.dst_image_h.clip_rect.y  = 0;
    blt.dst_image_h.clip_rect.w  = 2048;
    blt.dst_image_h.clip_rect.h  = 2048;
    blt.dst_image_h.gamut        = G2D_BT601;
    blt.dst_image_h.color_range  = COLOR_RANGE_0_255;

    ret = g2d_ioctl(device_info.g2d_fd, G2D_CMD_BITBLT_H, (void *)(&blt));

    return ret;
}

int DmaBuffer_initWithSize(struct DmaBuffer *dmabuf)
{
    int buf = -1;

    std::unique_ptr<BufferAllocator> Allocator(new BufferAllocator());
    buf = Allocator->AllocSystem(false, dmabuf->size);
    if (buf < 0) {
        std::cout << "dmabufheap alloacte faile, buf= " << buf << std::endl;
        return -1;
    }
    dmabuf->handle = buf;
    dmabuf->vaddr = mmap(nullptr, dmabuf->size, PROT_READ|PROT_WRITE, MAP_SHARED, dmabuf->handle, 0);
    if (dmabuf->vaddr == MAP_FAILED) {
        std::cout << "mmap failed: " << strerror(errno) << std::endl;
        return -1;
    }

    return 0;
}

static int initfromfile(const char* path, void * buf_vaddr, size_t buf_len)
{
    struct stat statbuff;
    if (stat(path, &statbuff) < 0) {
        std::cout << "raw-decoder: can not find the image file: " << path << std::endl;
        return -EINVAL;
    }

    int fd = open(path, O_RDONLY, 0);
    if (fd == -1) {
        std::cout << "raw-decoder: could not open " << path << std::endl;
        return -EINVAL;
    }

    void* vaddr = mmap(nullptr, buf_len, PROT_READ, MAP_SHARED, fd, 0);
    if (vaddr == MAP_FAILED) {
        std::cout << " mmap failed: " << strerror(errno) << std::endl;
        close(fd);
        return -1;
    }
    memcpy(buf_vaddr, vaddr, buf_len);

    munmap(vaddr, buf_len);
    close(fd);
    return 0;
}

static int save2file(const char* path, void* buf_vaddr, size_t buf_len)
{
    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd == -1) {
        std::cout << "could not open " << path << std::endl;
        return -EINVAL;
    }
    write(fd, buf_vaddr, buf_len);
    close(fd);
    return 0;
}

static int cal_md5sum(const char * path, char *md5sum)
{
    FILE *fp;
    char command[150];
    sprintf(command, "md5sum %s", path);
    fp = popen(command, "r");
    fgets(md5sum, 33, fp);
    pclose(fp);
    return 0;
}

static int compare_file(const char* inputfile_path, const char* outputfile_path)
{
    char inputfile_md5sum[33];
    char outputfile_md5sum[33];
    int i = 0;
    cal_md5sum(inputfile_path, inputfile_md5sum);
    cal_md5sum(outputfile_path, outputfile_md5sum);
    for (i = 0; i < 32; i++){
        if (inputfile_md5sum[i] != outputfile_md5sum[i]) {
            std::cout << "G2D convert failed: output file not match with golden file" << std::endl;
            exit(1);
        }
    }
    return 0;
}
int main(int argc, char *argv[])
{
    g2d_device_open();
    int delaytime_perframe = 0;
    std::string input_file("/vendor/etc/display/g2d_stress_test/data/NV12_2048x2048_bike.bin");
    std::string output_file("/data/Rotate90_NV12_2048x2048_bike.bin");
    std::string golden_file("/vendor/etc/display/g2d_stress_test/golden_data/Golden_Rotate90_NV12_2048x2048_bike.bin");
    int buf_size = 6291456;
    int copy_size = 6291456;
    int i = 0 ;
    while (i < argc) {
        if ( ! strcmp(argv[i], "-delaytime")) {
            if (argc > i+1) {
                i++;
                delaytime_perframe = atoi(argv[i]);
            }
        }
        i++;
    }
    struct DmaBuffer input_buffer;
    struct DmaBuffer output_buffer;
    input_buffer.size  = buf_size;
    output_buffer.size = buf_size;
    DmaBuffer_initWithSize(&input_buffer);
    DmaBuffer_initWithSize(&output_buffer);
    initfromfile(input_file.c_str(), input_buffer.vaddr, copy_size);

    while (1) {
        g2d_do_rotate(input_buffer.handle, output_buffer.handle);
        save2file(output_file.c_str(), output_buffer.vaddr, copy_size);
        compare_file(output_file.c_str(), golden_file.c_str());
        usleep(delaytime_perframe);
    }
}


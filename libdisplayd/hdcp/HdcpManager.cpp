#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#include "HdcpManager.h"

#define _DEBUG_TAG "   hdcp: "
#include "debug.h"

#define HDMI_DEV_PATH       "/dev/hdmi"
#define FIRMWARE_PATH       "/vendor/etc/hdcp/esm.fex"
#define SYSPATH_HDCP_ENABLE "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_enable"
#define SYSPATH_HDCP_STATUS "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_status"
#define SYSPATH_HDCP_TYPE   "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_type"

#define AW_IOCTL_HDMI_HDCP22_LOAD_FW         _IOW('h', 1, unsigned int)
#define AW_IOCTL_HDMI_HDCP_ENABLE            _IOW('h', 2, unsigned int)
#define AW_IOCTL_HDMI_HDCP_DISABLE           _IOW('h', 3, unsigned int)
#define AW_IOCTL_HDMI_HDCP_INFO              _IOR('h', 4, unsigned int)

struct hdmi_hdcp_info {
    unsigned int hdcp_type;
    unsigned int hdcp_status;
};

enum aw_hdcp_status_e {
    AW_HDCP_DISABLE = 0,
    AW_HDCP_ING,
    AW_HDCP_FAILED,
    AW_HDCP_SUCCESS,
};

enum aw_hdcp_type_e {
    AW_HDCP_TYPE_HDCP14 = 0,
    AW_HDCP_TYPE_HDCP22,
};

static int read_from_file(const char *path, char *buf, size_t size)
{
    int fd = open(path, O_RDONLY, 0);
    if (fd < 0) {
        dd_error("Could not open '%s', %s(%d)", path, strerror(errno), errno);
        return -errno;
    }
    ssize_t count = read(fd, buf, size);
    close(fd);
    return count;
}

static int write_to_file(const char *path, const char *buffer, int i) {
    int fd = open(path, O_WRONLY, 0);
    if (fd < 0) {
        dd_error("Could not open '%s', %s(%d)", path, strerror(errno), errno);
        return -1;
    }
    write(fd, buffer, i);
    close(fd);
    return 0;
}

static int hdmi_ioctl(int cmd, unsigned long *arg)
{
    int fd = open(HDMI_DEV_PATH, O_RDWR);
    if (fd < 0) {
        dd_error("Could not open hdmi device, %s(%d)", strerror(errno), errno);
        return -errno;
    }
    if (ioctl(fd, cmd, arg)) {
        close(fd);
        dd_error("hdmi ioctl error, %s(%d)", strerror(errno), errno);
        return -errno;
    }
    close(fd);
    return 0;
}

HdcpManager::HdcpManager()
    : mFirmwareReady(false), mHdcpEnabled(false)
{
}

int HdcpManager::configHdcp(bool enable)
{
    if (enable && !mFirmwareReady) {
        loadFirmware(FIRMWARE_PATH);
    }

    int cmd = enable ? AW_IOCTL_HDMI_HDCP_ENABLE : AW_IOCTL_HDMI_HDCP_DISABLE;
    unsigned long arg[3] = { 0 };
    if (!hdmi_ioctl(cmd, arg)) {
        mHdcpEnabled = enable;
        return 0;
    }

    if (write_to_file(SYSPATH_HDCP_ENABLE, enable ? "1":"0", 1) == 0) {
        mHdcpEnabled = enable;
        return 0;
    }
    return -1;
}

HdcpManager::HdcpLevel HdcpManager::getConnectedHdcpLevel() const
{
    if (!mHdcpEnabled)
        return HDCP_UNKNOWN;

    char type = -1;
    struct hdmi_hdcp_info hdcp_info;
    memset(&hdcp_info, 0, sizeof(hdcp_info));

    unsigned long arg[3] = { 0 };
    arg[0] = (uintptr_t)&hdcp_info;
    if (!hdmi_ioctl(AW_IOCTL_HDMI_HDCP_INFO, arg)) {
        type = hdcp_info.hdcp_type;
        goto out;
    }

    if (read_from_file(SYSPATH_HDCP_TYPE, &type, 1) != 1) {
        dd_error("read '%s' failed!", SYSPATH_HDCP_TYPE);
        goto out_fail;
    }

out:
    dd_info("hdcp type %d", type);
    if (type == AW_HDCP_TYPE_HDCP14)
        return HDCP_V1;
    else if (type == AW_HDCP_TYPE_HDCP22)
        return HDCP_V2_2;
out_fail:
    return HDCP_UNKNOWN;
}

HdcpManager::HdcpAuthorizedStatus HdcpManager::getAuthorizedStatus() const
{
    if (!mHdcpEnabled)
        return UN_AUTHORIZED;

    char state = 0;
    struct hdmi_hdcp_info hdcp_info;
    memset(&hdcp_info, 0, sizeof(hdcp_info));

    unsigned long arg[3] = { 0 };
    arg[0] = (uintptr_t)&hdcp_info;
    if (!hdmi_ioctl(AW_IOCTL_HDMI_HDCP_INFO, arg)) {
        state = hdcp_info.hdcp_status;
        goto out;
    }

    if (read_from_file(SYSPATH_HDCP_STATUS, &state, 1) != 1) {
        dd_error("read '%s' failed!", SYSPATH_HDCP_STATUS);
        goto out_fail;
    }

out:
    dd_info("hdcp status %d", state);
    if (state == AW_HDCP_SUCCESS)
        return AUTHORIZED;
    else if (state == AW_HDCP_DISABLE || state == AW_HDCP_ING)
        return UN_AUTHORIZED;
out_fail:
    return ERROR;
}

#define ESM_IMG_SIZE (200*1024)
int HdcpManager::loadFirmware(const char *fw)
{
    mFirmwareReady = false;
    char *esmimg = (char *)malloc(ESM_IMG_SIZE);
    if (esmimg == nullptr) {
        dd_error("malloc esm image memory failed!");
        return -ENOMEM;
    }

    int length = read_from_file(fw, esmimg, ESM_IMG_SIZE);
    if (length > 0) {
        dd_info("read firmware '%s', size=%d", fw, length);

        unsigned long arg[3] = { 0 };
        arg[0] = (unsigned long)esmimg;
        arg[1] = length;

        if (!hdmi_ioctl(AW_IOCTL_HDMI_HDCP22_LOAD_FW, arg)) {
            mFirmwareReady = true;
            dd_info("ioctl load hdcp2.2 firmware success (size=%d)", length);
        } else {
            dd_error("ioctl load hdcp2.2 firmware failed!");
        }
    } else {
        dd_error("read firmware '%s' failed!", fw);
    }

    free(esmimg);
    return mFirmwareReady ? 0 : -1;
}

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <utils/Log.h>

#include "HdcpManager.h"
#include "log.h"

#define FIRMWARE_PATH           "/vendor/etc/hdcp/"
#define FIRMWARE_MODULE_PATH    "/sys/module/firmware_class/parameters/path"
#define SYSPATH_FIRMWARE_LOADER "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_loader"
#define SYSPATH_HDCP_ENABLE     "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_enable"
#define SYSPATH_HDCP_STATUS     "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_status"
#define SYSPATH_HDCP_TYPE       "/sys/devices/virtual/hdmi/hdmi/attr/hdcp_type"

enum aw_hdcp_status_e {
    SUNXI_HDCP_DISABLE = 0,
    SUNXI_HDCP_ING,
    SUNXI_HDCP_FAILED,
    SUNXI_HDCP_SUCCESS,
};

enum aw_hdcp_type_e {
    SUNXI_HDCP_TYPE_NULL = -1,
    SUNXI_HDCP_TYPE_HDCP14  = 0,
    SUNXI_HDCP_TYPE_HDCP22  = 1,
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

HdcpManager::HdcpManager()
    : mFirmwareReady(false), mHdcpEnabled(false)
{
}

int HdcpManager::configHdcp(bool enable)
{
    if (enable && !mFirmwareReady) {
        int ret = write_to_file(FIRMWARE_MODULE_PATH, FIRMWARE_PATH, sizeof(FIRMWARE_PATH));
        if (ret < 0)
            return ret;

        ret = write_to_file(SYSPATH_FIRMWARE_LOADER, "1", 1);
        if (ret < 0)
            return ret;

        mFirmwareReady = true;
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

    if (read_from_file(SYSPATH_HDCP_TYPE, &type, 1) != 1) {
        dd_error("read '%s' failed!", SYSPATH_HDCP_TYPE);
        return HDCP_UNKNOWN;
    }

    dd_info("hdcp type %d", type);
    if (type == SUNXI_HDCP_TYPE_HDCP14)
        return HDCP_V1;
    else if (type == SUNXI_HDCP_TYPE_HDCP22)
        return HDCP_V2_2;

    return HDCP_UNKNOWN;
}

HdcpManager::HdcpAuthorizedStatus HdcpManager::getAuthorizedStatus() const
{
    if (!mHdcpEnabled)
        return UN_AUTHORIZED;

    char state = 0;

    if (read_from_file(SYSPATH_HDCP_STATUS, &state, 1) != 1) {
        dd_error("read '%s' failed!", SYSPATH_HDCP_STATUS);
        return ERROR;
    }

    dd_info("hdcp status %d", state);
    if (state == SUNXI_HDCP_SUCCESS)
        return AUTHORIZED;
    else if (state == SUNXI_HDCP_DISABLE || state == SUNXI_HDCP_ING)
        return UN_AUTHORIZED;

    return ERROR;
}

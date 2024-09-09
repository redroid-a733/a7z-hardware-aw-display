

#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <utils/Log.h>
#include <errno.h>
#include <string.h>

#include "disputils.h"
#include "uniquefd.h"

// Wrapper class to maintain dispdev fd
class dispdev {
public:
    static dispdev& getInstance() {
        static dispdev _instance;
        return _instance;
    }
    inline int getHandleFd() { return mDispfd.get(); }
    static int fd() { return getInstance().getHandleFd(); }

private:
    dispdev();
   ~dispdev() = default;
    dispdev(const dispdev&) = delete;
    dispdev& operator=(const dispdev&) = delete;
    sunxi::uniquefd mDispfd;
};

dispdev::dispdev() {
    int fd = open("/dev/disp", O_RDWR);
    if (fd < 0) {
        ALOGE("Open '/dev/disp' failed, %s", strerror(errno));
    }
    mDispfd = sunxi::uniquefd(fd);
}

struct bootConfigListDeleter {
    void operator()(struct disp_boot_config_list *cfg_list) {
        delete[] (char *)cfg_list;
    }
};

int getDisplayBootConfig(std::shared_ptr<struct disp_boot_config_list>& configList)
{
    unsigned long args[4] = {0};
    int num = ioctl(dispdev::fd(), DISP_GET_BOOT_CONFIG, (unsigned long)args);
    if (num <= 0) {
        ALOGE("ioctl DISP_GET_BOOT_CONFIG error%d", num);
        return -1;
    }

    struct bootConfigListDeleter deleter;
    struct disp_boot_config_list *cfg_list = (disp_boot_config_list *)new char[sizeof(disp_boot_config_list) +
                                                                               sizeof(disp_boot_config) * num]{};
    args[0] = (unsigned long)cfg_list;
    if (ioctl(dispdev::fd(), DISP_GET_BOOT_CONFIG, (unsigned long)args) < 0) {
        ALOGE("ioctl DISP_GET_BOOT_CONFIG error");
        return -1;
    }
    configList.reset(cfg_list, deleter);

    return 0;
}

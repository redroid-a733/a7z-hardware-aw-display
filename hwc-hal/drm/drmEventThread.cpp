/*
 * Copyright (C) 2023  Allwinnertech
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

#include "drmEventThread.h"
#include "Debug.h"
#include "drmClient.h"

#include <assert.h>
#include <errno.h>
#include <linux/netlink.h>
#include <sys/socket.h>

#include <hardware/hardware.h>
#include <hardware/hwcomposer.h>
#include <log/log.h>
#include <string.h>
#include <xf86drm.h>

namespace sunxi {

DrmEventThread::DrmEventThread(DrmClient& drm) : mDrmClient(drm) {}

void DrmEventThread::init()
{
    if (pipe2(mPipeFds, O_NONBLOCK) != 0) {
        DLOGW("pipe2 failed: %s", strerror(errno));
        mPipeFds[0] = mPipeFds[1] = -1;
    }
    mThread = std::thread(&DrmEventThread::threadLoop, this);
    pthread_setname_np(mThread.native_handle(), "Event-Thread");
}

void DrmEventThread::stop()
{
    DLOGI("stop DrmEventThread ...");
    mTerminate = true;
    write(mPipeFds[1], mPipeFds, 1);
    mThread.join();
    close(mPipeFds[0]);
    close(mPipeFds[1]);
}

int DrmEventThread::ueventInit()
{
    int fd = socket(PF_NETLINK, SOCK_DGRAM, NETLINK_KOBJECT_UEVENT);
    if (fd < 0) {
        DLOGE("Failed to open uevent socket: %d", fd);
        return fd;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    mUeventFd.reset(fd);

    struct sockaddr_nl addr;
    memset(&addr, 0, sizeof(addr));
    addr.nl_family = AF_NETLINK;
    addr.nl_pid = 0;
    addr.nl_groups = 0xFFFFFFFF;

    int ret = bind(mUeventFd.get(), (struct sockaddr *)&addr, sizeof(addr));
    if (ret) {
        DLOGE("Failed to bind uevent socket %d", -errno);
        return -errno;
    }

    return 0;
}

void DrmEventThread::registerHotplugHandler(DrmEventHandler* handler)
{
    mHotplugHandler = handler;
}

void DrmEventThread::ueventHandler()
{
    char buffer[1024];
    int ret;

    while (true) {
        ret = read(mUeventFd.get(), &buffer, sizeof(buffer));
        if (ret == 0) {
            return;
        } else if (ret < 0) {
            if (errno != EAGAIN)
                DLOGE("Got error reading uevent: %d, %s", ret, strerror(errno));
            return;
        }

        if (!mHotplugHandler)
            continue;

        bool drm_event = false, hotplug_event = false;
        for (int i = 0; i < ret;) {
            char *event = buffer + i;
            if (strcmp(event, "DEVTYPE=drm_minor"))
                drm_event = true;
            else if (strcmp(event, "HOTPLUG=1"))
                hotplug_event = true;

            i += strlen(event) + 1;
        }

        if (drm_event && hotplug_event) {
            struct timespec ts;
            uint64_t timestamp = 0;
            ret = clock_gettime(CLOCK_MONOTONIC, &ts);
            if (!ret) {
                timestamp = ts.tv_sec * 1000 * 1000 * 1000 + ts.tv_nsec;
            }
            mHotplugHandler->handleEvent(timestamp);
        }
    }
}

void DrmEventThread::threadLoop()
{
    if (ueventInit() != 0) {
        DLOGE("uevent socket init failed !");
        return;
    }

    while (!mTerminate) {
        fd_set fds;
        int nfds = mUeventFd.get() + 1;

        FD_ZERO(&fds);
        FD_SET(mUeventFd.get(), &fds);
        if (mPipeFds[0] >= 0) {
            FD_SET(mPipeFds[0], &fds);
            nfds = std::max(nfds, mPipeFds[0] + 1);
        }

        struct timeval timeout = {.tv_sec = 3, .tv_usec = 0};
        int ret = select(nfds, &fds, nullptr, nullptr, &timeout);
        if (ret == -1) {
            DLOGW("DrmEventThread select error !");
            continue;
        } else if (ret == 0) {
            // select timeout
            continue;
        }

        if (FD_ISSET(mUeventFd.get(), &fds))
            ueventHandler();
    }
}

}  // namespace android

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

#ifndef SUNXI_DRM_EVENT_THREAD_H_
#define SUNXI_DRM_EVENT_THREAD_H_

#include <android-base/unique_fd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <memory>
#include <thread>

namespace sunxi {

class DrmClient;

class DrmEventHandler {
public:
    DrmEventHandler() {}
    virtual ~DrmEventHandler() {}
    virtual void handleEvent(uint64_t timestamp_us) = 0;
};

class DrmEventThread {
public:
    DrmEventThread(DrmClient& client);
    virtual ~DrmEventThread() {}

    void init();
    void stop();
    void registerHotplugHandler(DrmEventHandler* handler);

private:
    int ueventInit();
    void ueventHandler();
    void threadLoop();

    std::thread mThread;
    bool mTerminate{false};
    android::base::unique_fd mUeventFd;
    DrmClient& mDrmClient;
    DrmEventHandler* mHotplugHandler;

    // use pipe to terminate sleep thread
    int mPipeFds[2];
};

} // namespace sunxi

#endif

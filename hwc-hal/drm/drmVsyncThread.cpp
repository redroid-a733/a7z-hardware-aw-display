/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <string.h>
#include <unistd.h>

#include "Debug.h"
#include "drmClient.h"
#include "drmVsyncThread.h"

namespace sunxi {

static std::shared_ptr<drmVsyncThread> drm_vsync_ = nullptr;

/* static */
std::shared_ptr<drmVsyncThread>& drmVsyncThread::get(DrmClient& master)
{
    if (!drm_vsync_)
        drm_vsync_.reset(new drmVsyncThread(master));

    return drm_vsync_;
}

void drmVsyncThread::destroy()
{
    if (drm_vsync_) {
        drm_vsync_->stop();
        drm_vsync_ = nullptr;
    }
}

drmVsyncThread::drmVsyncThread(DrmClient& master)
    : mMaster(master)
{
    std::unique_lock<std::mutex> lock(mMutex);
    mFd = dup(mMaster.fd().get());
    mThread = std::thread(&drmVsyncThread::pollThreadLoop, this);
    pthread_setname_np(mThread.native_handle(), "VsyncThread");
}

drmVsyncThread::~drmVsyncThread()
{
    DLOGI("DRM VsyncThread destruct ...");
    close(mFd);
}

void drmVsyncThread::addEventHandler(DisplayToken token, EventHandler* handler)
{
    DLOGI_IF(kTagVSync, "add event handler(%p)", handler);
    std::unique_lock<std::mutex> lock(mMutex);
    mEventData.emplace(EventData{token, true, handler});
    mCondition.notify_all();
}

void drmVsyncThread::removeEventHandler(DisplayToken token)
{
    std::unique_lock<std::mutex> lock(mMutex);
    if (mEventData) {
        if (mEventData->token == token) {
            DLOGI_IF(kTagVSync, "remove event handler(%p)", mEventData->eventHandler);
            mEventData.reset();
        }
    }
}

void drmVsyncThread::setVsyncEnabled(DisplayToken token, bool enabled)
{
    std::unique_lock<std::mutex> lock(mMutex);

    if (mEventData && mEventData->token == token) {
        mEventData->enabled = enabled;
        mCondition.notify_all();
    }
}

void drmVsyncThread::handleVsyncEvent(int64_t timestamp)
{
    DisplayToken token = nullptr;
    EventHandler* eventHandler = nullptr;
    {
        std::unique_lock<std::mutex> lock(mMutex);
        if (mEventData && mEventData->enabled) {
            const EventData& eventdata = *mEventData;
            token = eventdata.token;
            eventHandler = eventdata.eventHandler;
        }
    }

    DLOGI_IF(kTagVSync, "timestamp %lld", timestamp);

    // call back to DrmDisplay without mMutex locked !!!
    if (eventHandler)
        eventHandler->onVsync(token, timestamp);
}

static int __request_vblank(int fd)
{
    drmVBlank vbl;
    vbl.request.type = (drmVBlankSeqType)(DRM_VBLANK_RELATIVE | DRM_VBLANK_EVENT);
    vbl.request.sequence = 1;
    vbl.request.signal = 0;

    return drmWaitVBlank(fd, &vbl);
}

static void vblank_handler(
        int fd, unsigned int frame, unsigned int sec, unsigned int usec, void* /*data*/)
{
    constexpr int64_t kOneSecondNs = 1LL * 1000 * 1000 * 1000;

    int64_t timestamp = (int64_t)sec * kOneSecondNs + (int64_t)usec * 1000;
    DLOGD_IF(kTagVSync, "vblank event: seqp=%d ts=%" PRId64, frame, timestamp);
    drm_vsync_->handleVsyncEvent(timestamp);
}

void drmVsyncThread::pollThreadLoop()
{
    DLOGI("DRM VsyncThread start ...");

    /* Set up vsync event handler context */
    drmEventContext evctx;
    memset(&evctx, 0, sizeof evctx);
    evctx.version = DRM_EVENT_CONTEXT_VERSION;
    evctx.vblank_handler = vblank_handler;
    evctx.page_flip_handler = NULL;

    while (!mTerminate) {
        { // scope of the mMutex
            std::unique_lock<std::mutex> lock(mMutex);
            if (!mEventData.has_value() || !mEventData->enabled) {
                mCondition.wait(lock);
            }
        }

        // request a vblank event befor poll !!!
        int reqerr = __request_vblank(mFd);
        if (reqerr != 0) {
            DLOGE_IF(kTagVSync, "drmWaitVBlank (relative, event) failed ret: %i, %s", reqerr,
                    strerror(errno));
        }

        struct timeval timeout = {.tv_sec = 0, .tv_usec = 50*1000};
        fd_set fds;

        FD_ZERO(&fds);
        FD_SET(mFd, &fds);
        int ret = select(mFd + 1, &fds, NULL, NULL, &timeout);

        if (ret <= 0) {
            if (errno != EINTR && ret != 0)
                DLOGW("select timed out or error (ret %d, %s)", ret, strerror(errno));
            continue;
        } else if (FD_ISSET(mFd, &fds)) {
            ret = drmHandleEvent(mFd, &evctx);
            if (ret != 0) {
                DLOGW("drmHandleEvent failed: %i, %s", ret, strerror(errno));
            }
        }
    }

    DLOGI("DRM VsyncThread stop ...");
}

void drmVsyncThread::stop()
{
    {
        std::unique_lock<std::mutex> lock(mMutex);
        mTerminate = true;
        mCondition.notify_all();
    }
    mThread.join();
}

} // namespace suxni


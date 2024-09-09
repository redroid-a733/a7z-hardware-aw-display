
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

#ifndef _SUNXI_DRM_VSYNC_THREAD_H_
#define _SUNXI_DRM_VSYNC_THREAD_H_

#include <mutex>
#include <optional>
#include <thread>

namespace sunxi {

class DrmClient;
typedef void* DisplayToken;

// singleton vsync event listener for all display
class drmVsyncThread {
public:
    static std::shared_ptr<drmVsyncThread>& get(DrmClient& master);
    static void destroy(); // just for unitest
   ~drmVsyncThread();

    class EventHandler {
    public:
        virtual ~EventHandler() = default;
        virtual void onVsync(DisplayToken token, int64_t timestamp) = 0;
    };

    void addEventHandler(DisplayToken token, EventHandler* handler);
    void removeEventHandler(DisplayToken token);
    void setVsyncEnabled(DisplayToken token, bool enabled);
    void handleVsyncEvent(int64_t timestamp);

private:
    drmVsyncThread(DrmClient& master);
    void threadLoop();
    void pollThreadLoop();
    void parseEvent(const char *evdata, int length);
    void stop();

    struct EventData {
        DisplayToken token;
        bool enabled;
        EventHandler* eventHandler;
    };

    DrmClient& mMaster;
    int mFd;
    std::optional<EventData> mEventData;
    std::mutex mMutex;
    std::condition_variable mCondition;
    std::thread mThread;
    bool mTerminate{false};
};

} // namespace sunxi

#endif

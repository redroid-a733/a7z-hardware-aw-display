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

#pragma once

#include <android/log.h>
#include <log/event_tag_map.h>
#include <log/log_read.h>
#include <log/logprint.h>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>

namespace android {

class MiniLogcat {
public:
    MiniLogcat() = default;

    int start(const std::string& outfile, const std::vector<std::string>& tags);
    int end();

private:
    int threadLoop(const std::string& outfile, const std::vector<std::string>& tags);
    void ProcessBuffer(struct log_msg* buf);
    void PrintDividers(log_id_t log_id, bool print_dividers);

    std::unique_ptr<AndroidLogFormat, decltype(&android_log_format_free)> logformat_{
        android_log_format_new(), &android_log_format_free};

    std::unique_ptr<EventTagMap, decltype(&android_closeEventTagMap)> event_tag_map_{
        nullptr, &android_closeEventTagMap};

    log_id_t last_printed_id_ = LOG_ID_MAX;
    bool printed_start_[LOG_ID_MAX] = {};
    FILE* output_file_ = stdout;

    std::atomic<bool> mDumpStop{false};
    std::thread mThread;

};

} // namespace android

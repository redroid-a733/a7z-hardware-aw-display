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

#include "minlogcat.h"

#include <error.h>
#include <fcntl.h>
#include <linux/f2fs.h>
#include <log/logprint.h>
#include <private/android_logger.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <iostream>

using namespace android;

static constexpr int mode = 0/*ANDROID_LOG_NONBLOCK*/;
static constexpr unsigned id_mask =
        (1 << LOG_ID_MAIN) | (1 << LOG_ID_SYSTEM) | (1 << LOG_ID_CRASH) /* | (1 << LOG_ID_KERNEL) */;

/*
static void pinLogFile(int fd, size_t sizeKB)
{
    // Ignore errors.
    uint32_t set = 1;
    ioctl(fd, F2FS_IOC_SET_PIN_FILE, &set);
    fallocate(fd, FALLOC_FL_KEEP_SIZE, 0, (sizeKB << 10));
}

static void unpinLogFile(const char* pathname)
{
    int fd = open(pathname, O_WRONLY | O_CLOEXEC);
    if (fd != -1) {
        // Ignore errors.
        uint32_t set = 0;
        ioctl(fd, F2FS_IOC_SET_PIN_FILE, &set);
        close(fd);
    }
}
*/

static FILE* openLogFile(const char* path, size_t /*sizeKB*/)
{
    int fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, S_IRUSR | S_IWUSR | S_IRGRP);
    if (fd == -1) {
        error(EXIT_FAILURE, errno, "couldn't open output file '%s'", path);
    }
    chmod(path, 0660);
    // cause fwrite error on android15 ...
    // pinLogFile(fd, sizeKB);
    return fdopen(fd, "w");
}

int MiniLogcat::threadLoop(const std::string& outfile, const std::vector<std::string>& tags)
{
    // if we have tags, default to all silent first
    if (!tags.empty()) {
        android_log_addFilterRule(logformat_.get(), "*:s");
        for (const auto& tag : tags) {
            android_log_addFilterString(logformat_.get(), tag.c_str());
        }
    }

    android_log_setPrintFormat(logformat_.get(), android_log_formatFromString("time"));
    android_log_setPrintFormat(logformat_.get(), android_log_formatFromString("threadtime"));
    android_log_setPrintFormat(logformat_.get(), android_log_formatFromString("uid"));

    std::unique_ptr<logger_list, decltype(&android_logger_list_free)> logger_list{nullptr, &android_logger_list_free};
    logger_list.reset(android_logger_list_alloc(mode, 0, 0));

    for (int i = LOG_ID_MIN; i < LOG_ID_MAX; ++i) {
        if (!(id_mask & (1 << i)))
            continue;
        const char* buffer_name = android_log_id_to_name(static_cast<log_id_t>(i));

        auto logger = android_logger_open(logger_list.get(), static_cast<log_id_t>(i));
        if (logger == nullptr) {
            std::cerr << "android_logger_open() failed: " << buffer_name << std::endl;
            continue;
        }
    }

    output_file_ = openLogFile(outfile.c_str(), 0);

    while (!mDumpStop.load()) {
        struct log_msg log_msg;
        int ret = android_logger_list_read(logger_list.get(), &log_msg);
        if (!ret) {
            error(EXIT_FAILURE, 0, "Unexpected EOF!");
        }

        if (ret < 0) {
            if (ret == -EAGAIN)
                break;

            if (ret == -EIO)
                error(EXIT_FAILURE, 0, "Unexpected EOF!");

            if (ret == -EINVAL)
                error(EXIT_FAILURE, 0, "Unexpected length.");

            error(EXIT_FAILURE, errno, "Logcat read failure");
        }

        if (log_msg.id() > LOG_ID_MAX) {
            error(EXIT_FAILURE, 0, "Unexpected log id (%d) over LOG_ID_MAX (%d).", log_msg.id(), LOG_ID_MAX);
        }

        ProcessBuffer(&log_msg);
    }

    fclose(output_file_);

    return 0;
}

int MiniLogcat::start(const std::string& outfile, const std::vector<std::string>& tags)
{
    mThread = std::thread([=, output{outfile}, filter{tags}]() {
        threadLoop(output, filter);
    });

    return 0;
}

void MiniLogcat::ProcessBuffer(struct log_msg* buf)
{
    AndroidLogEntry entry;

    bool is_binary = buf->id() == LOG_ID_EVENTS || buf->id() == LOG_ID_STATS || buf->id() == LOG_ID_SECURITY;
    int err;

    if (is_binary) {
        if (!event_tag_map_) {
            event_tag_map_.reset(android_openEventTagMap(nullptr));
        }
        // This causes entry to point to binaryMsgBuf!
        char binaryMsgBuf[1024] __attribute__((__uninitialized__));
        err = android_log_processBinaryLogBuffer(&buf->entry, &entry, event_tag_map_.get(), binaryMsgBuf,
                                                 sizeof(binaryMsgBuf));
    } else {
        err = android_log_processLogBuffer(&buf->entry, &entry);
    }

    if (err < 0)
        return;

    if (android_log_shouldPrintLine(logformat_.get(), std::string(entry.tag, entry.tagLen).c_str(), entry.priority)) {
        PrintDividers(buf->id(), true);
        android_log_printLogLine(logformat_.get(), output_file_, &entry);
    }
}

void MiniLogcat::PrintDividers(log_id_t log_id, bool print_dividers)
{
    if (log_id == last_printed_id_) {
        return;
    }
    if (!printed_start_[log_id] || print_dividers) {
        if (fprintf(output_file_, "--------- %s %s\n", printed_start_[log_id] ? "switch to" : "beginning of",
                    android_log_id_to_name(log_id)) < 0) {
            error(EXIT_FAILURE, errno, "Output error");
        }
    }
    last_printed_id_ = log_id;
    printed_start_[log_id] = true;
}

int MiniLogcat::end()
{
    mDumpStop.store(true);
    ALOGD("--- displog exit! ---");
    mThread.join();
    return 0;
}


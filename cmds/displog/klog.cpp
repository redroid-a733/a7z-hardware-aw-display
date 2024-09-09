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

#include "klog.h"
#include <android-base/file.h>
#include <android-base/unique_fd.h>
#include <algorithm>
#include <iostream>

using ::android::base::unique_fd;
using ::android::base::WriteFully;

namespace android {

Klog::Klog() = default;

static constexpr int BUF_SIZE = 1024;
#define KMSG_PATH "/dev/kmsg"

int Klog::start(std::string& outfile, bool nonblock)
{
    unique_fd fd(TEMP_FAILURE_RETRY(open(KMSG_PATH, O_RDONLY | (nonblock ? O_NONBLOCK : 0))));
    if (fd == -1) {
        std::cerr << "open failed: " << KMSG_PATH << std::endl;
        return -EINVAL;
    }

    unique_fd outfd(TEMP_FAILURE_RETRY(
                open(outfile.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC | O_CLOEXEC, 0600)));
    if (outfd == -1) {
        std::cerr << "open failed: " << outfile.c_str() << std::endl;
        return -EINVAL;
    }

    mThread = std::thread([=, kmsgfd{std::move(fd)}, out{std::move(outfd)}]() {
        while (!mDumpStop.load()) {
            char msgbuf[BUF_SIZE];
            ssize_t len = read(kmsgfd, msgbuf, BUF_SIZE);
            if (len == -1 && errno == EPIPE) {
                continue;
            } else if (len == -1 && errno == EINVAL) {
                std::cerr << "read kmsg error!" << std::endl;
                break;
            } else if (len == 0) {
                break;
            } else if (len < 0) {
                if (errno == EAGAIN)
                    continue;
                std::cerr << "read kmsg error: " << strerror(errno) << std::endl;
                break;
            }

            if (!WriteFully(out, msgbuf, len)) {
                std::cerr << "Failed to write kmsg log: " << strerror(errno) << std::endl;
                break;
            }
        }
    });

    return 0;
}

int Klog::end()
{
    mDumpStop.store(true);
    mThread.join();
    return 0;
}

}

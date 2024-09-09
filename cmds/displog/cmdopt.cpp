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

#include "cmdopt.h"

#include <iostream>
#include <memory>

#include <android-base/file.h>
#include <android-base/logging.h>
#include <android-base/parseint.h>
#include <android-base/strings.h>
#include <android-base/unique_fd.h>

using namespace android;
using ::android::base::unique_fd;
using ::android::base::WriteFully;

/* static */
int Cmdopt::runCmdToFile(const std::string& cmd, const std::string& file)
{
    unique_fd outfd(
            TEMP_FAILURE_RETRY(open(file.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC | O_CLOEXEC, 0600)));
    if (outfd == -1) {
        std::cerr << "open failed: " << file.c_str() << std::endl;
        return -EINVAL;
    }

    std::unique_ptr<FILE, decltype(&pclose)> fp(popen(cmd.c_str(), "re"), pclose);
    if (!fp) {
        std::cerr << "failed to run `" << cmd << "`." << std::endl;
        return -EINVAL;
    }

    char buf[BUFSIZ] __attribute__((__uninitialized__));
    ssize_t n;
    while ((n = TEMP_FAILURE_RETRY(read(fileno(fp.get()), &buf[0], sizeof(buf)))) > 0) {
        if (!WriteFully(outfd, buf, n)) {
            std::cerr << "Failed to write log: " << file << ", " << strerror(errno) << std::endl;
            break;
        }
    }

    return (n == 0) ? 0 : -1;
}

/* static */
int Cmdopt::runCmd(const std::string& cmd, std::string& out)
{
    std::unique_ptr<FILE, decltype(&pclose)> fp(popen(cmd.c_str(), "re"), pclose);
    if (!fp) {
        std::cerr << "failed to run `" << cmd << "`." << std::endl;
        return -EINVAL;
    }

    char buf[BUFSIZ] __attribute__((__uninitialized__));
    ssize_t n;
    while ((n = TEMP_FAILURE_RETRY(read(fileno(fp.get()), &buf[0], sizeof(buf)))) > 0) {
        out.append(buf, n);
    }

    return (n == 0) ? 0 : -1;
}

/* static */
std::optional<uint32_t> Cmdopt::getPid(const char* process)
{
    std::string cmd{"pidof "};
    cmd += process;

    std::unique_ptr<FILE, decltype(&pclose)> fp(popen(cmd.c_str(), "re"), pclose);
    std::string content;
    if (!fp || !android::base::ReadFdToString(fileno(fp.get()), &content)) {
        std::cerr << "failed to run: " << cmd << std::endl;
        return std::nullopt;
    }

    std::vector<std::string> strs = android::base::Split(content, "\n");
    if (strs.size() >= 1) {
        uint32_t pid;
        if (!android::base::ParseUint(strs[0].c_str(), &pid)) {
            std::cerr << "failed parse: " << cmd << std::endl;
            std::cerr << "failed parse: " << content << std::endl;
            return std::nullopt;
        }
        return pid;
    }
    return std::nullopt;
}


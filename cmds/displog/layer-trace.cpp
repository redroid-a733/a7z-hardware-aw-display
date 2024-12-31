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

#include <android-base/file.h>
#include <android-base/unique_fd.h>
#include <stdlib.h>
#include <iostream>

#include "cmdopt.h"
#include "layer-trace.h"
#include "logger.h"
#include "util.h"

namespace android {

#define SF_LAYER_TRACE_FILE "/data/misc/wmtrace/dumpsys.txt"
#define SF_LAYER_TRACE_CMD  "dumpsys SurfaceFlinger --file"
#define DISP2_SYS_INFO      "/sys/class/disp/disp/attr/sys"
#define DRM_STATE_INFO      "/sys/kernel/debug/dri/0/state"

LayerTrace::LayerTrace(const std::string& dir)
    : mOutputDirectory(dir)
{
    mDumpPath = FileExists(DRM_STATE_INFO) ? DRM_STATE_INFO : DISP2_SYS_INFO;
}

void LayerTrace::begin()
{
    // surfaceflinger continues dump begin
    std::string out;
    int ret = Cmdopt::runCmd(SF_LAYER_TRACE_CMD, out);
    if (ret < 0)
        std::cerr << "failed to enable SurfaceFlinger layer trace" << std::endl;

    // disp2 sysinfo read thread
    mThread = std::thread([&]() {
        std::string filename = mOutputDirectory + "/disp-state-dump.txt";
        base::unique_fd fd(TEMP_FAILURE_RETRY(
                open(filename.c_str(), O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC | O_CLOEXEC, 0644)));
        if (fd < 0) {
            std::cerr << "failed to enable open: " << filename << std::endl;
            return;
        }

        while (!mTraceStop.load()) {
            usleep(1000 * 500);
            auto contents = ReadFile(mDumpPath);
            if (!contents.ok()) {
                std::cerr << "Could not read input file: " << mDumpPath << ", " << contents.error()
                          << std::endl;
                continue;
            }

            const std::string& str = *contents;
            if (!WriteFully(fd, str.c_str(), str.length())) {
                std::cerr << "Failed to write disp2 sysinfo: " << strerror(errno) << std::endl;
            }

            const char* bar = "--------------------------------------------------------------\n";
            WriteFully(fd, bar, strlen(bar));
        }
    });
}

void LayerTrace::end()
{
    // surfaceflinger continues dump end
    std::string out;
    int ret = Cmdopt::runCmd(SF_LAYER_TRACE_CMD, out);
    if (ret < 0)
        std::cerr << "failed to disable SurfaceFlinger layer trace" << std::endl;

    // rename file
    if (FileExists(SF_LAYER_TRACE_FILE) == true) {
        std::string filename = mOutputDirectory + "/sf-dumpsys-file.txt";
        if (rename(SF_LAYER_TRACE_FILE, filename.c_str()) != 0)
            std::cerr << "rename error: '" << filename << "' !" << std::endl;
    }

    mTraceStop.store(true);
    mThread.join();
}

}

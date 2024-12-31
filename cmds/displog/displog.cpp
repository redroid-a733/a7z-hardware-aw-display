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

#include <fcntl.h>
#include <private/android_filesystem_config.h>
#include <unistd.h>
#include <iostream>
#include <string>
#include "client_cmd.h"
#include "cmdopt.h"
#include "hdmi-logger.h"
#include "ipc.h"
#include "klog.h"
#include "layer-trace.h"
#include "minlogcat.h"
#include "util.h"

#include <android-base/stringprintf.h>
#include <binder/IServiceManager.h>

using android::base::StringPrintf;
using namespace android;

std::unique_ptr<sunxi::Ipc> ipc__ = nullptr;
static bool run_as_daemon__{false};
static bool should_stop__{false};

static void parseOptions(int argc, char** argv);

static void forkAsDaemon()
{
    pid_t pid = fork();

    if (pid < 0) {
        std::cerr << "fork() error: " << strerror(errno) << std::endl;
        exit(1);
    }

    if (pid > 0) exit(0); // parent exit!

    if (setsid() < 0) {
        std::cerr << "setsid() error: " << strerror(errno) << std::endl;
        exit(1);
    }

    int log = open("/data/local/tmp/.displog.txt", O_WRONLY | O_CREAT | O_NOFOLLOW | O_TRUNC | O_CLOEXEC, 0600);
    if (log < 0) {
        std::cerr << "open log file error: " << strerror(errno) << std::endl;
        exit(1);
    }

    dup2(log, STDOUT_FILENO);
    dup2(log, STDERR_FILENO);
}

static void dumpBasicInfo(const std::string& outdir) {
    static const struct BasicInfoData {
        const char* name;
        const char* path;
    } BasicInfoDatas__[] = {
            {"disp2sys", "/sys/class/disp/disp/attr/sys"},
            {"drm-display", "/sys/kernel/debug/dri/0/state"},
            {"dmabufinfo", "/sys/kernel/debug/dma_buf/bufinfo"},
            {"clk_summary", "/sys/kernel/debug/clk/clk_summary"},
            {"mapunmap", "/proc/sunxi-drm/debug"},
            {nullptr, nullptr}, // End of arrary, please do not delete this line.
    };

    for (size_t i = 0; BasicInfoDatas__[i].name != nullptr; i++) {
        if (!FileExists(BasicInfoDatas__[i].path)) {
            continue;;
        }
        auto contents = ReadFile(BasicInfoDatas__[i].path);
        if (!contents.ok()) {
            std::cerr << "Could not read input file: " << BasicInfoDatas__[i].path << ", " << contents.error()
                      << std::endl;
            continue;
        }
        std::string outfile = outdir + "/" + BasicInfoDatas__[i].name + ".txt";
        if (auto result = WriteFile(outfile, *contents); !result.ok()) {
            std::cerr << "Could not write to output file: " << outfile << ", " << result.error() << std::endl;
            continue;
        }
    }
}

static void dumpsys(const std::string& outdir)
{
    static const struct DumpsysData {
        const char* service;
        const char* cmd;
        const char* filename;
    } DumpsysDatas__[] = {
            {"SurfaceFlinger", "dumpsys -t 3 SurfaceFlinger", "/sf.dumpsys"},
            {"display",        "dumpsys -t 3 display", "/display.dumpsys"},
            {"window",         "dumpsys -t 3 window", "/window.dumpsys"},
            {"hdmi_control",   "dumpsys -t 3 hdmi_control", "/hdmi_control.dumpsys"},
            {nullptr, nullptr, nullptr}, // End of arrary, please do not delete this line.
    };

    sp<IServiceManager> sm = defaultServiceManager();

    if (sm == nullptr) {
        std::cerr << "displog: Unable to get default service manager!" << std::endl;
        return;
    }

    for (size_t i = 0; DumpsysDatas__[i].cmd != nullptr; i++) {
        sp<IBinder> service = sm->checkService(String16{DumpsysDatas__[i].service});
        if (service == nullptr) {
            std::cerr << "displog: can't find service '" << DumpsysDatas__[i].service << "'" << std::endl;
            continue;
        }

        std::string filepath = outdir + DumpsysDatas__[i].filename;
        Cmdopt::runCmdToFile(DumpsysDatas__[i].cmd, filepath);
    }
}

static void dumpCallstack(const std::string& outdir)
{
    static const struct DumpStackData {
        const char* process;
        const char* filename;
        const char* filename_maps;
    } DumpStackDatas__[] = {
            {"surfaceflinger", "/sf.backtrace", "/sf.maps"},
            {"android.hardware.graphics.composer-service.sunxi", "/hwc.backtrace", "/hwc.maps"},
            {nullptr, nullptr, nullptr}, // End of arrary, please do not delete this line.
    };

    for (size_t i = 0; DumpStackDatas__[i].process!= nullptr; i++) {
        auto pid = Cmdopt::getPid(DumpStackDatas__[i].process);
        if (!pid) {
            std::cerr << "Can't find process: " << DumpStackDatas__[i].process << std::endl;
            continue;
        }
        // save backtrace of every process
        std::string cmd = std::string("debuggerd -b ") + std::to_string(*pid);
        std::string filepath = outdir + DumpStackDatas__[i].filename;
        Cmdopt::runCmdToFile(cmd, filepath);

        // save address maps for every process
        std::string catmaps = StringPrintf("cat /proc/%d/maps", *pid);
        std::string maps_filepath = outdir + DumpStackDatas__[i].filename_maps;
        Cmdopt::runCmdToFile(catmaps, maps_filepath);
    }
}

static int handleClientRequest(uint32_t cmd, uint32_t data)
{
    int ret = 0;
    switch (cmd) {
        case DISPLOG_CMD_STOP:
            should_stop__ = true;
            break;
        default:
            std::cout << "unknow client request: CMD " << cmd << " DAT " << data << std::endl;
            break;
    }
    return ret;
}

static void captureStop()
{
    std::unique_ptr<sunxi::Ipc> ipc = sunxi::Ipc::client();
    uint32_t ack;
    sunxi::payload userdat;
    int ret = ipc->call(DISPLOG_CMD_STOP, 0, &ack, &userdat);
    std::cout << "displog: stop request --> " << (ret == 0 ? "success" : "failed") << std::endl;
    std::cout << "displog: " << (char*)userdat.data << std::endl;
}

static void screencap(const std::string& dir)
{
    // screencap by GPU
    std::string filename = dir + "/screencap.png";
    std::string cmd = std::string("screencap -p ") + filename;
    std::string ret;

    Cmdopt::runCmd(cmd, ret);

    // display content from hardware writeback
    filename = dir + "/writeback.png";
    cmd = std::string("hwcdebug --capture ") + filename;

    Cmdopt::runCmd(cmd, ret);
}

int main (int argc, char **argv)
{
    parseOptions(argc, argv);

    sunxi::payload response;

    if (run_as_daemon__) {
        forkAsDaemon();

        ipc__ = sunxi::Ipc::server();
        if (ipc__) {
            ipc__->registerDataCallback([&](uint32_t cmd, uint32_t data, sunxi::payload* out) {
                    std::cout << "client request: CMD " << cmd << " DAT " << data << std::endl;
                    out->size = response.size;
                    memcpy(out->data, response.data, out->size);
                    return handleClientRequest(cmd, data);
                    });
        }
    }

    std::cout << "displog: capture start..." << std::endl;

    std::string outputdir = "/data/misc/displog-" + GetFormatDateTime();
    if (mkdir_recursive(outputdir, 0755) != true) {
        std::cerr << "Failed to mkdir: " << outputdir << std::endl;
        return -EINVAL;
    }
    snprintf((char*)response.data, sizeof(response.data), "%s", outputdir.c_str());
    response.size = strlen(outputdir.c_str());

    std::string kmsg = outputdir + "/kernel.log";
    Klog klogdump;
    klogdump.start(kmsg);

    std::string alog = outputdir + "/logcat.log";
    MiniLogcat minilogcat;
    std::vector<std::string> filter{};
    minilogcat.start(alog, filter);

    // submodule logging begin
    HdmiLogger hdmilog(outputdir);
    hdmilog.begin();

    LayerTrace ltrace(outputdir);
    ltrace.begin();

    dumpsys(outputdir);
    dumpCallstack(outputdir);
    dumpBasicInfo(outputdir);

    int loop = 0;
    while (!should_stop__) {
        if (!run_as_daemon__ && loop > 30) {
            /*
             * if we are not in daemod mode, record 3s and exit defaulty.
             */
            break;
        } else if (loop >= 6000) {
            /*
             * record 10min and exit.
             */
            break;
        }
        usleep(1000 * 100); // 100ms
        ++loop;
    }

    klogdump.end();
    minilogcat.end();

    // submodule logging end
    hdmilog.end();
    ltrace.end();

    // capture screen
    screencap(outputdir);

    std::cout << "displog: " << outputdir << std::endl;
    return 0;
}

static void usage(const char *cmd)
{
    fprintf(stderr, "usage: %s [-s|-e]\n", cmd);
    fprintf(stderr,
            "options include:\n"
            "  -s      displog run as a daemon and capture logcat/kmsg in background\n"
            "  -e      stop displog daemon\n"
            "  --help  show this usage\n");
}

static void parseOptions(int argc, char** argv)
{
    if (argc == 2 && 0 == strcmp(argv[1], "--help")) {
        usage(argv[0]);
        exit(0);
    }

    while (1) {
        int c = getopt(argc, argv, "se");
        if (c == EOF)
            break;
        switch (c) {
            case 's':
                run_as_daemon__ = true;
                break;
            case 'e':
                captureStop();
                exit(0);
                break;
            default:
                usage(argv[0]);
                exit(1);
                break;
        }
    }
}

/*
 * Copyright (C) 2018 The Android Open Source Project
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

#include <getopt.h>
#include <stdio.h>
#include <string.h>
#include <android-base/macros.h>

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
#include <aidl/vendor/display/config/IDisplayConfig2.h>
#include <android/binder_manager.h>
using AidlDispConfig = aidl::vendor::display::config::IDisplayConfig2;
#else
#include <vendor/display/config/1.0/IDisplayConfig.h>
using ::vendor::display::config::V1_0::IDisplayConfig;
#endif

extern int captureDisplayOutput(int disp, int port, int w, int h, const char* path);

struct logCategory {
    const char *tag;
    const char *description;
    uint32_t mask;
};

static const struct logCategory kLogCategories[] = {
    { "layer",       "Layer planner debug output",           (1UL <<  1) },
    { "vsync",       "Vsync timestamp print",                (1UL <<  4) },
    { "scale",       "Hardware scaler detect",               (1UL <<  5) },
    { "fps",         "Show primary display refresh rate",    (1UL <<  6) },
    { "rotate",      "Hardware rotator relate information ", (1UL <<  7) },
    { "perf",        "Perf debug message ",                  (1UL <<  8) },
    { "drm",         "DRM/KMS display backend message ",     (1UL <<  9) },
    { "postprocess", "DRM/KMS display backend message ",     (1UL << 10) },
    { "vrr",         "DRM/KMS display backend message ",     (1UL << 12) },
};

static void listSupportedCategories()
{
    for (size_t i = 0; i < arraysize(kLogCategories); i++) {
        printf("  %10s - %s \n", kLogCategories[i].tag, kLogCategories[i].description);
    }
}

static int getLogTagMask(const char* tag)
{
    for (size_t i = 0; i < arraysize(kLogCategories); i++) {
        if (strcmp(tag, kLogCategories[i].tag) == 0) {
            return kLogCategories[i].mask;
        }
    }
    fprintf(stderr, "unknow log tag '%s'\n", tag);
    return 0;
}

// Print the command usage help to stderr.
static void showHelp(const char *cmd)
{
    fprintf(stderr, "usage: %s [options] [categories...]\n", cmd);
    fprintf(stderr, "options include:\n"
                    "  -o      enable hwc log output which indicate by the\n"
                    "          following categories\n"
                    "  -x      disbale all hwc log output\n"
                    "  --list  list the available logging categories\n"
                    "  --perf  tracing display hardware resources usage\n"
                    "  --dump <type> <count> [z]\n"
                    "          request dump buffer raw data into file\n"
                    "          type: 0 - input  buffer\n"
                    "                1 - output buffer\n"
                    "                2 - hardware rotated buffer\n"
                    "                3 - postprocess buffer\n"
                    "          count: total request count\n"
                    "          z : which z order of input buffer will be dump\n"
                    "              (when type == 0 and z == 30, dump the client target)\n"
                    "  --freeze <enable> -s <display>\n"
                    "          freezes the output content of the specified logic display for debugging\n"
                    "  --autoswitch <enable> -s <display>\n"
                    "          enable or disable the specified logic display for auto composition switching when output content freeze\n"
                    "  --strategy <strategy> [-s <display>]\n"
                    "          override HWC composition strategy:\n"
                    "          strategy: 1 - GPU Only\n"
                    "                    2 - Hardware Layer first\n"
                    "                    3 - Top Layer first\n"
                    "  --capture <filename> [-s <display>] [--port <port-number>] [-b <buffer-size>]\n"
                    "          capture the specified logic display output image data\n"
                    "             If the filename has a .png extension, save it as a PNG format;\n"
                    "             otherwise, save it as raw data.\n"
                    "          port-number: 0 - capture before dep data\n"
                    "                       1 - capture after dep data\n"
                    "          buffer-size: wxh (e.g. 1200x2000)\n"
                    "  --inject <event> [-s <display>]\n"
                    "          inject hotplug event for target display\n"
                    "             event: 1 - hotplug in  event\n"
                    "                    0 - hotplug out event\n"
                    "  --help  show this usage\n"
            );
}

/* Command index */
#define CAPTURE_PORT (1)

/* Command line options */
static uint32_t gLogCategories = 0;
static bool gRequestLogTagEnable = false;
static bool gRequestLogTagClear  = false;
static bool gRequestDump = false;
static int dumpArgs[3] = {0};

static bool gRequestFreezeDisplayOutput = false;
static int gFreezeData = 0;
static int gTargetDisplay = 0;

/* autoswitch control */
static bool gRequestAutoswitch = false;
static int gAutoswitchData = 0;

/* user specified hwc composition strategy */
static int gRequestStrategy = -1;

static bool gRequestCapture = false;
static const char* gCaptureOutputPath = nullptr;
static int gCapturePort = 1; /* default capture after dep data */
static int gCaptureSize[2] = {0, 0};

static bool gRequestPerf = false;

/* inject hotplug event request */
static int gInjectEvent = -1;

void parseDumpBufferParam(const char *arg)
{
    static int argIndex = 0;
    int argOut = strtoul(arg, NULL, 0);;

    if (argIndex < 2) {
        dumpArgs[argIndex] = argOut;
        argIndex++;
    /* layer zorder must < 30 and 30 refer to fb target */
    } else if (argOut <= 30) {
        dumpArgs[argIndex] = dumpArgs[argIndex] | 1 << argOut;
    }
}

void printDumpRequest()
{
    printf("dump buffer request: type=%d count=%d layer's zorder=",
            dumpArgs[0], dumpArgs[1]);
    for (int i = 0; i < 32; i++) {
        if (dumpArgs[2] & 1 << i)
            printf("%d ", i);
    }
    printf("\n");
}

int main(int argc, char** argv)
{
    if (argc == 2 && 0 == strcmp(argv[1], "--help")) {
        showHelp(argv[0]);
        exit(0);
    }

    for (;;) {
        int ret;
        int option_index = 0;
        static struct option long_options[] = {
            {"help",   no_argument, nullptr, 'h' },
            {"list",   no_argument, nullptr, 'l' },
            {"dump",   no_argument, nullptr, 'd' },
            {"freeze", required_argument, nullptr, 'f' },
            {"autoswitch", required_argument, nullptr, 'a' },
            {"strategy",   required_argument, nullptr, 't' },
            {"capture",    required_argument, nullptr, 'c' },
            {"port",       required_argument, nullptr, CAPTURE_PORT},
            {"perf",       no_argument, nullptr, 'p' },
            {"inject",     required_argument, nullptr, 'i' },
            {nullptr,            0, nullptr,  0  }
        };

        ret = getopt_long(argc, argv, "o:s:xb:", long_options, &option_index);

        if (ret < 0) {
            for (int i = optind; i < argc; i++) {
                parseDumpBufferParam(argv[i]);
            }
            break;
        }

        switch (ret) {
            case 'o':
                gRequestLogTagEnable = true;
                if (optarg) {
                    gLogCategories |= getLogTagMask(optarg);
                }
                break;
            case 'x':
                gRequestLogTagClear = true;
                break;
            case 'd':
                gRequestDump = true;
                break;
            case 'b':
                if (sscanf(optarg, "%dx%d", &gCaptureSize[0], &gCaptureSize[1]) != 2) {
                    showHelp(argv[0]);
                    exit(1);
                }
                break;
            case 'c':
                gRequestCapture = true;
                gCaptureOutputPath = optarg;
                break;
            case CAPTURE_PORT:
                gCapturePort = strtoul(optarg, NULL, 0);
                break;
            case 's':
                gTargetDisplay = strtoul(optarg, NULL, 0);
                break;
            case 'f':
                gRequestFreezeDisplayOutput = true;
                gFreezeData = strtoul(optarg, NULL, 0);
                break;
            case 'a':
                gRequestAutoswitch = true;
                gAutoswitchData = strtoul(optarg, NULL, 0);
                break;
            case 't':
                gRequestStrategy = strtol(optarg, NULL, 0);
                break;
            case 'p':
                gRequestPerf = true;
                break;
            case 'i':
                gInjectEvent = strtol(optarg, NULL, 0);
                break;
            case 'l':
                listSupportedCategories();
                exit(0);
            case 'h':
            default:
                showHelp(argv[0]);
                exit(0);
        }
    }

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
    std::string instance = std::string(AidlDispConfig::descriptor) + "/default";
    std::shared_ptr<AidlDispConfig> service = AidlDispConfig::fromBinder(
            ndk::SpAIBinder(AServiceManager_waitForService(instance.c_str())));
    if (!service) {
        fprintf(stderr, "can't get AIDL service IDisplayConfig2\n");
        exit(1);
    }

#define SET_DISPLAY_ARGS(_display, _cmd1, _cmd2, _data)                                     \
    {                                                                                       \
        int ret_ = 0;                                                                       \
        const auto status_ = service->setDisplayArgs(_display, _cmd1, _cmd2, _data, &ret_); \
        if (!status_.isOk()) {                                                              \
            fprintf(stderr, "setDisplayArgs failed %s", status_.getDescription().c_str());  \
        }                                                                                   \
    }
#else
    android::sp<IDisplayConfig> service = IDisplayConfig::getService();
    if (service == nullptr) {
        fprintf(stderr, "can't get IDisplayConfig service\n");
        exit(1);
    }

#define SET_DISPLAY_ARGS(_display, _cmd1, _cmd2, _data)         \
    {                                                           \
        service->setDisplayArgs(_display, _cmd1, _cmd2, _data); \
    }
#endif

    if (gRequestLogTagEnable) {
        SET_DISPLAY_ARGS(0, 0x0000DEAD, 0, gLogCategories);
    } else if (gRequestLogTagClear) {
        SET_DISPLAY_ARGS(0, 0x0000DEAD, 0, 0);
    } else if (gRequestDump) {
        printDumpRequest();
        SET_DISPLAY_ARGS(dumpArgs[0], 0x0010DEAD, dumpArgs[1], dumpArgs[2]);
    } else if (gRequestFreezeDisplayOutput) {
        printf("freeze dispaly output: dispaly=%d enable=%d\n", gTargetDisplay, gFreezeData);
        SET_DISPLAY_ARGS(gTargetDisplay, 0x0020DEAD, 0, gFreezeData);
    } else if (gRequestAutoswitch) {
        printf("composition autoswitch: dispaly=%d enable=%d\n", gTargetDisplay, gAutoswitchData);
        SET_DISPLAY_ARGS(gTargetDisplay, 0x0020DEAD, 1, gAutoswitchData);
    } else if (gRequestStrategy >= 0) {
        printf("request composition strategy: dispaly=%d strategy=%d\n", gTargetDisplay, gRequestStrategy);
        SET_DISPLAY_ARGS(gTargetDisplay, 0x0020DEAD, 2, gRequestStrategy);
    } else if (gInjectEvent >= 0) {
        printf("inject hotplug event: dispaly=%d event=%d\n", gTargetDisplay, gInjectEvent);
        SET_DISPLAY_ARGS(gTargetDisplay, 0x0020DEAD, 3, gInjectEvent);
    } else if (gRequestCapture) {
        printf("capture hardware output: dispaly=%d port=%d\n", gTargetDisplay, gCapturePort);
        captureDisplayOutput(gTargetDisplay, gCapturePort, gCaptureSize[0], gCaptureSize[1], gCaptureOutputPath);
    } else if (gRequestPerf) {
        SET_DISPLAY_ARGS(0, 0x0030DEAD, 0, 0);
    }
    return 0;
}


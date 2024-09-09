
#include <getopt.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

#include "options.h"

static struct option opts[] = {
    {"config",  required_argument, 0, 'c'},
    {"test",    required_argument, 0, 't'},
    {"outpt",   required_argument, 0, 'o'},
    {"mode",    required_argument, 0, 'm'},
    {"fps",     required_argument, 0, 'f'},
    {"period",  required_argument, 0, 'p'},
    {"profile", required_argument, 0, 'r'},
};

static void usage(const char* cmd)
{
    printf("Usage: %s [-c cfg] [-t name] [-o size] [-m mode] [-f fps]\n"
            "       -c|--config cfg        specify testcase config file\n"
            "       -t|--test   name       specify testcase name to be run\n"
            "       -o|--output size       output size:\n"
            "                                available values:\n"
            "                                  0: output size from config file\n"
            "                                  1: output size approximate Input buffer size\n"
            "                                  2: output size 320x180\n"
            "                                  3: output size 640x480\n"
            "                                  4: output size 320x240\n"
            "       -m|--mode   testmode   running mode:\n"
            "                                available values:\n"
            "                                  0: AVERAGE_FRAME_TIME\n"
            "                                  1: FIXED_FRAME_RATE\n"
            "                                  2: VERIFY_RENDER_OUTPUT\n"
            "       -f|--fps     fps       specify the fps for FIXED_FRAME_RATE mode\n"
            "       -p|--period  timeout   specify the duration time to be run\n"
            "       -r|--profile fname     specify output profile file name\n",
            cmd);
    exit(1);
}

int parse_options(int argc, char** argv, params_t* p)
{
    p->config   = nullptr;
    p->testCase = "";
    p->mode     = AVERAGE_FRAME_TIME;
    p->fps      = 60;
    p->period   = 0;
    p->profile  = nullptr;
    p->output   = OutputSizeFromConfigFile;

    int c;
    const char* comm = argv[0];

    while (1) {
        c = getopt_long(argc, argv, "c:t:o:m:f:p:r:h", opts, NULL);
        if (c == -1)
            break;

        switch (c) {
            case 'c': p->config   = optarg; break;
            case 't': p->testCase = optarg; break;
            case 'r': p->profile  = optarg; break;
            case 'm': p->mode   = strtoul(optarg, nullptr, 0); break;
            case 'f': p->fps    = strtoul(optarg, nullptr, 0); break;
            case 'p': p->period = strtoul(optarg, nullptr, 0); break;
            case 'o': p->output = strtoul(optarg, nullptr, 0); break;
            case 'h':
            default: usage(comm); exit(1);
        }
    }
    return 0;
}


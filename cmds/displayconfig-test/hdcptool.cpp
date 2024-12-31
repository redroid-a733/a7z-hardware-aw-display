
#include <stdio.h>

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
#include <aidl/vendor/display/config/IDisplayConfig2.h>
#include <android/binder_manager.h>
using AidlDispConfig = aidl::vendor::display::config::IDisplayConfig2;
using ::aidl::vendor::display::config::HdcpAuthorizedStatus;
using ::aidl::vendor::display::config::HdcpLevel;
#else
#include <vendor/display/config/1.0/IDisplayConfig.h>
#include <vendor/display/config/1.0/types.h>
using ::vendor::display::config::V1_0::IDisplayConfig;
using ::vendor::display::config::V1_0::HdcpAuthorizedStatus;
using ::vendor::display::config::V1_0::HdcpLevel;
using android::hardware::hidl_string;
using android::hardware::hidl_vec;
#endif

struct usropt {
    int config;
    int enable;
    int dump;
};

static struct usropt inputopt;

static void usage(char *name)
{
    fprintf(stderr, "Usage: %s [-p] [-h] [-e enable]\n", name);
    fprintf(stderr, "   -p: print hdcp info\n");
    fprintf(stderr, "   -e: enable or disable hdcp: [-e 1] or [-e 0]\n");
}

static void parseOpt(int argc, char **argv)
{
    memset(&inputopt, 0, sizeof(inputopt));

    while (1) {
        int c = getopt(argc, argv, "phe:");
        if (c == EOF)
            break;
        switch (c) {
            case 'p':
                inputopt.dump= 1;
                break;
            case 'e':
                if (optarg) {
                    inputopt.config = 1;
                    inputopt.enable = strtoul(optarg, NULL, 0);
                }
                break;
            case 'h':
            default:
                usage(argv[0]);
                exit(1);
        }
    }

    if (optind != argc) {
        usage(argv[0]);
        exit(1);
    }
}

int main(int argc, char** argv) {
    parseOpt(argc, argv);
#ifdef VENDOR_DISPLAY_CONFIG_AIDL
    std::string instance = std::string(AidlDispConfig::descriptor) + "/default";
    std::shared_ptr<AidlDispConfig> service = AidlDispConfig::fromBinder(
            ndk::SpAIBinder(AServiceManager_waitForService(instance.c_str())));
    if (!service) {
        fprintf(stderr, "can't get AIDL service IDisplayConfig2\n");
    }
    std::shared_ptr<AidlDispConfig> mDisplayConfig = service;
#else
    android::sp<IDisplayConfig> mDisplayConfig = IDisplayConfig::getService();
#endif

    if (inputopt.config) {
#ifdef VENDOR_DISPLAY_CONFIG_AIDL
        int ret;
        mDisplayConfig->configHdcp(inputopt.enable ? true : false, &ret);
#else
        int ret = mDisplayConfig->configHdcp(inputopt.enable ? true : false);
#endif
        printf("%s hdcp return %d\n", inputopt.enable ? "enable" : "disable", ret);
    }

    if (inputopt.dump) {
#ifdef VENDOR_DISPLAY_CONFIG_AIDL
        HdcpAuthorizedStatus status;
        mDisplayConfig->getAuthorizedStatus(&status);
        printf("hdcp authorized status: %s\n",
                ::aidl::vendor::display::config::toString(status).c_str());
#else
        HdcpAuthorizedStatus status = mDisplayConfig->getAuthorizedStatus();
        printf("hdcp authorized status: %s\n",
                ::vendor::display::config::V1_0::toString(status).c_str());
#endif

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
        HdcpLevel level;
        mDisplayConfig->getConnectedHdcpLevel(&level);
        printf("hdcp level: %s\n",
                ::aidl::vendor::display::config::toString(level).c_str());
#else
        HdcpLevel level = mDisplayConfig->getConnectedHdcpLevel();
        printf("hdcp level: %s\n",
                ::vendor::display::config::V1_0::toString(level).c_str());
#endif
    }
    return 0;
}


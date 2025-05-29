
#include <getopt.h>
#include <stdio.h>
#include <string.h>

#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#include "modes.h"

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
#include <aidl/vendor/display/config/IDisplayConfig2.h>
#include <android/binder_manager.h>
using AidlDispConfig = aidl::vendor::display::config::IDisplayConfig2;

using ::aidl::vendor::display::config::Dataspace;
using ::aidl::vendor::display::config::DrmConnectorInfo;
using ::aidl::vendor::display::config::DrmModeInfo;
using ::aidl::vendor::display::config::EnhanceItem;
using ::aidl::vendor::display::config::IDisplayConfig2;
using ::aidl::vendor::display::config::LayerMode;
using ::aidl::vendor::display::config::ScreenMargin;
using ::aidl::vendor::display::config::PixelFormat;
using ::aidl::vendor::display::config::DrmPriorityInfo;

class Client {
public:
    Client() : mRetCode(0) {
        std::string instance = std::string(AidlDispConfig::descriptor) + "/default";
        std::shared_ptr<AidlDispConfig> service = AidlDispConfig::fromBinder(
                ndk::SpAIBinder(AServiceManager_waitForService(instance.c_str())));
        if (!service) {
            fprintf(stderr, "can't get AIDL service IDisplayConfig2\n");
        }
        mDisplayConfig = service;
        mRetCode = 0;
    }

    std::vector<uint32_t> getSupportedModes(int display);
    int getConnectorInfo(int display, DrmConnectorInfo* info);
    std::string backend();
    int setMode(int display, const DrmModeInfo& mode);
    int setEnhanceComponent(int display, EnhanceItem item, int value);
    std::vector<DrmPriorityInfo> getConnectorPriority();
    void setConnectorPriority(std::vector<DrmPriorityInfo> info) { mDisplayConfig->setConnectorPriority(info, &mRetCode); };
    std::string getDynamicLogoName(int32_t display) { std::string tmp; mDisplayConfig->getDynamicLogoName(display, &tmp); return tmp; };
    int setDynamicLogoName(int32_t display, std::string logo) { mDisplayConfig->setDynamicLogoName(display, logo, &mRetCode); return mRetCode; };

    void switchMode(int display, int mode)     { mDisplayConfig->setActiveMode(display, mode, &mRetCode); }
    void set3DLayerMode(int display, int mode) { mDisplayConfig->set3DLayerMode(display, static_cast<LayerMode>(mode), &mRetCode); };
    bool support3D(int display)                       { bool support = false; mDisplayConfig->supported3D(display, &support); return support; }
    Dataspace getDataspaceMode(int display)           { Dataspace ret; mDisplayConfig->getDataspaceMode(display, &ret); return ret; }
    int setDataspaceMode(int display, Dataspace mode) { mRetCode = 0; mDisplayConfig->setDataspaceMode(display, mode, &mRetCode); return mRetCode; }
    int getMaxLuminance(int display)           { mRetCode = 0; mDisplayConfig->getMaxLuminance(display, &mRetCode); return mRetCode; }
    int setMaxLuminance(int display, int maxluminance) { mRetCode = 0; mDisplayConfig->setMaxLuminance(display, maxluminance, &mRetCode); return mRetCode; }
    PixelFormat getPixelFormat(int display)           { PixelFormat format; mDisplayConfig->getPixelFormat(display, &format); return format; }
    int setPixelFormat(int display, PixelFormat f)    { mRetCode = 0; mDisplayConfig->setPixelFormat(display, f, &mRetCode); return mRetCode; }
    int replugin(void)                                { mRetCode = 0; mDisplayConfig->forceRepluginExternalDisplay(&mRetCode); return mRetCode; }
    int setOutputMargin(int display, ScreenMargin margin) { mRetCode = 0; mDisplayConfig->setScreenMargin(display, margin, &mRetCode); return mRetCode; }
    void dump();

private:
    int mRetCode;
    std::shared_ptr<AidlDispConfig> mDisplayConfig;
};

std::vector<uint32_t> Client::getSupportedModes(int display)
{
    // TODO
    (void)display;
    std::vector<uint32_t> outmodes;
    outmodes.clear();
    return outmodes;
}

int Client::getConnectorInfo(int display, DrmConnectorInfo* info)
{
    auto status = mDisplayConfig->getConnectorInfo(display, info);
    if (!status.isOk()) {
        return -1;
    }
    return 0;
}

std::string Client::backend()
{
    std::string out;
    mDisplayConfig->backend(&out);
    return out;
}

int Client::setMode(int display, const DrmModeInfo& mode)
{
    int ret = 0;
    mDisplayConfig->setMode(display, mode, &ret);
    return ret;
}

int Client::setEnhanceComponent(int display, EnhanceItem item, int value)
{
    int ret = 0;
    mDisplayConfig->setEnhanceComponent(display, item, value, &ret);
    return ret;
}

std::vector<DrmPriorityInfo> Client::getConnectorPriority()
{
    std::vector<DrmPriorityInfo> info;
    mDisplayConfig->getConnectorPriority(&info);
    return info;
}

void Client::dump()
{
    std::string info;
    mDisplayConfig->dumpDebugInfo(&info);
    printf("%s\n", info.c_str());
}

#else
#include <vendor/display/config/1.0/IDisplayConfig.h>
#include "vendor/display/config/1.0/types.h"

using android::hardware::hidl_string;
using android::hardware::hidl_vec;
using ::vendor::display::config::V1_0::Dataspace;
using ::vendor::display::config::V1_0::DevicePriority;
using ::vendor::display::config::V1_0::DrmConnectorInfo;
using ::vendor::display::config::V1_0::DrmModeInfo;
using ::vendor::display::config::V1_0::EnhanceItem;
using ::vendor::display::config::V1_0::IDisplayConfig;
using ::vendor::display::config::V1_0::LayerMode;
using ::vendor::display::config::V1_0::PixelFormat;
using ::vendor::display::config::V1_0::ScreenMargin;

class Client {
public:
    Client() : mDisplayConfig(IDisplayConfig::getService()) { }

    std::vector<uint32_t> getSupportedModes(int display);
    int getConnectorInfo(int display, DrmConnectorInfo* info);
    std::string backend();
    int setMode(int display, const DrmModeInfo& mode);
    int setEnhanceComponent(int display, EnhanceItem item, int value);

    void switchMode(int display, int mode)     { mDisplayConfig->setActiveMode(display, mode); }
    void set3DLayerMode(int display, int mode) { mDisplayConfig->set3DLayerMode(display, static_cast<LayerMode>(mode)); };
    bool support3D(int display)                       { return mDisplayConfig->supported3D(display); }
    Dataspace getDataspaceMode(int display)           { return mDisplayConfig->getDataspaceMode(display); }
    int setDataspaceMode(int display, Dataspace mode) { return mDisplayConfig->setDataspaceMode(display, mode); }
    int getMaxLuminance(int display)           { return mDisplayConfig->getMaxLuminance(display); }
    int setMaxLuminance(int display, int maxluminance) { return mDisplayConfig->setMaxLuminance(display, maxluminance); }
    PixelFormat getPixelFormat(int display)           { return mDisplayConfig->getPixelFormat(display); }
    int setPixelFormat(int display, PixelFormat f)    { return mDisplayConfig->setPixelFormat(display, f); }
    int replugin(void)                                { return mDisplayConfig->forceRepluginExternalDisplay(); }
    int setOutputMargin(int display, ScreenMargin margin) { return mDisplayConfig->setScreenMargin(display, margin); }
    int setDevicePriority(DevicePriority priority) { return mDisplayConfig->setDevicePriority(priority); }
    void dump();

    android::sp<IDisplayConfig>& getService() { return mDisplayConfig; }

private:
    android::sp<IDisplayConfig> mDisplayConfig = IDisplayConfig::getService();
};

std::vector<uint32_t> Client::getSupportedModes(int display)
{
    std::vector<uint32_t> outmodes;
    mDisplayConfig->getSupportedModes(display,
        [&](const hidl_vec<uint32_t>& modes) {
            std::vector<uint32_t> v = modes;
            outmodes.clear();
            outmodes.swap(v);
        });
    return outmodes;
}

int Client::getConnectorInfo(int display, DrmConnectorInfo* out)
{
    int ret = 0;
    mDisplayConfig->getConnectorInfo(display, [&](int32_t error, const DrmConnectorInfo& info) {
        ret = error;
        *out = info;
    });
    return ret;
}

std::string Client::backend()
{
    std::string out;
    mDisplayConfig->backend([&](const hidl_string& name) { out = name; });
    return out;
}

int Client::setMode(int display, const DrmModeInfo& mode)
{
    return mDisplayConfig->setMode(display, mode);
}

int Client::setEnhanceComponent(int display, EnhanceItem item, int value)
{
    return mDisplayConfig->setEnhanceComponent(display, item, value);
}

void Client::dump() {
    hidl_string info;
    mDisplayConfig->dumpDebugInfo(
        [&](const hidl_string& debugInfo){
            info = debugInfo;
        });
    printf("%s\n", info.c_str());
}

#endif

struct connectorInfo {
    int type;
    int id;
};

struct usropt {
    int printmodes;
    int dumpinfo;
    int display;
    int setmode;
    int newmode;
    int layermode;
    int replugin;
    Dataspace dataspace;
    int maxLuminance;

    int setpixelformat;
    PixelFormat pixelformat;

    int margin[2];
    int priority[4];

    // colorEnhance
    int brightness;
    int saturation;
    int contrast;
    int hue;
    int temperature;
    int aisr;
    int whitepoint;

    // connector
    int printPriority;
    std::vector<connectorInfo> drmPriorityList;
    int printLogo;
    std::string logo;

    void reset() {
        printmodes = 0;
        dumpinfo = 0;
        display = 0;
        setmode = 0;
        newmode = 0;
        layermode = -1;
        replugin = 0;
        dataspace = Dataspace::DATASPACE_MODE_OTHER;
        maxLuminance = 0;

        setpixelformat = 0;
        pixelformat = PixelFormat::PIXEL_FORMAT_AUTO;

        memset(&margin, 0, sizeof(margin));
        memset(&priority, 0, sizeof(priority));

        // colorEnhance
        brightness = -1;
        saturation = -1;
        contrast = -1;
        hue = -1;
        temperature = -1;
        aisr = -1;
        whitepoint = 0;

        // connector
        printPriority = 0;
        drmPriorityList.clear();
        printLogo = 0;
        logo.clear();
    };
};

static struct usropt inputopt;

static void usage(char *name)
{
    fprintf(stderr, "Usage: %s [-p] [-o device] [-s mode] [-l mode] [-c hdr] [-d] [-h]\n", name);
    fprintf(stderr, "   -p: Print supported hdmi modes\n");
    fprintf(stderr, "   -s: Swith mode\n");
    fprintf(stderr, "   -l: Set 3D output layer mode\n");
    fprintf(stderr, "   -o: Which display\n");
    fprintf(stderr, "   -c: Config dataspace: 'hdr|sdr|auto'\n");
    fprintf(stderr, "   -n: Config maxLuminance: '100|200|300|400|500|1000'\n");
    fprintf(stderr, "   -f: Config pixel format: 'rgb8|yuv444-8|yuv422-10|yuv420-10'\n");
    fprintf(stderr, "   -m: Config output content margin in percentage: 80,90\n");
    fprintf(stderr, "   -P: Rerange device priority for primary/extended display, with effect after reboot: 0,1,2,3\n");
    fprintf(stderr, "   -d: Dump displayd info\n");
    fprintf(stderr, "   -r: Force external display plug-out and plug-in again\n");
    fprintf(stderr, "   -h: Print this message\n");

    fprintf(stderr, "\nColor Enhance:\n");
    fprintf(stderr, "   --brightness  <0~100> : update the display brightness\n");
    fprintf(stderr, "   --saturation  <0~100> : update the display saturation\n");
    fprintf(stderr, "   --contrast    <0~100> : update the display contrast\n");
    fprintf(stderr, "   --temperature <0~100> : update the display color temperature\n");
    fprintf(stderr, "   --aisr        <0/1>   : disable or enable AISR postprocess\n");
    fprintf(stderr, "   --whitepoint  r,g,b   : adjust color gamut whitepoint\n");

    fprintf(stderr, "\nConnector :\n");
    fprintf(stderr, "   --set-priority type,id,type,id... : update priority\n");
    fprintf(stderr, "   --get-priority                    : print priority\n");
    fprintf(stderr, "   --set-logo     name             : set dynamic logo name\n");
    fprintf(stderr, "   --get-logo                      : get dynamic logo name\n");
}

static struct option long_options[] = {
    {"brightness", required_argument, nullptr, 'b'},
    {"saturation", required_argument, nullptr, 'a'},
    {"contrast", required_argument, nullptr, 't'},
    {"hue", required_argument, nullptr, 'u'},
    {"temperature", required_argument, nullptr, 'e'},
    {"aisr", required_argument, nullptr, 'i'},
    {"whitepoint", required_argument, nullptr, 'w'},
    {"set-priority", required_argument, nullptr, 0},
    {"get-priority", no_argument, nullptr, 0},
    {"set-logo", required_argument, nullptr, 0},
    {"get-logo", no_argument, nullptr, 0},
    {nullptr, 0, nullptr, 0}
};

static void parseOpt(int argc, char** argv)
{
    inputopt.reset();
    int c;
    int option_index = 0;

    while (1) {
        c = getopt_long(argc, argv, "pdo:s:l:c:n:f:m:P:hr", long_options, &option_index);
        if (c == EOF)
            break;
        switch (c) {
            case 'p':
                inputopt.printmodes = 1;
                break;
            case 'd':
                inputopt.dumpinfo = 1;
                break;
            case 's':
                if (optarg) {
                    inputopt.newmode = strtoul(optarg, NULL, 0);
                    inputopt.setmode = 1;
                }
                break;
            case 'l':
                if (optarg) {
                    inputopt.layermode = strtoul(optarg, NULL, 0);
                }
                break;

            case 'o':
                if (optarg) {
                    inputopt.display = strtoul(optarg, NULL, 0);
                }
                break;
            case 'c':
                if (optarg) {
                    if (strstr(optarg, "sdr") != nullptr)
                        inputopt.dataspace = Dataspace::DATASPACE_MODE_SDR;
                    else if (strstr(optarg, "hdr") != nullptr)
                        inputopt.dataspace = Dataspace::DATASPACE_MODE_HDR;
                    else if (strstr(optarg, "wcg") != nullptr)
                        inputopt.dataspace = Dataspace::DATASPACE_MODE_WCG;
                    else if (strstr(optarg, "auto") != nullptr)
                        inputopt.dataspace = Dataspace::DATASPACE_MODE_AUTO;
                }
                break;
            case 'n':
                if (optarg) {
                    inputopt.maxLuminance = strtoul(optarg, NULL, 0);
                }
                break;
            case 'f':
                if (optarg) {
                    inputopt.setpixelformat = 1;
                    if (strstr(optarg, "rgb-8") != nullptr)
                        inputopt.pixelformat = PixelFormat::PIXEL_FORMAT_RGB888_8bit;
                    else if (strstr(optarg, "yuv444-8") != nullptr)
                        inputopt.pixelformat = PixelFormat::PIXEL_FORMAT_YUV444_8bit;
                    else if (strstr(optarg, "yuv422-10") != nullptr)
                        inputopt.pixelformat = PixelFormat::PIXEL_FORMAT_YUV422_12bit;
                    else if (strstr(optarg, "yuv420-10") != nullptr)
                        inputopt.pixelformat = PixelFormat::PIXEL_FORMAT_YUV420_10bit;
                    else
                        inputopt.setpixelformat = 0;
                }
                break;
            case 'r':
                inputopt.replugin = 1;
                break;
            case 'm':
                if (optarg) {
                    if (sscanf(optarg, "%d,%d", &inputopt.margin[0], &inputopt.margin[1]) != 2) {
                        usage(argv[0]);
                        exit(1);
                    }
                }
                break;
            case 'P':
                if (optarg) {
                    if (sscanf(optarg, "%d,%d,%d,%d", &inputopt.priority[0], &inputopt.priority[1],
							   &inputopt.priority[2], &inputopt.priority[3]) != 4) {
                        usage(argv[0]);
                        exit(1);
                    }
                }
                break;
            case 'w':
                if (optarg) {
                    int r,g,b;
                    if (sscanf(optarg, "%d,%d,%d", &r, &g, &b) != 3) {
                        usage(argv[0]);
                        exit(1);
                    }
                    inputopt.whitepoint = 0xff000000 | (b << 16) | (g << 8) | r;
                }
                break;
            case 'b':
                inputopt.brightness = strtoul(optarg, NULL, 0);
                break;
            case 'a':
                inputopt.saturation = strtoul(optarg, NULL, 0);
                break;
            case 't':
                inputopt.contrast = strtoul(optarg, NULL, 0);
                break;
            case 'u':
                inputopt.hue = strtoul(optarg, NULL, 0);
                break;
            case 'e':
                inputopt.temperature = strtoul(optarg, NULL, 0);
                break;
            case 'i':
                inputopt.aisr = strtoul(optarg, NULL, 0);
                break;
            case 0:
                if (!strcmp(long_options[option_index].name, "set-priority")) {
                    if (optarg) {
                        char *token;
                        char *rest = optarg;
                        int type, id;

                        while ((token = strtok_r(rest, ",", &rest)) != NULL) {
                            type = strtol(token, NULL, 10);

                            if ((token = strtok_r(rest, ",", &rest)) != NULL) {
                                id = strtol(token, NULL, 10);
                            } else {
                                usage(argv[0]);
                                exit(1);
                            }

                            /* connectorInfo must be unique */
                            if (std::find_if(inputopt.drmPriorityList.begin(), inputopt.drmPriorityList.end(),
                                        [&](connectorInfo connector){
                                            return connector.type == type && connector.id == id;
                                        }) != inputopt.drmPriorityList.end()) {
                                usage(argv[0]);
                                exit(1);
                            }

                            connectorInfo connector;
                            connector.type = type;
                            connector.id = id;
                            inputopt.drmPriorityList.push_back(connector);
                        }
                        if (!inputopt.drmPriorityList.size()) {
                            usage(argv[0]);
                            exit(1);
                        }
                    }
                } else if (!strcmp(long_options[option_index].name, "get-priority")) {
                    inputopt.printPriority = 1;
                } else if (!strcmp(long_options[option_index].name, "set-logo")) {
                    if (optarg) {
                        inputopt.logo = optarg;
                    }
                } else if (!strcmp(long_options[option_index].name, "get-logo")) {
                    inputopt.printLogo = 1;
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

struct type_name {
    unsigned int type;
    const char* name;
};

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

static const char* util_lookup_type_name(
        unsigned int type, const struct type_name* table, unsigned int count)
{
    unsigned int i;

    for (i = 0; i < count; i++)
        if (table[i].type == type)
            return table[i].name;

    return NULL;
}

static const struct type_name connector_status_names[] = {
        {DRM_MODE_CONNECTED, "connected"},
        {DRM_MODE_DISCONNECTED, "disconnected"},
        {DRM_MODE_UNKNOWNCONNECTION, "unknown"},
};

const char* util_lookup_connector_status_name(unsigned int status)
{
    return util_lookup_type_name(
            status, connector_status_names, ARRAY_SIZE(connector_status_names));
}

static const struct type_name connector_type_names[] = {
        {DRM_MODE_CONNECTOR_Unknown, "unknown"},
        {DRM_MODE_CONNECTOR_VGA, "VGA"},
        {DRM_MODE_CONNECTOR_DVII, "DVI-I"},
        {DRM_MODE_CONNECTOR_DVID, "DVI-D"},
        {DRM_MODE_CONNECTOR_DVIA, "DVI-A"},
        {DRM_MODE_CONNECTOR_Composite, "composite"},
        {DRM_MODE_CONNECTOR_SVIDEO, "s-video"},
        {DRM_MODE_CONNECTOR_LVDS, "LVDS"},
        {DRM_MODE_CONNECTOR_Component, "component"},
        {DRM_MODE_CONNECTOR_9PinDIN, "9-pin DIN"},
        {DRM_MODE_CONNECTOR_DisplayPort, "DP"},
        {DRM_MODE_CONNECTOR_HDMIA, "HDMI-A"},
        {DRM_MODE_CONNECTOR_HDMIB, "HDMI-B"},
        {DRM_MODE_CONNECTOR_TV, "TV"},
        {DRM_MODE_CONNECTOR_eDP, "eDP"},
        {DRM_MODE_CONNECTOR_VIRTUAL, "Virtual"},
        {DRM_MODE_CONNECTOR_DSI, "DSI"},
        {DRM_MODE_CONNECTOR_DPI, "DPI"},
};

const char* util_lookup_connector_type_name(unsigned int type)
{
    return util_lookup_type_name(type, connector_type_names, ARRAY_SIZE(connector_type_names));
}

static float getRefreshRate(const DrmModeInfo& mode)
{
    if (mode.flags & DRM_MODE_FLAG_INTERLACE)
        return 1000.0f * mode.clock * 2 / ((float)mode.vtotal * (float)mode.htotal);
    else
        return 1000.0f * mode.clock / ((float)mode.vtotal * (float)mode.htotal);
}

static int printDrmConnectorInfo(Client& hwclient)
{
    DrmConnectorInfo cinfo;

    if (hwclient.getConnectorInfo(inputopt.display, &cinfo) != 0) {
        printf("getConnectorInfo failed, fallback to disp2 getSupportedModes\n");
        return -1;
    }

    printf("Display.%d %s %s mode=%d\n\n", inputopt.display,
            util_lookup_connector_type_name(cinfo.type),
            util_lookup_connector_status_name(cinfo.connected), cinfo.currentModeId);

    for (unsigned int i = 0; i < cinfo.supportedModes.size(); i++) {
        const DrmModeInfo& mode = cinfo.supportedModes[i];
        printf("  %c [%3d] %4dx%4d@%.2fHz %9s\n", mode.id == cinfo.currentModeId ? '*' : ' ',
                mode.id, mode.hdisplay, mode.vdisplay, getRefreshRate(mode), mode.name.c_str());
    }

    return 0;
}

static int setConnectorMode(Client& hwclient)
{
    std::string backend = hwclient.backend();

    if (backend.compare("DRM/KMS") == 0) {
        DrmModeInfo m;
        m.id = inputopt.newmode;
        return hwclient.setMode(inputopt.display, m);
    }

    return -1;
}

int main(int argc, char** argv) {
    parseOpt(argc, argv);
    Client hwclient;

    if (inputopt.printmodes) {
        if (printDrmConnectorInfo(hwclient) != 0) {
            std::vector<uint32_t> supported = hwclient.getSupportedModes(inputopt.display);
            printf("Display.%d Total supported modes %zu:\n", inputopt.display, supported.size());
            for (unsigned int i = 0; i < supported.size(); i++) {
                modename n = getModenameByVendorId(supported[i]);
                printf("  - [%02d] %s\n", n.vendorid, n.name);
            }
        }
    }

    if (inputopt.dumpinfo) {
        hwclient.dump();
    }

    if (inputopt.setmode) {
        if (setConnectorMode(hwclient) != 0) {
            modename n = getModenameByVendorId(inputopt.newmode);
            printf("Display.%d Switch to mode: %s [%d]\n", inputopt.display, n.name, n.vendorid);
            hwclient.switchMode(inputopt.display, inputopt.newmode);
        }
    }

    if (inputopt.layermode >= 0) {
        const char* name = layerModeName(inputopt.layermode);
        if (!hwclient.support3D(inputopt.display)) {
            printf("Display.%d not support 3D output\n", inputopt.display);
            return 0;
        }
        printf("Display.%d Switch to 3D: %s [%d]\n", inputopt.display, name, inputopt.layermode);
        hwclient.set3DLayerMode(inputopt.display, inputopt.layermode);
    }

    if (inputopt.dataspace != Dataspace::DATASPACE_MODE_OTHER) {
        Dataspace dataspace  = hwclient.getDataspaceMode(inputopt.display);
        printf("Display.%d current dataspace [%s]\n", inputopt.display, dataspaceName(dataspace));
        int ret = hwclient.setDataspaceMode(inputopt.display, inputopt.dataspace);
        printf("Display.%d Switch to dataspace [%s] %s\n",
                inputopt.display, dataspaceName(inputopt.dataspace), ret==0 ? "success" : "failed");
    }

    if (inputopt.maxLuminance) {
        int maxLuminance  = hwclient.getMaxLuminance(inputopt.display);
        printf("Display.%d current maxluminance [%d]\n", inputopt.display, maxLuminance);
        int ret = hwclient.setMaxLuminance(inputopt.display, inputopt.maxLuminance);
        printf("Display.%d Switch to maxLuminance [%d] %s\n",
                inputopt.display, inputopt.maxLuminance, ret==0 ? "success" : "failed");
    }

    if (inputopt.setpixelformat) {
        PixelFormat format = hwclient.getPixelFormat(inputopt.display);
        printf("Display.%d current pixelformat [%s]\n", inputopt.display, pixelformtName(format));
        int ret = hwclient.setPixelFormat(inputopt.display, inputopt.pixelformat);
        printf("Display.%d Switch to pixelformat[%s] %s\n",
                inputopt.display, pixelformtName(inputopt.pixelformat), ret==0 ? "success" : "failed");
    }

    if (inputopt.margin[0] != 0) {
        ScreenMargin margin;
        margin.left   = inputopt.margin[0];
        margin.right  = inputopt.margin[0];
        margin.top    = inputopt.margin[1];
        margin.bottom = inputopt.margin[1];
        printf("Display.%d output margin [%d %d]\n", inputopt.display, margin.left, margin.top);
        hwclient.setOutputMargin(inputopt.display, margin);
    }

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
    /* TODO */
#else
    if ((inputopt.priority[0] != 0) || (inputopt.priority[1] != 0)
		|| (inputopt.priority[2] != 0) || (inputopt.priority[3] != 0)) {
        DevicePriority priority;
        priority.primary   = inputopt.priority[0];
        priority.extend0   = inputopt.priority[1];
        priority.extend1   = inputopt.priority[2];
        priority.extend2   = inputopt.priority[3];
        printf("Device priority [%d %d %d %d]\n", priority.primary, priority.extend0,
			                                      priority.extend1, priority.extend2);
        hwclient.setDevicePriority(priority);
    }
#endif

    if (inputopt.replugin) {
        int ret = hwclient.replugin();
        printf("force external display plug-out and plug-in again %s\n", ret==0 ? "success" : "failed");
    }

    if (inputopt.brightness > 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_BRIGHT, inputopt.brightness);
        printf("set display.%d saturation ret: %d\n", inputopt.display, ret);
    }
    if (inputopt.saturation > 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_SATURATION, inputopt.saturation);
        printf("set display.%d saturation ret: %d\n", inputopt.display, ret);
    }
    if (inputopt.contrast > 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_CONTRAST, inputopt.contrast);
        printf("set display.%d contrast ret: %d\n", inputopt.display, ret);
    }
    if (inputopt.temperature >= 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_COLOR_TEMPERATURE, inputopt.temperature);
        printf("set display.%d color temperatu ret: %d\n", inputopt.display, ret);
    }
    if (inputopt.aisr >= 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_AISR, inputopt.aisr);
        printf("set display.%d AISR(%d) ret: %d\n", inputopt.display, inputopt.aisr, ret);
    }
    if (inputopt.whitepoint != 0) {
        int ret = hwclient.setEnhanceComponent(
                inputopt.display, EnhanceItem::ENHANCE_sRGB_White_Point, inputopt.whitepoint);
        printf("set display.%d White Point 0x%08x ret: %d\n", inputopt.display, inputopt.whitepoint,
                ret);
    }

#ifdef VENDOR_DISPLAY_CONFIG_AIDL
    if (inputopt.printPriority != 0) {
        std::vector<DrmPriorityInfo> priorities = hwclient.getConnectorPriority();
        for (unsigned int i = 0; i < priorities.size(); i++) {
            printf("type %2d id %2d priority %d\n", priorities[i].connectorType, priorities[i].connectorId,
                    priorities[i].priority);
        }
    }
    if (inputopt.drmPriorityList.size() != 0) {
        std::vector<DrmPriorityInfo> priorities = hwclient.getConnectorPriority();
        if (inputopt.drmPriorityList.size() != priorities.size()) {
            usage(argv[0]);
            exit(1);
        }

        std::vector<DrmPriorityInfo> new_priorities;
        for (unsigned int i = 0; i < inputopt.drmPriorityList.size(); i++) {
            unsigned int j = 0;
            for (j = 0; j < priorities.size(); j++) {
                if (priorities[j].connectorType == inputopt.drmPriorityList[i].type &&
                    priorities[j].connectorId == inputopt.drmPriorityList[i].id)
                    break;
            }
            if (j == priorities.size()) {
                usage(argv[0]);
                exit(1);
            }

            DrmPriorityInfo info;
            info.connectorType = inputopt.drmPriorityList[i].type;
            info.connectorId = inputopt.drmPriorityList[i].id;
            info.priority = priorities[i].priority;
            new_priorities.push_back(info);
        }

        for (unsigned int i = 0; i < new_priorities.size(); i++)
            printf("type %2d id %2d priority %d\n", new_priorities[i].connectorType,
                    new_priorities[i].connectorId, new_priorities[i].priority);

        hwclient.setConnectorPriority(new_priorities);
    }

    if (inputopt.printLogo != 0) {
        printf("display.%d logo: %s\n", inputopt.display, hwclient.getDynamicLogoName(inputopt.display).c_str());
    }
    if (!inputopt.logo.empty()) {
        printf("display.%d logo: %s\n", inputopt.display, inputopt.logo.c_str());
        hwclient.setDynamicLogoName(inputopt.display, inputopt.logo);
    }
#endif
    return 0;
}

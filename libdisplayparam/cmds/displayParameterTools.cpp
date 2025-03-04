/*
 * Copyright (C) 2024  Allwinnertech
 * Author: dengguiling <dengguiling@allwinnertech.com>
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

#include <iostream>
#include <string>
#include <map>
#include <getopt.h>
#include <vector>
#include <map>
#include "displayParameter.h"

using namespace sunxi;

#define INFO_TAG ""
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

struct usropt {
    int dump;
    int connectorType;
    int connectorId;
    char path[64];
    int config;
};

static struct usropt inputopt;
static std::unique_ptr<displayParameter> mHandler;

struct type_name {
    uint32_t type;
    const char *name;
};

static const struct type_name connector_type_names[] = {
    { DRM_MODE_CONNECTOR_Unknown,     "unknown"   },
    { DRM_MODE_CONNECTOR_VGA,         "VGA"       },
    { DRM_MODE_CONNECTOR_DVII,        "DVI-I"     },
    { DRM_MODE_CONNECTOR_DVID,        "DVI-D"     },
    { DRM_MODE_CONNECTOR_DVIA,        "DVI-A"     },
    { DRM_MODE_CONNECTOR_Composite,   "composite" },
    { DRM_MODE_CONNECTOR_SVIDEO,      "s-video"   },
    { DRM_MODE_CONNECTOR_LVDS,        "LVDS"      },
    { DRM_MODE_CONNECTOR_Component,   "component" },
    { DRM_MODE_CONNECTOR_9PinDIN,     "9-pin DIN" },
    { DRM_MODE_CONNECTOR_DisplayPort, "DP"        },
    { DRM_MODE_CONNECTOR_HDMIA,       "HDMI-A"    },
    { DRM_MODE_CONNECTOR_HDMIB,       "HDMI-B"    },
    { DRM_MODE_CONNECTOR_TV,          "TV"        },
    { DRM_MODE_CONNECTOR_eDP,         "eDP"       },
    { DRM_MODE_CONNECTOR_VIRTUAL,     "Virtual"   },
    { DRM_MODE_CONNECTOR_DSI,         "DSI"       },
    { DRM_MODE_CONNECTOR_DPI,         "DPI"       },
    { DRM_MODE_CONNECTOR_WRITEBACK,   "Writeback" },
    { DRM_MODE_CONNECTOR_SPI,         "SPI"       },
    { DRM_MODE_CONNECTOR_USB,         "USB"       },
};

static void dumpConnectorParameter(struct ConnectorParameter connector)
{
    printf(INFO_TAG "connector.info.clock       : %d\n", connector.info.clock      );
    printf(INFO_TAG "connector.info.hdisplay    : %d\n", connector.info.hdisplay   );
    printf(INFO_TAG "connector.info.hsync_start : %d\n", connector.info.hsync_start);
    printf(INFO_TAG "connector.info.hsync_end   : %d\n", connector.info.hsync_end  );
    printf(INFO_TAG "connector.info.htotal      : %d\n", connector.info.htotal     );
    printf(INFO_TAG "connector.info.hskew       : %d\n", connector.info.hskew      );
    printf(INFO_TAG "connector.info.vdisplay    : %d\n", connector.info.vdisplay   );
    printf(INFO_TAG "connector.info.vsync_start : %d\n", connector.info.vsync_start);
    printf(INFO_TAG "connector.info.vsync_end   : %d\n", connector.info.vsync_end  );
    printf(INFO_TAG "connector.info.vtotal      : %d\n", connector.info.vtotal     );
    printf(INFO_TAG "connector.info.vscan       : %d\n", connector.info.vscan      );
    printf(INFO_TAG "connector.info.vrefresh    : %d\n", connector.info.vrefresh   );
    printf(INFO_TAG "connector.info.flags       : %d\n", connector.info.flags      );
    printf(INFO_TAG "connector.info.type        : %d\n", connector.info.type       );
    printf(INFO_TAG "connector.mode             : %d\n", connector.mode            );
    printf(INFO_TAG "connector.pixelFormat      : %d\n", connector.pixelFormat     );
    printf(INFO_TAG "connector.dataspace        : %d\n", connector.dataspace       );
    printf(INFO_TAG "connector.de_id            : %d\n", connector.de_id           );
    printf(INFO_TAG "connector.priority         : %d\n", connector.priority        );
    printf(INFO_TAG "connector.best_crtc        : %d\n", connector.best_crtc       );
    printf(INFO_TAG "connector.fb.width         : %d\n", connector.fb.width        );
    printf(INFO_TAG "connector.fb.height        : %d\n", connector.fb.height       );
    printf(INFO_TAG "connector.fb.dpix          : %d\n", connector.fb.dpix         );
    printf(INFO_TAG "connector.fb.dpiy          : %d\n", connector.fb.dpiy         );
    printf(INFO_TAG "connector.logo             : %s\n", connector.logo            );
}

static void dumpEnhanceParameter(struct EnhanceParameter enhance)
{
    printf(INFO_TAG "enhance.brightness         : %d\n", enhance.brightness    );
    printf(INFO_TAG "enhance.saturation         : %d\n", enhance.saturation    );
    printf(INFO_TAG "enhance.contrast           : %d\n", enhance.contrast      );
    printf(INFO_TAG "enhance.hue                : %d\n", enhance.hue           );
    printf(INFO_TAG "enhance.enable             : %d\n", enhance.enable        );
    printf(INFO_TAG "enhance.sRGBWhitePoint     : %d\n", enhance.sRGBWhitePoint);
    // for (int i = 0; i < 12; i++)
    //     printf(INFO_TAG "enhance.ctm.matrix[%2d]     : %lu\n", i, enhance.ctm.matrix[i]);
    printf(INFO_TAG "enhance.ctm.enable         : %d\n", enhance.ctm.enable    );
}

static void dumpOverScanParameter(struct OverScanParameter overscan)
{
    printf(INFO_TAG "overscan.left              : %d\n", overscan.left    );
    printf(INFO_TAG "overscan.right             : %d\n", overscan.right   );
    printf(INFO_TAG "overscan.top               : %d\n", overscan.top     );
    printf(INFO_TAG "overscan.bottom            : %d\n", overscan.bottom  );
    printf(INFO_TAG "overscan.maxValue          : %d\n", overscan.maxValue);
}

static void dumpGammaLutParameter(struct GammaLutParameter gammaLut)
{
    int i;

    printf(INFO_TAG "gammaLut.size              : %d\n", gammaLut.size);
    printf(INFO_TAG "gammaLut.data              :\n");
    printf(INFO_TAG);
    for (i = 0; i < gammaLut.size && i < GAMMALUT_MAX_SIZE; i++) {
        if (i && !(i % 32)) printf("\n%s", INFO_TAG);

        printf(" [%d] R:%x G:%x B:%x", i, gammaLut.data[i].red,
               gammaLut.data[i].green, gammaLut.data[i].blue);
    }
    printf("\n");
}

static void dumpScreenParameter(struct ScreenParameter screenParam)
{
    printf(INFO_TAG "\n=============================\n");
    printf(INFO_TAG "name                       : %s\n", screenParam.name);
    printf(INFO_TAG "id                         : %d\n", screenParam.id);
    printf(INFO_TAG "enable                     : %d\n", screenParam.enable);
    dumpConnectorParameter(screenParam.connector);
    dumpEnhanceParameter(screenParam.enhance);
    dumpOverScanParameter(screenParam.overscan);
    dumpGammaLutParameter(screenParam.gammaLut);
    printf(INFO_TAG "=============================\n");
}

static void usage(char *name)
{
    fprintf(stderr, "Usage: %s [-h] [-p] [-i type,id] [-f file]\n", name);
    fprintf(stderr, "   -p: print msg\n");
    fprintf(stderr, "   -i: connectorType,connectorId\n");
    fprintf(stderr, "   -f: displayParameter file path\n");
}

static void parseOpt(int argc, char **argv)
{
    memset(&inputopt, 0, sizeof(inputopt));

    if (argc <= 1) {
        usage(argv[0]);
        exit(1);
    }

    inputopt.connectorType = -1;
    inputopt.connectorId = -1;

    while (1) {
        int c = getopt(argc, argv, "phi:f:");
        if (c == EOF)
            break;
        switch (c) {
            case 'p':
                inputopt.dump = 1;
                break;
            case 'i':
                if (sscanf(optarg, "%d,%d",
                           &inputopt.connectorType,
                           &inputopt.connectorId) != 2) {
                    usage(argv[0]);
                    exit(1);
                }
                break;
            case 'f':
                snprintf(inputopt.path, sizeof(inputopt.path), "%s", optarg);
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

static int printAllTypeAndId(void)
{
    struct Screen screen;
    std::map<uint32_t, std::vector<uint32_t>> maps;

    for (int i = 0; i < MAX_SCREEN_PARAMS; i++) {
        int ret = mHandler->readScreen(i, &screen);
        if (ret) {
            printf("readScreen error!\n");
            return ret;
        }

        if (!screen.connectorType && !screen.connectorId)
            continue;

        maps[screen.connectorType].push_back(screen.connectorId);
    }

    printf("\n[name|typeId] id0 id1 ...\n");
    printf("-------------------------\n");
    for (const auto& m : maps) {
        int i;

        for (i = 0; i < ARRAY_SIZE(connector_type_names); i++) {
            if (m.first == connector_type_names[i].type)
                break;
        }

        if (i == ARRAY_SIZE(connector_type_names))
            printf("[%-12s|", "unknown");
        else
            printf("[%-12s|", connector_type_names[i].name);

        printf("%3d]: ", m.first);

        for (uint32_t id : m.second)
            printf("%d ", id);

        printf("\n");
    }

    return 0;
}

static int printScreenParameter(void)
{
    int ret;
    struct ScreenParameter screenParam;

    ret = mHandler->readScreenParameter(inputopt.connectorType,
                                        inputopt.connectorId, &screenParam);
    if (ret) {
        printf("readScreenParameter error!!!\n");
        return ret;
    }

    dumpScreenParameter(screenParam);
    return 0;
}

int main(int argc, char** argv) {
    parseOpt(argc, argv);

    if (strlen(inputopt.path)) {
        printf("\nUse Parameter Path: %s\n", inputopt.path);
        mHandler = std::unique_ptr<displayParameter>(new displayParameter(inputopt.path));
    } else {
        printf("\nUse Parameter Path: %s (default)\n", DEFAULT_PARAM_PATH);
        mHandler = std::unique_ptr<displayParameter>(new displayParameter());
    }

    if (mHandler == nullptr) {
        printf("Can't new displayParameter object!!!");
        return -1;
    }

    if (mHandler->checkDisplayParameterContent()) {
        printf("Verify file failed!!!\n");
        return -1;
    }

    if (inputopt.dump) {
        printAllTypeAndId();
    }

    if (inputopt.connectorType != -1 && inputopt.connectorId != -1) {
        if (!inputopt.config)
            printScreenParameter();
    }

    return 0;
}


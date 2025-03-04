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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

#include <utils/Log.h>
#include <utils/String8.h>
#include "displayParameter.h"
#include "crc32.h"

namespace sunxi {

#define dd_info(x, ...)  ALOGI(x, ##__VA_ARGS__)
#define dd_warn(x, ...)  ALOGW(x, ##__VA_ARGS__)
#define dd_error(x, ...) ALOGE("[%s:%d] " x, __func__, __LINE__, ##__VA_ARGS__)

#define MAGIC_NAME      "AWDISPPARAM"
#define VERSION         0x01000000      /* 01.00.00.00 */
#define CLEAR(x)        memset(&(x), 0, sizeof(x))

#define WRITE(fd_, x_, size_)                               \
    do {                                                    \
        int ret = write(fd_, (x_), (size_));                \
        if (ret != (size_)) {                               \
            dd_error("write error!");                       \
            close(fd);                                      \
            sync();                                         \
            return -1;                                      \
        }                                                   \
    } while (0)

#define READ(fd_, x_, size_)                                \
    do {                                                    \
        int ret = read(fd_, (x_), (size_));                 \
        if (ret != (size_)) {                               \
            dd_error("read error!");                        \
            close(fd);                                      \
            sync();                                         \
            return -1;                                      \
        }                                                   \
    } while (0)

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

inline int getConnectorParameterOffset(int screenParamOffset)
{
    return screenParamOffset + 16;
}

inline int getEnhanceParameterOffset(int screenParamOffset)
{
    return screenParamOffset + 16 + sizeof(struct ConnectorParameter);
}

inline int getOverScanParameterOffset(int screenParamOffset)
{
    return screenParamOffset + 16 + sizeof(struct ConnectorParameter) +\
           sizeof(struct EnhanceParameter);
}

inline int getGammaLutParameterOffset(int screenParamOffset)
{
    return screenParamOffset + 16 + sizeof(struct ConnectorParameter) +\
           sizeof(struct EnhanceParameter) + sizeof(struct OverScanParameter);
}

static uint32_t getParameterCrc32(struct ScreenParameter screenParam)
{
    screenParam.checksum = 0;
    return getCrc32Value((uint8_t *)&screenParam, sizeof(screenParam));
}

static __attribute__((unused)) void dumpConnectorParameter(struct ConnectorParameter connector)
{
    dd_info("connector.info.clock       : %d\n", connector.info.clock      );
    dd_info("connector.info.hdisplay    : %d\n", connector.info.hdisplay   );
    dd_info("connector.info.hsync_start : %d\n", connector.info.hsync_start);
    dd_info("connector.info.hsync_end   : %d\n", connector.info.hsync_end  );
    dd_info("connector.info.htotal      : %d\n", connector.info.htotal     );
    dd_info("connector.info.hskew       : %d\n", connector.info.hskew      );
    dd_info("connector.info.vdisplay    : %d\n", connector.info.vdisplay   );
    dd_info("connector.info.vsync_start : %d\n", connector.info.vsync_start);
    dd_info("connector.info.vsync_end   : %d\n", connector.info.vsync_end  );
    dd_info("connector.info.vtotal      : %d\n", connector.info.vtotal     );
    dd_info("connector.info.vscan       : %d\n", connector.info.vscan      );
    dd_info("connector.info.vrefresh    : %d\n", connector.info.vrefresh   );
    dd_info("connector.info.flags       : %d\n", connector.info.flags      );
    dd_info("connector.info.type        : %d\n", connector.info.type       );
    dd_info("connector.mode             : %d\n", connector.mode            );
    dd_info("connector.pixelFormat      : %d\n", connector.pixelFormat     );
    dd_info("connector.dataspace        : %d\n", connector.dataspace       );
    dd_info("connector.de_id            : %d\n", connector.de_id           );
    dd_info("connector.priority         : %d\n", connector.priority        );
    dd_info("connector.best_crtc        : %d\n", connector.best_crtc       );
    dd_info("connector.fb.width         : %d\n", connector.fb.width        );
    dd_info("connector.fb.height        : %d\n", connector.fb.height       );
    dd_info("connector.fb.dpix          : %d\n", connector.fb.dpix         );
    dd_info("connector.fb.dpiy          : %d\n", connector.fb.dpiy         );
}

static __attribute__((unused)) void dumpEnhanceParameter(struct EnhanceParameter enhance)
{
    dd_info("enhance.brightness         : %d\n", enhance.brightness    );
    dd_info("enhance.saturation         : %d\n", enhance.saturation    );
    dd_info("enhance.contrast           : %d\n", enhance.contrast      );
    dd_info("enhance.hue                : %d\n", enhance.hue           );
    dd_info("enhance.enable             : %d\n", enhance.enable        );
    dd_info("enhance.sRGBWhitePoint     : %d\n", enhance.sRGBWhitePoint);
    // for (int i = 0; i < 12; i++)
    //     dd_info("enhance.ctm.matrix[%d]     : 0x%lx\n", i, enhance.ctm.matrix[i]);
    dd_info("enhance.ctm.enable         : %d\n", enhance.ctm.enable    );
}

static __attribute__((unused)) void dumpOverScanParameter(struct OverScanParameter overscan)
{
    dd_info("overscan.left              : %d\n", overscan.left    );
    dd_info("overscan.right             : %d\n", overscan.right   );
    dd_info("overscan.top               : %d\n", overscan.top     );
    dd_info("overscan.bottom            : %d\n", overscan.bottom  );
    dd_info("overscan.maxValue          : %d\n", overscan.maxValue);
}

static __attribute__((unused)) void dumpGammaLutParameter(struct GammaLutParameter gammaLut)
{
    dd_info("gammaLut.size              : %d\n", gammaLut.size);
    // dd_info("gammaLut.data              :\n");
    // for (i = 0; i < gammaLut.size && i < GAMMALUT_MAX_SIZE; i++) {
    //     if (i && !(i % 32)) printf("\n%s", INFO_TAG);
    //
    //     printf(" [%d] R:%x G:%x B:%x", i, gammaLut.data[i].red,
    //            gammaLut.data[i].green, gammaLut.data[i].blue);
    // }
}

static __attribute__((unused)) void dumpScreenParameter(struct ScreenParameter screenParam)
{
    dd_info("name                       : %s\n", screenParam.name);
    dd_info("id                         : %d\n", screenParam.id);
    dd_info("enable                     : %d\n", screenParam.enable);
    dumpConnectorParameter(screenParam.connector);
    dumpEnhanceParameter(screenParam.enhance);
    dumpOverScanParameter(screenParam.overscan);
    dumpGammaLutParameter(screenParam.gammaLut);
}

std::unique_ptr<displayParameter> displayParameter::mInstance;
std::once_flag displayParameter::mOnce;

const displayParameter& displayParameter::getInstance()
{
    return getMutableInstance();
}

displayParameter& displayParameter::getMutableInstance()
{
    std::call_once(mOnce, [&] {
        mInstance = std::make_unique<displayParameter>();
    });

    return *mInstance;
}

displayParameter::displayParameter(const std::string& path)
    : mParamPath(path)
{
}

displayParameter::~displayParameter()
{
}

int displayParameter::checkDisplayParameterContent(void)
{
    int fd;
    int i;
    int offset = 0;
    struct Header header;
    struct Screen screen;
    struct ScreenParameter screenParam;
    int screenParamOffset;
    uint32_t checksum;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        return -1;
    }

    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        return -1;
    }
    offset += sizeof(header);

    for (i = 0; i < MAX_SCREEN_PARAMS; i++) {
        CLEAR(screen);
        READ(fd, &screen, sizeof(screen));
        offset += sizeof(screen);

        if (!screen.connectorType && !screen.connectorId)
            continue;

        screenParamOffset = sizeof(header);
        screenParamOffset += MAX_SCREEN_PARAMS * sizeof(screen);
        screenParamOffset += i * sizeof(screenParam);

        lseek(fd, screenParamOffset, SEEK_SET);

        CLEAR(screenParam);
        READ(fd, &screenParam, sizeof(screenParam));

        checksum = getParameterCrc32(screenParam);

        /* dd_info("read crc32value: 0x%04x 0x%04x", checksum, screenParam.checksum); */
        if (screenParam.checksum != checksum) {
            dd_error("crc32 verify error!!!");
            close(fd);
            sync();
            return -2;
        }

        lseek(fd, offset, SEEK_SET);
    }

    close(fd);
    sync();
    return 0;
}

int displayParameter::checkDisplayParameterFile(void)
{
    int fd;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    if (!access(mParamPath.c_str(), F_OK | W_OK | R_OK))
        return 0;

    dd_warn("!!! Initialize display parameter file !!!");

    struct DisplayParameter dispParam;

    fd = open(mParamPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        dd_error("open %s error!\n", mParamPath.c_str());
        return -1;
    }

    CLEAR(dispParam);
    snprintf((char *)dispParam.header.name, sizeof(dispParam.header.name), "%s", MAGIC_NAME);
    dispParam.header.version = VERSION;
    WRITE(fd, &dispParam, sizeof(dispParam));

    close(fd);
    sync();
    return 1;
}

int displayParameter::readScreen(uint32_t displayId, struct Screen *screen)
{
    int fd;
    struct Header header;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    if (displayId > MAX_SCREEN_PARAMS) {
        dd_error("MAX_SCREEN_PARAMS is %d, but displayId: %d", MAX_SCREEN_PARAMS, displayId);
        return -1;
    }

    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        return -1;
    }

    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        return -1;
    }

    lseek(fd, displayId * sizeof(*screen), SEEK_CUR);
    CLEAR(*screen);
    READ(fd, screen, sizeof(*screen));

    close(fd);
    sync();
    return 0;
}

int displayParameter::__readScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct ScreenParameter *screenParam)
{
    int fd;
    int i;
    struct Header header;
    struct Screen screen;
    uint32_t screenParamOffset = 0;
    uint32_t backupScreenParamOffset = 0;
    uint32_t checksum;

    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        return -1;
    }

    /* 1.verify header: confirm that this file is displayParameter  */
    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        return -1;
    }

    /* 2.find the offset value based on type and id. */
    for (i = 0; i < MAX_SCREEN_PARAMS; i++) {
        CLEAR(screen);
        READ(fd, &screen, sizeof(screen));

        if (screen.connectorType == connectorType &&
            screen.connectorId == connectorId) {
            screenParamOffset = screen.parameterOffset;
            backupScreenParamOffset = screen.backupParameterOffset;
            break;
        }
    }
    if (i == MAX_SCREEN_PARAMS) {
        dd_error("Parameter of connector type(%d) id(%d) NOT exists!", connectorType, connectorId);
        close(fd);
        sync();
        return 1;  /* Not Found */
    }

    /* 3.read screenParameter */
    lseek(fd, screenParamOffset, SEEK_SET);
    READ(fd, screenParam, sizeof(*screenParam));

    // dumpScreenParameter(*screenParam);

    /* 4.verify screenParameter */
    checksum = getParameterCrc32(*screenParam);

    if (screenParam->checksum != checksum) {
        dd_error("crc32 verify error!!! %x %x", screenParam->checksum, checksum);

        /* 5.verify error, try to read Backup data */
        lseek(fd, backupScreenParamOffset, SEEK_SET);
        READ(fd, screenParam, sizeof(*screenParam));
        checksum = getParameterCrc32(*screenParam);

        /* dd_info("read crc32value: 0x%04x 0x%04x", checksum, screenParam->checksum); */
        if (screenParam->checksum != checksum) {
            dd_error("crc32 verify backup error!!!");
            CLEAR(*screenParam);
            close(fd);
            sync();
            return -1;
        }
    }

    close(fd);
    sync();
    return 0;
}

int displayParameter::readScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                          struct ScreenParameter *screenParam)
{
    std::lock_guard<std::mutex> lock(mDeviceMutex);
    return __readScreenParameter(connectorType, connectorId, screenParam);
}

int displayParameter::__writeScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                             struct ScreenParameter screenParam)
{
    int fd;
    int i;
    struct Header header;
    struct Screen screen;
    int screenOffset = 0;
    int screenParamOffset = 0;
    int backupParamOffset = 0;
    int cleanParamIndex = -1;
    struct ScreenParameter oldScreenParam;

    fd = open(mParamPath.c_str(), O_RDWR);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        return -1;
    }

    /* 1.verify header: confirm that this file is displayParameter  */
    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        return -1;
    }

    /* 2.find the offset value based on type and id. */
    for (i = 0; i < MAX_SCREEN_PARAMS; i++) {
        CLEAR(screen);
        READ(fd, &screen, sizeof(screen));

        if (screen.connectorType == connectorType &&
            screen.connectorId == connectorId) {
            /* found! */
            break;
        }

        if (cleanParamIndex < 0 && screen.connectorType == 0 && screen.connectorId == 0)
            cleanParamIndex = i;
    }
    if (i == MAX_SCREEN_PARAMS && cleanParamIndex < 0) {
        dd_error("Connector type and id not found, and no space to add!");
        close(fd);
        sync();
        return -1;
    } else if (i == MAX_SCREEN_PARAMS) {
        /* not found type and id, but you can add new param to this offset */
        i = cleanParamIndex;
    }

    /* 3.calculate the offset value */
    screenOffset = sizeof(header) + i * sizeof(screen);

    screenParamOffset = sizeof(header) + MAX_SCREEN_PARAMS * sizeof(screen) + \
                        i * sizeof(screenParam);

    backupParamOffset = screenParamOffset + MAX_SCREEN_PARAMS * sizeof(screenParam) +\
                        BACKUP_PARAM_OFFSET;

    /* 4.write screen */
    CLEAR(screen);
    screen.connectorType = connectorType;
    screen.connectorId = connectorId;
    screen.parameterOffset = screenParamOffset;
    screen.backupParameterOffset = backupParamOffset;

    lseek(fd, screenOffset, SEEK_SET);
    WRITE(fd, &screen, sizeof(screen));

    /* 5.write screenParameter */
    /* 5.1.update type name */
    for (i = 0; i < sizeof(connector_type_names) / sizeof(connector_type_names[0]); i++) {
        if (connector_type_names[i].type == connectorType) {
            strncpy((char *)screenParam.name, connector_type_names[i].name,
                    sizeof(screenParam.name));
            break;
        }
    }
    if (i == sizeof(connector_type_names) / sizeof(connector_type_names[0])) {
        strncpy((char *)screenParam.name, "unknown", sizeof(screenParam.name));
    }
    /* 5.2.update id */
    screenParam.id = connectorId;

    /* 5.3.update checksum */
    screenParam.checksum = getParameterCrc32(screenParam);

    /* 5.4.write all screenParameter */
    lseek(fd, screenParamOffset, SEEK_SET);
    WRITE(fd, &screenParam, sizeof(screenParam));

    /* 6.verify screenParameter */
    lseek(fd, screenParamOffset, SEEK_SET);
    CLEAR(oldScreenParam);
    READ(fd, &oldScreenParam, sizeof(oldScreenParam));
    if (oldScreenParam.checksum == getParameterCrc32(oldScreenParam)) {
        /* verify okay, update to backup */
        lseek(fd, backupParamOffset, SEEK_SET);
        WRITE(fd, &oldScreenParam, sizeof(oldScreenParam));
    } else {
        dd_error("checksum error!!! %x %x", oldScreenParam.checksum, getParameterCrc32(oldScreenParam));
    }

    close(fd);
    sync();
    return 0;
}

int displayParameter::writeScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                           const std::function<void(struct ScreenParameter& ScreenParam)> callback)
{
    /* make sure this file is writable */
    int ret = checkDisplayParameterFile();
    if (ret < 0) {
        dd_error("checkDisplayParameterFile error!");
        return ret;
    }

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    struct ScreenParameter screenParam;
    __readScreenParameter(connectorType, connectorId, &screenParam);
    callback(screenParam);
    return __writeScreenParameter(connectorType, connectorId, screenParam);
}

int displayParameter::readConnectorParameter(uint32_t connectorType, uint32_t connectorId,
                                             struct ConnectorParameter *connector)
{
    int ret;
    struct ScreenParameter screenParam;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    CLEAR(*connector);

    ret = __readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("__readScreenParameter error!");
        return ret;
    }

    memcpy(connector, &screenParam.connector, sizeof(*connector));

    return 0;
}

int displayParameter::readEnhanceParameter(uint32_t connectorType, uint32_t connectorId,
                                           struct EnhanceParameter *enhance)
{
    int ret;
    struct ScreenParameter screenParam;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    CLEAR(*enhance);

    ret = __readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("__readScreenParameter error!");
        return ret;
    }

    memcpy(enhance, &screenParam.enhance, sizeof(*enhance));

    return 0;
}

int displayParameter::readOverScanParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct OverScanParameter *overscan)
{
    int ret;
    struct ScreenParameter screenParam;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    CLEAR(*overscan);

    ret = __readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("__readScreenParameter error!");
        return ret;
    }

    memcpy(overscan, &screenParam.overscan, sizeof(*overscan));

    return 0;
}

int displayParameter::readGammaLutParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct GammaLutParameter *gammaLut)
{
    int ret;
    struct ScreenParameter screenParam;

    std::lock_guard<std::mutex> lock(mDeviceMutex);

    CLEAR(*gammaLut);

    ret = __readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("__readScreenParameter error!");
        return ret;
    }

    memcpy(gammaLut, &screenParam.gammaLut, sizeof(*gammaLut));

    return 0;
}

void displayParameter::dump()
{
    dd_info("----------------------------");
    dd_info("path: %s", mParamPath.c_str());
    dd_info("----------------------------");
}

} // namespac sunxi

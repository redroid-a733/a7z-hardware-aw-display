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
            pthread_rwlock_unlock(&fileLock);               \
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
            pthread_rwlock_unlock(&fileLock);               \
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

pthread_rwlock_t fileLock;

inline int getCheckSumOffset(int screenParamOffset)
{
    return screenParamOffset + sizeof(struct ScreenParameter) - sizeof(uint32_t);
}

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
    pthread_rwlock_init(&fileLock, NULL);
}

displayParameter::~displayParameter()
{
    pthread_rwlock_destroy(&fileLock);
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

    pthread_rwlock_rdlock(&fileLock);
    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        pthread_rwlock_unlock(&fileLock);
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

        checksum = getCrc32Value((uint8_t *)&screenParam, sizeof(screenParam) - sizeof(uint32_t));

        /* dd_info("read crc32value: 0x%04x 0x%04x", checksum, screenParam.checksum); */
        if (screenParam.checksum != checksum) {
            dd_error("crc32 verify error!!!");
            close(fd);
            sync();
            pthread_rwlock_unlock(&fileLock);
            return -2;
        }

        lseek(fd, offset, SEEK_SET);
    }

    close(fd);
    sync();
    pthread_rwlock_unlock(&fileLock);
    return 0;
}

int displayParameter::checkDisplayParameterFile(void)
{
    int fd;

    if (!access(mParamPath.c_str(), F_OK | W_OK | R_OK))
        return 0;

    dd_warn("!!! Initialize display parameter file !!!");

    struct DisplayParameter dispParam;

    pthread_rwlock_wrlock(&fileLock);
    fd = open(mParamPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, S_IRUSR | S_IWUSR);
    if (fd < 0) {
        dd_error("open %s error!\n", mParamPath.c_str());
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    CLEAR(dispParam);
    snprintf((char *)dispParam.header.name, sizeof(dispParam.header.name), "%s", MAGIC_NAME);
    dispParam.header.version = VERSION;
    WRITE(fd, &dispParam, sizeof(dispParam));

    close(fd);
    sync();
    pthread_rwlock_unlock(&fileLock);
    return 1;
}

int displayParameter::readScreen(uint32_t displayId, struct Screen *screen)
{
    int fd;
    struct Header header;

    if (displayId > MAX_SCREEN_PARAMS) {
        dd_error("MAX_SCREEN_PARAMS is %d, but displayId: %d", MAX_SCREEN_PARAMS, displayId);
        return -1;
    }

    pthread_rwlock_rdlock(&fileLock);
    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    lseek(fd, displayId * sizeof(*screen), SEEK_CUR);
    CLEAR(*screen);
    READ(fd, screen, sizeof(*screen));

    close(fd);
    sync();
    pthread_rwlock_unlock(&fileLock);
    return 0;
}

int displayParameter::readScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                          struct ScreenParameter *screenParam)
{
    int fd;
    int i;
    struct Header header;
    struct Screen screen;
    uint32_t screenParamOffset = 0;
    uint32_t backupScreenParamOffset = 0;
    uint32_t checksum;

    pthread_rwlock_rdlock(&fileLock);
    fd = open(mParamPath.c_str(), O_RDONLY);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    /* 1.verify header: confirm that this file is displayParameter  */
    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        pthread_rwlock_unlock(&fileLock);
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
        pthread_rwlock_unlock(&fileLock);
        return 1;  /* Not Found */
    }

    /* 3.read screenParameter */
    lseek(fd, screenParamOffset, SEEK_SET);
    READ(fd, screenParam, sizeof(*screenParam));

    /* 4.verify screenParameter */
    checksum = getCrc32Value((uint8_t *)screenParam, sizeof(*screenParam) - sizeof(uint32_t));

    /* dd_info("read crc32value: 0x%04x 0x%04x", checksum, screenParam->checksum); */
    if (screenParam->checksum != checksum) {
        dd_error("crc32 verify error!!!");

        /* 5.verify error, try to read Backup data */
        lseek(fd, backupScreenParamOffset, SEEK_SET);
        READ(fd, screenParam, sizeof(*screenParam));
        checksum = getCrc32Value((uint8_t *)screenParam, sizeof(*screenParam) - sizeof(uint32_t));

        /* dd_info("read crc32value: 0x%04x 0x%04x", checksum, screenParam->checksum); */
        if (screenParam->checksum != checksum) {
            dd_error("crc32 verify backup error!!!");
            CLEAR(*screenParam);
            close(fd);
            sync();
            pthread_rwlock_unlock(&fileLock);
            return -1;
        }
    }

    close(fd);
    sync();
    pthread_rwlock_unlock(&fileLock);
    return 0;
}

/* dirty:
 *   @SCREEN_PARAM_DIRTY_CONNECTOR
 *   @SCREEN_PARAM_DIRTY_ENHANCE
 *   @SCREEN_PARAM_DIRTY_OVERSCAN
 *   @SCREEN_PARAM_DIRTY_GAMMALUT
 *   @SCREEN_PARAM_DIRTY_ALL
 **/
int displayParameter::writeScreenParameter(uint32_t connectorType, uint32_t connectorId,
                                           struct ScreenParameter screenParam, uint32_t dirty)
{
    int fd;
    int i;
    int ret;
    struct Header header;
    struct Screen screen;
    int screenOffset = 0;
    int screenParamOffset = 0;
    int backupParamOffset = 0;
    int cleanParamIndex = -1;
    struct ScreenParameter oldScreenParam;

    /* make sure this file is writable */
    ret = checkDisplayParameterFile();
    if (ret < 0) {
        dd_error("checkDisplayParameterFile error!");
        return ret;
    }

    pthread_rwlock_wrlock(&fileLock);
    fd = open(mParamPath.c_str(), O_RDWR);
    if (fd < 0) {
        dd_error("open %s error!", mParamPath.c_str());
        pthread_rwlock_unlock(&fileLock);
        return -1;
    }

    /* 1.verify header: confirm that this file is displayParameter  */
    CLEAR(header);
    READ(fd, &header, sizeof(header));
    if (strncmp((const char *)header.name, MAGIC_NAME, sizeof(header.name))) {
        dd_error("check header name error! name: %s", header.name);
        close(fd);
        sync();
        pthread_rwlock_unlock(&fileLock);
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
        pthread_rwlock_unlock(&fileLock);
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
    if (dirty == SCREEN_PARAM_DIRTY_ALL) {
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
        screenParam.checksum = getCrc32Value((uint8_t *)&screenParam,
                                             sizeof(screenParam) - sizeof(uint32_t));

        /* 5.4.write all screenParameter */
        lseek(fd, screenParamOffset, SEEK_SET);
        WRITE(fd, &screenParam, sizeof(screenParam));
    } else {
        /* 5.1.read old screenParameter, because we need to update some of them.  */
        CLEAR(oldScreenParam);
        lseek(fd, screenParamOffset, SEEK_SET);
        READ(fd, &oldScreenParam, sizeof(oldScreenParam));

        /* 5.2.update type name */
        for (i = 0; i < sizeof(connector_type_names) / sizeof(connector_type_names[0]); i++) {
            if (connector_type_names[i].type == connectorType) {
                strncpy((char *)oldScreenParam.name, connector_type_names[i].name,
                        sizeof(oldScreenParam.name));
                break;
            }
        }
        if (i == sizeof(connector_type_names) / sizeof(connector_type_names[0])) {
            strncpy((char *)oldScreenParam.name, "unknown", sizeof(oldScreenParam.name));
        }
        /* 5.3.update id */
        oldScreenParam.id = connectorId;

        /* 5.4.write name and id */
        lseek(fd, screenParamOffset, SEEK_SET);
        WRITE(fd, oldScreenParam.name, sizeof(oldScreenParam.name));
        WRITE(fd, &oldScreenParam.id, sizeof(oldScreenParam.id));

        /* 5.5.update and write screenParameter content  */

        if (dirty & SCREEN_PARAM_DIRTY_CONNECTOR) {
            memcpy(&oldScreenParam.connector, &screenParam.connector, sizeof(screenParam.connector));
            lseek(fd, getConnectorParameterOffset(screenParamOffset), SEEK_SET);
            WRITE(fd, &screenParam.connector, sizeof(screenParam.connector));
        }

        if (dirty & SCREEN_PARAM_DIRTY_ENHANCE) {
            memcpy(&oldScreenParam.enhance, &screenParam.enhance, sizeof(screenParam.enhance));
            lseek(fd, getEnhanceParameterOffset(screenParamOffset), SEEK_SET);
            WRITE(fd, &screenParam.enhance, sizeof(screenParam.enhance));
        }

        if (dirty & SCREEN_PARAM_DIRTY_OVERSCAN) {
            memcpy(&oldScreenParam.overscan, &screenParam.overscan, sizeof(screenParam.overscan));
            lseek(fd, getOverScanParameterOffset(screenParamOffset), SEEK_SET);
            WRITE(fd, &screenParam.overscan, sizeof(screenParam.overscan));
        }

        if (dirty & SCREEN_PARAM_DIRTY_GAMMALUT) {
            memcpy(&oldScreenParam.gammaLut, &screenParam.gammaLut, sizeof(screenParam.gammaLut));
            lseek(fd, getGammaLutParameterOffset(screenParamOffset), SEEK_SET);
            WRITE(fd, &screenParam.gammaLut, sizeof(screenParam.gammaLut));
        }

        /* 5.6.update checksum */
        oldScreenParam.checksum = getCrc32Value((uint8_t *)&oldScreenParam,
                                                sizeof(oldScreenParam) - sizeof(uint32_t));
        lseek(fd, getCheckSumOffset(screenParamOffset), SEEK_SET);
        WRITE(fd, &oldScreenParam.checksum, sizeof(oldScreenParam.checksum));
    }

    /* 6.verify screenParameter */
    lseek(fd, screenParamOffset, SEEK_SET);
    CLEAR(oldScreenParam);
    READ(fd, &oldScreenParam, sizeof(oldScreenParam));
    if (oldScreenParam.checksum == getCrc32Value((uint8_t *)&oldScreenParam,
                                                 sizeof(oldScreenParam) - sizeof(uint32_t))) {
        /* verify okay, update to backup */
        lseek(fd, backupParamOffset, SEEK_SET);
        WRITE(fd, &oldScreenParam, sizeof(oldScreenParam));
    }

    close(fd);
    sync();
    pthread_rwlock_unlock(&fileLock);
    return 0;
}

int displayParameter::readConnectorParameter(uint32_t connectorType, uint32_t connectorId,
                                             struct ConnectorParameter *connector)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(*connector);

    ret = readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("readScreenParameter error!");
        return ret;
    }

    memcpy(connector, &screenParam.connector, sizeof(*connector));

    return 0;
}

int displayParameter::writeConnectorParameter(uint32_t connectorType, uint32_t connectorId,
                                              struct ConnectorParameter connector)
{
    int ret;
    struct ScreenParameter screenParam;

    memcpy(&screenParam.connector, &connector, sizeof(screenParam.connector));

    ret = writeScreenParameter(connectorType, connectorId, screenParam,
                    SCREEN_PARAM_DIRTY_CONNECTOR);
    if (ret < 0) {
        dd_error("writeScreenParameter error!");
        return ret;
    }

    return 0;
}

int displayParameter::readEnhanceParameter(uint32_t connectorType, uint32_t connectorId,
                                           struct EnhanceParameter *enhance)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(*enhance);

    ret = readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("readScreenParameter error!");
        return ret;
    }

    memcpy(enhance, &screenParam.enhance, sizeof(*enhance));

    return 0;
}

int displayParameter::writeEnhanceParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct EnhanceParameter enhance)
{
    int ret;
    struct ScreenParameter screenParam;

    memcpy(&screenParam.enhance, &enhance, sizeof(screenParam.enhance));

    ret = writeScreenParameter(connectorType, connectorId, screenParam,
                               SCREEN_PARAM_DIRTY_ENHANCE);
    if (ret < 0) {
        dd_error("writeScreenParameter error!");
        return ret;
    }

    return 0;
}

int displayParameter::readOverScanParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct OverScanParameter *overscan)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(*overscan);

    ret = readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("readScreenParameter error!");
        return ret;
    }

    memcpy(overscan, &screenParam.overscan, sizeof(*overscan));

    return 0;
}

int displayParameter::writeOverScanParameter(uint32_t connectorType, uint32_t connectorId,
                                             struct OverScanParameter overscan)
{
    int ret;
    struct ScreenParameter screenParam;

    memcpy(&screenParam.overscan, &overscan, sizeof(screenParam.overscan));

    ret = writeScreenParameter(connectorType, connectorId, screenParam,
                               SCREEN_PARAM_DIRTY_OVERSCAN);
    if (ret < 0) {
        dd_error("writeScreenParameter error!");
        return ret;
    }

    return 0;
}

int displayParameter::readGammaLutParameter(uint32_t connectorType, uint32_t connectorId,
                                            struct GammaLutParameter *gammaLut)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(*gammaLut);

    ret = readScreenParameter(connectorType, connectorId, &screenParam);
    if (ret) {
        dd_error("readScreenParameter error!");
        return ret;
    }

    memcpy(gammaLut, &screenParam.gammaLut, sizeof(*gammaLut));

    return 0;
}

int displayParameter::writeGammaLutParameter(uint32_t connectorType, uint32_t connectorId,
                                             struct GammaLutParameter gammaLut)
{
    int ret;
    struct ScreenParameter screenParam;

    memcpy(&screenParam.gammaLut, &gammaLut, sizeof(screenParam.gammaLut));

    ret = writeScreenParameter(connectorType, connectorId, screenParam,
                               SCREEN_PARAM_DIRTY_GAMMALUT);
    if (ret < 0) {
        dd_error("writeScreenParameter error!");
        return ret;
    }

    return 0;
}

void displayParameter::dump()
{
    dd_info("----------------------------");
    dd_info("path: %s", mParamPath.c_str());
    dd_info("----------------------------");
}

} // namespac sunxi

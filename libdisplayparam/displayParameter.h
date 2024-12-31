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

#ifndef _DISP_PARAMETER_H_
#define _DISP_PARAMETER_H_

#include <stdint.h>
#include <xf86drmMode.h>

#define DEFAULT_PARAM_PATH              "/Reserve0/disp_rsl.fex"
#define BACKUP_PARAM_OFFSET             512

#define SCREEN_PARAM_DIRTY_CONNECTOR    (0x1 << (0))
#define SCREEN_PARAM_DIRTY_ENHANCE      (0x1 << (1))
#define SCREEN_PARAM_DIRTY_OVERSCAN     (0x1 << (2))
#define SCREEN_PARAM_DIRTY_GAMMALUT     (0x1 << (3))
#define SCREEN_PARAM_DIRTY_ALL          (0xFFFFFFFF)

#define GAMMALUT_MAX_SIZE       1024
#define MAX_SCREEN_PARAMS       16

namespace sunxi {

struct GammaLutParameter {
    uint32_t             size;
    struct drm_color_lut data[GAMMALUT_MAX_SIZE];
};

struct OverScanParameter {
    uint32_t left;
    uint32_t right;
    uint32_t top;
    uint32_t bottom;
    uint32_t maxValue;
};

struct DEColorCtm {
    uint64_t matrix[12];
    uint8_t  enable;
};

struct EnhanceParameter {
    uint32_t          brightness;
    uint32_t          saturation;
    uint32_t          contrast;
    uint32_t          hue;
    uint32_t          enable;
    uint32_t          sRGBWhitePoint;
    struct DEColorCtm ctm;
};

struct FrameBufferInfo {
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t dpix;
    uint32_t dpiy;
};

struct ConnectorParameter {
    drmModeModeInfo        info;
    uint32_t               mode;
    uint32_t               pixelFormat;
    uint32_t               dataspace;
    uint32_t               priority;
    struct FrameBufferInfo fb;
};

struct ScreenParameter {
    uint8_t                   name[12];
    uint32_t                  id;

    struct ConnectorParameter connector;
    struct EnhanceParameter   enhance;
    struct OverScanParameter  overscan;
    struct GammaLutParameter  gammaLut;

    uint8_t                   reserved[124];
    uint32_t                  checksum;
};

struct Screen {
    uint32_t connectorType;
    uint32_t connectorId;
    uint32_t parameterOffset;
    uint32_t backupParameterOffset;
};

struct Header {
    uint8_t  name[12];
    uint32_t version;
};

struct DisplayParameter {
    struct Header          header;
    struct Screen          screens[MAX_SCREEN_PARAMS];
    struct ScreenParameter screenParameters[MAX_SCREEN_PARAMS];

    /* BACKUP */
    uint8_t                reserved[BACKUP_PARAM_OFFSET];
    struct ScreenParameter backupScreenParameters[MAX_SCREEN_PARAMS];
};

class displayParameter {
public:
    static const displayParameter& getInstance();
    static displayParameter& getMutableInstance();

    displayParameter(const std::string& path = DEFAULT_PARAM_PATH);
    ~displayParameter();

    /* @Param : void
     * @Return: 0: success
     *         -1: all content wrong
     *         -2: screen parameter wrong
     * @Desc  : Confirm whether the display parameter content.
     **/
    int checkDisplayParameterContent(void);

    /* @Param : void
     * @Return: 0: success
     *         -1: fail
     *          1: new file
     * @Desc  : Confirm whether the display parameter file exists and
     *          is readable and writable.
     *          If it does not exist, create one and write the default value.
     **/
    int checkDisplayParameterFile(void);

    /* @Param : displayId
     * @Param : *screen
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Read screen from file.
     **/
    int readScreen(uint32_t displayId, struct Screen *screen);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : *screenParam
     * @Return: 0: success
     *         -1: fail
     *          1: can't found type and id, you should use default value.
     * @Desc  : Read screen parameter from file.
     **/
    int readScreenParameter(uint32_t connectorType, uint32_t connectorId,
                            struct ScreenParameter *screenParam);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : screenParam
     * @Param : dirty: Select which parameters need to be updated.
     *                 @SCREEN_PARAM_DIRTY_CONNECTOR
     *                 @SCREEN_PARAM_DIRTY_ENHANCE
     *                 @SCREEN_PARAM_DIRTY_OVERSCAN
     *                 @SCREEN_PARAM_DIRTY_GAMMALUT
     *                 @SCREEN_PARAM_DIRTY_ALL
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Write screen parameter to file.
     **/
    int writeScreenParameter(uint32_t connectorType, uint32_t connectorId,
                             struct ScreenParameter screenParam,
                             uint32_t dirty = SCREEN_PARAM_DIRTY_ALL);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : *connector
     * @Return: 0: success
     *         -1: fail
     *          1: can't found type and id, you should use default value.
     * @Desc  : Read connector parameter from file.
     **/
    int readConnectorParameter(uint32_t connectorType, uint32_t connectorId,
                               struct ConnectorParameter *connector);
    /* @Param : connectorType
     * @Param : connectorId
     * @Param : connector
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Write connector parameter to file.
     **/
    int writeConnectorParameter(uint32_t connectorType, uint32_t connectorId,
                                struct ConnectorParameter connector);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : *enhance
     * @Return: 0: success
     *         -1: fail
     *          1: can't found type and id, you should use default value.
     * @Desc  : Read enhance parameter from file.
     **/
    int readEnhanceParameter(uint32_t connectorType, uint32_t connectorId,
                             struct EnhanceParameter *enhance);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : enhance
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Write enhance parameter to file.
     **/
    int writeEnhanceParameter(uint32_t connectorType, uint32_t connectorId,
                              struct EnhanceParameter enhance);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : *overscan
     * @Return: 0: success
     *         -1: fail
     *          1: can't found type and id, you should use default value.
     * @Desc  : Read overscan parameter from file.
     **/
    int readOverScanParameter(uint32_t connectorType, uint32_t connectorId,
                              struct OverScanParameter *overscan);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : overscan
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Write overscan parameter to file.
     **/
    int writeOverScanParameter(uint32_t connectorType, uint32_t connectorId,
                               struct OverScanParameter overscan);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : *gammaLut
     * @Return: 0: success
     *         -1: fail
     *          1: can't found type and id, you should use default value.
     * @Desc  : Read gammaLut parameter from file.
     **/
    int readGammaLutParameter(uint32_t connectorType, uint32_t connectorId,
                              struct GammaLutParameter *gammaLut);

    /* @Param : connectorType
     * @Param : connectorId
     * @Param : gammaLut
     * @Return: 0: success
     *         -1: fail
     * @Desc  : Write gammaLut parameter to file.
     **/
    int writeGammaLutParameter(uint32_t connectorType, uint32_t connectorId,
                               struct GammaLutParameter gammaLut);

    void dump();

private:
    const std::string mParamPath;
    static std::unique_ptr<displayParameter> mInstance;
    static std::once_flag mOnce;
};

} // namespac sunxi

#endif  /* _DISP_PARAMETER_H_ */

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

#include <gtest/gtest.h>
#include <string>
#include <fcntl.h>
#include <unistd.h>

#include "displayParameter.h"

#define INFO_TAG "[ INFO     ] "
#define GTEST_COUT std::cerr << INFO_TAG

using namespace sunxi;

#define CLEAR(x)    memset(&(x), 0, sizeof(x))
#define TEST_DISP_PARAM_PATH    "/data/displayParameter"

class SunxiDisplayParamTest : public testing::Test
{
public:
    virtual void SetUp() override {
        mMaster = std::unique_ptr<displayParameter>(new displayParameter(TEST_DISP_PARAM_PATH));

        EXPECT_NE(mMaster.get(), nullptr);

        connectorType = DRM_MODE_CONNECTOR_HDMIA;
        connectorId = 10;
    }

    virtual void TearDown() override {
        mMaster = nullptr;
    }

public:
    std::unique_ptr<displayParameter> mMaster;
    int connectorType;
    int connectorId;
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
    printf(INFO_TAG "connector.priority         : %d\n", connector.priority        );
    printf(INFO_TAG "connector.fb.width         : %d\n", connector.fb.width        );
    printf(INFO_TAG "connector.fb.height        : %d\n", connector.fb.height       );
    printf(INFO_TAG "connector.fb.dpix          : %d\n", connector.fb.dpix         );
    printf(INFO_TAG "connector.fb.dpiy          : %d\n", connector.fb.dpiy         );
}

static void dumpEnhanceParameter(struct EnhanceParameter enhance)
{
    printf(INFO_TAG "enhance.brightness         : %d\n", enhance.brightness    );
    printf(INFO_TAG "enhance.saturation         : %d\n", enhance.saturation    );
    printf(INFO_TAG "enhance.contrast           : %d\n", enhance.contrast      );
    printf(INFO_TAG "enhance.hue                : %d\n", enhance.hue           );
    printf(INFO_TAG "enhance.enable             : %d\n", enhance.enable        );
    printf(INFO_TAG "enhance.sRGBWhitePoint     : %d\n", enhance.sRGBWhitePoint);
    for (int i = 0; i < 12; i++)
        printf(INFO_TAG "enhance.ctm.matrix[%d]     : %llu\n", i, enhance.ctm.matrix[i]);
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
    printf(INFO_TAG "name                       : %s\n", screenParam.name);
    printf(INFO_TAG "id                         : %d\n", screenParam.id);
    dumpConnectorParameter(screenParam.connector);
    dumpEnhanceParameter(screenParam.enhance);
    dumpOverScanParameter(screenParam.overscan);
    dumpGammaLutParameter(screenParam.gammaLut);
}

TEST_F(SunxiDisplayParamTest, writeScreenParameter)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(screenParam);

    ret = mMaster->writeScreenParameter(connectorType, connectorId, screenParam);
    EXPECT_EQ(ret, 0);

    CLEAR(screenParam);

    ret = mMaster->writeScreenParameter(connectorType, connectorId+1, screenParam);
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, readScreenParameter)
{
    int ret;
    struct ScreenParameter screenParam;

    CLEAR(screenParam);

    ret = mMaster->readScreenParameter(connectorType, connectorId, &screenParam);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(strncmp((const char *)screenParam.name, "HDMI-A", sizeof(screenParam.name)), 0);
    EXPECT_EQ(screenParam.id, connectorId);

    ret = mMaster->readScreenParameter(connectorType, connectorId+1, &screenParam);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(strncmp((const char *)screenParam.name, "HDMI-A", sizeof(screenParam.name)), 0);
    EXPECT_EQ(screenParam.id, connectorId+1);

    dumpScreenParameter(screenParam);
}

TEST_F(SunxiDisplayParamTest, writeConnectorParameter)
{
    int ret;
    struct ConnectorParameter connector;

    CLEAR(connector);
    connector.info.clock = 14850;
    connector.info.hdisplay = 1920;
    connector.info.vdisplay = 1080;
    connector.mode = 1;
    connector.pixelFormat = 2;
    connector.dataspace = 3;
    connector.fb.width = 1280;
    connector.fb.height = 720;
    connector.fb.fps = 120;
    connector.fb.dpix = 320;
    connector.fb.dpiy = 160;

    ret = mMaster->writeConnectorParameter(connectorType, connectorId, connector);
    EXPECT_EQ(ret, 0);

    ret = mMaster->writeConnectorParameter(connectorType, connectorId+1, connector);
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, readConnectorParameter)
{
    int ret;
    struct ConnectorParameter connector;

    CLEAR(connector);

    ret = mMaster->readConnectorParameter(connectorType, connectorId, &connector);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(connector.info.clock, 14850);
    EXPECT_EQ(connector.info.hdisplay, 1920);
    EXPECT_EQ(connector.info.vdisplay, 1080);
    EXPECT_EQ(connector.mode, 1);
    EXPECT_EQ(connector.pixelFormat, 2);
    EXPECT_EQ(connector.dataspace, 3);
    EXPECT_EQ(connector.fb.width, 1280);
    EXPECT_EQ(connector.fb.height, 720);
    EXPECT_EQ(connector.fb.fps, 120);
    EXPECT_EQ(connector.fb.dpix, 320);
    EXPECT_EQ(connector.fb.dpiy, 160);

    ret = mMaster->readConnectorParameter(connectorType, connectorId+1, &connector);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(connector.info.clock, 14850);
    EXPECT_EQ(connector.info.hdisplay, 1920);
    EXPECT_EQ(connector.info.vdisplay, 1080);
    EXPECT_EQ(connector.mode, 1);
    EXPECT_EQ(connector.pixelFormat, 2);
    EXPECT_EQ(connector.dataspace, 3);
    EXPECT_EQ(connector.fb.width, 1280);
    EXPECT_EQ(connector.fb.height, 720);
    EXPECT_EQ(connector.fb.fps, 120);
    EXPECT_EQ(connector.fb.dpix, 320);
    EXPECT_EQ(connector.fb.dpiy, 160);

    dumpConnectorParameter(connector);
}

TEST_F(SunxiDisplayParamTest, writeEnhanceParameter)
{
    int ret;
    struct EnhanceParameter enhance;

    CLEAR(enhance);
    enhance.brightness = 1;
    enhance.saturation = 2;
    enhance.contrast = 3;
    enhance.hue = 4;
    enhance.enable = 1;
    enhance.sRGBWhitePoint = 6;
    for (int i = 0; i < 12; i++)
        enhance.ctm.matrix[i] = i;
    enhance.ctm.enable = 1;

    ret = mMaster->writeEnhanceParameter(connectorType, connectorId, enhance);
    EXPECT_EQ(ret, 0);

    ret = mMaster->writeEnhanceParameter(connectorType, connectorId+1, enhance);
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, readEnhanceParameter)
{
    int ret;
    struct EnhanceParameter enhance;

    CLEAR(enhance);

    ret = mMaster->readEnhanceParameter(connectorType, connectorId, &enhance);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(enhance.brightness, 1);
    EXPECT_EQ(enhance.saturation, 2);
    EXPECT_EQ(enhance.contrast, 3);
    EXPECT_EQ(enhance.hue, 4);
    EXPECT_EQ(enhance.enable, 1);
    EXPECT_EQ(enhance.sRGBWhitePoint, 6);
    for (int i = 0; i < 12; i++)
        EXPECT_EQ(enhance.ctm.matrix[i], i);
    EXPECT_EQ(enhance.ctm.enable, 1);

    ret = mMaster->readEnhanceParameter(connectorType, connectorId+1, &enhance);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(enhance.brightness, 1);
    EXPECT_EQ(enhance.saturation, 2);
    EXPECT_EQ(enhance.contrast, 3);
    EXPECT_EQ(enhance.hue, 4);
    EXPECT_EQ(enhance.enable, 1);
    EXPECT_EQ(enhance.sRGBWhitePoint, 6);
    for (int i = 0; i < 12; i++)
        EXPECT_EQ(enhance.ctm.matrix[i], i);
    EXPECT_EQ(enhance.ctm.enable, 1);

    dumpEnhanceParameter(enhance);
}

TEST_F(SunxiDisplayParamTest, writeOverScanParameter)
{
    int ret;
    struct OverScanParameter overscan;

    CLEAR(overscan);
    overscan.left = 1;
    overscan.right = 2;
    overscan.top = 3;
    overscan.bottom = 4;
    overscan.maxValue = 5;

    ret = mMaster->writeOverScanParameter(connectorType, connectorId, overscan);
    EXPECT_EQ(ret, 0);

    ret = mMaster->writeOverScanParameter(connectorType, connectorId+1, overscan);
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, readOverScanParameter)
{
    int ret;
    struct OverScanParameter overscan;

    CLEAR(overscan);

    ret = mMaster->readOverScanParameter(connectorType, connectorId, &overscan);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(overscan.left, 1);
    EXPECT_EQ(overscan.right, 2);
    EXPECT_EQ(overscan.top, 3);
    EXPECT_EQ(overscan.bottom, 4);
    EXPECT_EQ(overscan.maxValue, 5);

    ret = mMaster->readOverScanParameter(connectorType, connectorId+1, &overscan);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(overscan.left, 1);
    EXPECT_EQ(overscan.right, 2);
    EXPECT_EQ(overscan.top, 3);
    EXPECT_EQ(overscan.bottom, 4);
    EXPECT_EQ(overscan.maxValue, 5);

    dumpOverScanParameter(overscan);
}

TEST_F(SunxiDisplayParamTest, writeGammaLutParameter)
{
    int ret;
    struct GammaLutParameter gammaLut;

    CLEAR(gammaLut);
    gammaLut.size = 1;
    gammaLut.data[0].red = 1;
    gammaLut.data[0].green = 2;
    gammaLut.data[0].blue = 3;

    ret = mMaster->writeGammaLutParameter(connectorType, connectorId, gammaLut);
    EXPECT_EQ(ret, 0);

    ret = mMaster->writeGammaLutParameter(connectorType, connectorId+1, gammaLut);
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, readGammaLutParameter)
{
    int ret;
    struct GammaLutParameter gammaLut;

    CLEAR(gammaLut);

    ret = mMaster->readGammaLutParameter(connectorType, connectorId, &gammaLut);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(gammaLut.size, 1);
    EXPECT_EQ(gammaLut.data[0].red, 1);
    EXPECT_EQ(gammaLut.data[0].green, 2);
    EXPECT_EQ(gammaLut.data[0].blue, 3);

    CLEAR(gammaLut);

    ret = mMaster->readGammaLutParameter(connectorType, connectorId+1, &gammaLut);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(gammaLut.size, 1);
    EXPECT_EQ(gammaLut.data[0].red, 1);
    EXPECT_EQ(gammaLut.data[0].green, 2);
    EXPECT_EQ(gammaLut.data[0].blue, 3);

    dumpGammaLutParameter(gammaLut);
}

TEST_F(SunxiDisplayParamTest, checkDisplayParameterContent)
{
    int ret = mMaster->checkDisplayParameterContent();
    EXPECT_EQ(ret, 0);
}

TEST_F(SunxiDisplayParamTest, simulateVerifyIsWrong)
{
    int fd = open(TEST_DISP_PARAM_PATH, O_RDWR);
    EXPECT_GE(fd, 0);

    /* simulate file was written incorrectly or was damaged. */
    lseek(fd, sizeof(struct Header) + MAX_SCREEN_PARAMS * sizeof(struct Screen), SEEK_CUR);
    int ret = write(fd, "HDMI-B", 6);
    EXPECT_EQ(ret, 6);
    close(fd);

    /* test read from backup  */
    struct ScreenParameter screenParam;

    CLEAR(screenParam);

    ret = mMaster->readScreenParameter(connectorType, connectorId, &screenParam);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(strncmp((const char *)screenParam.name, "HDMI-A", sizeof(screenParam.name)), 0);
    EXPECT_EQ(screenParam.id, connectorId);

    ret = mMaster->readScreenParameter(connectorType, connectorId+1, &screenParam);
    EXPECT_EQ(ret, 0);

    EXPECT_EQ(strncmp((const char *)screenParam.name, "HDMI-A", sizeof(screenParam.name)), 0);
    EXPECT_EQ(screenParam.id, connectorId+1);

    dumpScreenParameter(screenParam);
}

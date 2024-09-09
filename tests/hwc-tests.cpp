/*
 * Copyright (C) 2024  Allwinnertech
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

#include <memory>
#include <gtest/gtest.h>

#include "LayerTest.h"
#include "HwcTestUtils.h"

using namespace sunxi;


/*
 * setenv: HWC_TEST_SAVE_BUFFER=1 to save all test buffer data
 */
bool gSaveBufferData_ = false;

/*
 * setenv: HWC_TEST_TIMEOUT=100, timeout after 100 sec.
 */
int gTestTimeoutInSec_ = 2;


#define GTEST_COUT std::cerr << "[ INFO     ] "

std::unique_ptr<LayerTestCaseLoader> LayerCaseLoader;
std::unique_ptr<LayerTestCaseLoader> LayerCaseLoader_YUV;
std::unique_ptr<LayerTestCaseLoader> LayerCaseLoader_AFBC;
std::unique_ptr<LayerTestCaseLoader> LayerCaseLoader_Premult;

static inline void waitTimeout() {
    usleep(gTestTimeoutInSec_ * 1000 * 1000);
}

class ParamLayerTest:
        public ::testing::TestWithParam<std::shared_ptr<TestCaseInfo>>
{
protected:
    virtual void SetUp() override
    {
        GTEST_COUT << "ParamLayerTest SetUp ..." << std::endl;
    }

    virtual void TearDown() override
    {
        GTEST_COUT << "ParamLayerTest TearDown ..." << std::endl;
    }

protected:

};

std::string generateTestCaseName(::testing::TestParamInfo < std::shared_ptr<TestCaseInfo> > caseinfo)
{
    return caseinfo.param->Name;
}

INSTANTIATE_TEST_CASE_P(
        TestGroup,
        ParamLayerTest,
        testing::ValuesIn(LayerCaseLoader->getTestCaseList()),
        generateTestCaseName);

TEST_P(ParamLayerTest, HWCLayerTest)
{
    const std::shared_ptr<TestCaseInfo>& info = GetParam();
    GTEST_COUT << info->Name << std::endl;

    std::unique_ptr<TestFrame> frame = TestFrame::create(info.get());
    frame->show();

    waitTimeout();
}

class ParamLayerTest_YUV : public ParamLayerTest {

};

INSTANTIATE_TEST_CASE_P(TestGroup, ParamLayerTest_YUV,
                        testing::ValuesIn(LayerCaseLoader_YUV->getTestCaseList()),
                        generateTestCaseName);

TEST_P(ParamLayerTest_YUV, HWCLayerTest_YUV)
{
    const std::shared_ptr<TestCaseInfo>& info = GetParam();
    GTEST_COUT << info->Name << std::endl;

    std::unique_ptr<TestFrame> frame = TestFrame::createYUVTestFrame(info.get());
    frame->show();

    waitTimeout();
}

class ParamLayerTest_AFBC : public ParamLayerTest {

};

INSTANTIATE_TEST_CASE_P(TestGroup, ParamLayerTest_AFBC,
                        testing::ValuesIn(LayerCaseLoader_AFBC->getTestCaseList()),
                        generateTestCaseName);

TEST_P(ParamLayerTest_AFBC, HWCLayerTest_AFBC)
{
    const std::shared_ptr<TestCaseInfo>& info = GetParam();
    GTEST_COUT << info->Name << std::endl;

    std::unique_ptr<TestFrame> frame = TestFrame::createAFBCTestFrame(info.get());
    frame->show();

    waitTimeout();
}

class ParamLayerTest_Premult: public ParamLayerTest {

};

INSTANTIATE_TEST_CASE_P(TestGroup, ParamLayerTest_Premult,
                        testing::ValuesIn(LayerCaseLoader_Premult->getTestCaseList()),
                        generateTestCaseName);

TEST_P(ParamLayerTest_Premult, HWCLayerTest_Premult)
{
    const std::shared_ptr<TestCaseInfo>& info = GetParam();
    GTEST_COUT << info->Name << std::endl;

    std::unique_ptr<TestFrame> frame = TestFrame::createPremultTestFrame(info.get());
    frame->show();

    waitTimeout();
}

static void LayerTestInit()
{
    // load test env config
    const char* env;
    env = getenv("HWC_TEST_SAVE_BUFFER");
    if (env != nullptr)
        gSaveBufferData_ = strtoul(env, nullptr, 0);
    env = getenv("HWC_TEST_TIMEOUT");
    if (env != nullptr)
        gTestTimeoutInSec_ = strtoul(env, nullptr, 0);

    LayerCaseLoader = std::make_unique<LayerTestCaseLoader>();
    LayerCaseLoader->load("cases/layer.json");

    LayerCaseLoader_YUV = std::make_unique<LayerTestCaseLoader>();
    LayerCaseLoader_YUV->load("cases/layer-yuv.json");

    LayerCaseLoader_AFBC = std::make_unique<LayerTestCaseLoader>();
    LayerCaseLoader_AFBC->load("cases/layer-afbc.json");

    LayerCaseLoader_Premult = std::make_unique<LayerTestCaseLoader>();
    LayerCaseLoader_Premult->load("cases/layer-premult.json");
}

int main(int argc, char* argv[])
{
    LayerTestInit();
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

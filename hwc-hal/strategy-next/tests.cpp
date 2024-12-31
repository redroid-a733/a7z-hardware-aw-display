/*
 * Copyright (C) 2024  Allwinnertech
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
#include "types.h"
#include "planner.h"
#include "Display.h"

namespace sunxi {

class PlaneTest : public ::testing::Test {
public:
    PlaneTest() {
        mHungarianMatch = std::make_unique<HungarianMatch>();
    }

   ~PlaneTest() override {}

    void SetUp() override {}
    void TearDown() override {}

protected:
    std::unique_ptr<HungarianMatch> mHungarianMatch;

    class TestLayer : public LayerNode {
    public:
        TestLayer(FeatureMask feature)
        {
            this->request = feature;
            this->assign = std::nullopt;
        }
    };
};

TEST_F(PlaneTest, hungarianCreateSuccess)
{
    ASSERT_NE(mHungarianMatch, nullptr);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 0);
}

TEST_F(PlaneTest, addPlaneSuccess)
{
    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), false);

    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    planes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mHungarianMatch->updatePlaneSnapshots(planes);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
}

TEST_F(PlaneTest, hungarianMatchSuccess)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAlpha);
    planes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    planes.emplace_back(2, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    mHungarianMatch->updatePlaneSnapshots(planes);

    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 1);

    std::shared_ptr<TestLayer> videoLayer =
            std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer.get()), true);

    const std::vector<LayerNode*>& result = mHungarianMatch->matchedLayers();
    EXPECT_EQ(result.size(), 2);
    EXPECT_EQ(result[0], layer.get());
    EXPECT_EQ(*result[0]->assign, 2);

    EXPECT_EQ(result[1], videoLayer.get());
    EXPECT_EQ(*result[1]->assign, 1);
}

TEST_F(PlaneTest, hungarianMatchSuccess2)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAFBD);
    planes.emplace_back(1, ePlaneFeatureAlpha);
    mHungarianMatch->updatePlaneSnapshots(planes);

    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureAlpha);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 1);

    std::shared_ptr<TestLayer> afbcLayer =
            std::make_shared<TestLayer>(ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(afbcLayer.get()), true);

    const std::vector<LayerNode*>& result = mHungarianMatch->matchedLayers();
    EXPECT_EQ(result.size(), 2);
    EXPECT_EQ(result[0], layer.get());
    EXPECT_EQ(*result[0]->assign, 1);

    EXPECT_EQ(result[1], afbcLayer.get());
    EXPECT_EQ(*result[1]->assign, 0);
}

TEST_F(PlaneTest, hungarianMatchSuccess3)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureLBC);
    planes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    mHungarianMatch->updatePlaneSnapshots(planes);

    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 0);

    std::shared_ptr<TestLayer> lbcLayer = std::make_shared<TestLayer>(ePlaneFeatureLBC);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(lbcLayer.get()), true);

    const std::vector<LayerNode*>& result = mHungarianMatch->matchedLayers();
    EXPECT_EQ(result.size(), 2);
    EXPECT_EQ(result[0], layer.get());
    EXPECT_EQ(*result[0]->assign, 1);

    EXPECT_EQ(result[1], lbcLayer.get());
    EXPECT_EQ(*result[1]->assign, 0);
}

TEST_F(PlaneTest, hungarianMatchSuccessDoubleDFS)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAlpha);
    planes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    planes.emplace_back(2, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    planes.emplace_back(3, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    planes.emplace_back(4, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);

    mHungarianMatch->updatePlaneSnapshots(planes);

    std::shared_ptr<TestLayer> layer1 = std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer1.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 1);

    std::shared_ptr<TestLayer> layer2 = std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer2.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 2);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[1]->assign), 2);

    std::shared_ptr<TestLayer> videoLayer1 =
            std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer1.get()), true);

    const std::vector<LayerNode*>& result = mHungarianMatch->matchedLayers();
    EXPECT_EQ(result.size(), 3);
    EXPECT_EQ(result[0], layer1.get());
    EXPECT_EQ(*result[0]->assign, 3);

    EXPECT_EQ(result[1], layer2.get());
    EXPECT_EQ(*result[1]->assign, 2);

    std::shared_ptr<TestLayer> videoLayer2 =
            std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer2.get()), true);

    const std::vector<LayerNode*>& result2 = mHungarianMatch->matchedLayers();
    EXPECT_EQ(result2.size(), 4);

    EXPECT_EQ(result[0], layer1.get());
    EXPECT_EQ(*result[0]->assign, 4);

    EXPECT_EQ(result[1], layer2.get());
    EXPECT_EQ(*result[1]->assign, 3);

    EXPECT_EQ(result[2], videoLayer1.get());
    EXPECT_EQ(*result[2]->assign, 2);

    EXPECT_EQ(result[3], videoLayer2.get());
    EXPECT_EQ(*result[3]->assign, 1);
}

TEST_F(PlaneTest, reservePlane)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAlpha);
    planes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    planes.emplace_back(2, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    mHungarianMatch->updatePlaneSnapshots(planes);

    // reserve an AFBD plane
    FeatureMask reserveMask = ePlaneFeatureAlpha | ePlaneFeatureAFBD;
    std::optional<PlaneIdx> reserveId = mHungarianMatch->reservePlane(reserveMask);
    EXPECT_NE(reserveId, std::nullopt);
    EXPECT_EQ(*reserveId, 1);

    // add an AFBD layer, should not use reserve channel
    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 2);

    // can't find plane for the new add layer
    std::shared_ptr<TestLayer> videoLayer =
            std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer.get()), false);

    // use the reserve plane, should success !
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer.get(), reserveId), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 2);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[1]->assign), *reserveId);
}

TEST_F(PlaneTest, hungarianMatchAfterAssignReservePlane)
{
    std::vector<PlaneInfo> planes;
    planes.emplace_back(0, ePlaneFeatureAlpha);
    planes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    planes.emplace_back(2, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    mHungarianMatch->updatePlaneSnapshots(planes);

    // reserve an AFBD plane
    FeatureMask reserveMask = ePlaneFeatureAlpha | ePlaneFeatureAFBD;
    std::optional<PlaneIdx> reserveId = mHungarianMatch->reservePlane(reserveMask);
    EXPECT_NE(reserveId, std::nullopt);
    EXPECT_EQ(*reserveId, 1);

    // add an AFBD layer, should use reserve channel
    std::shared_ptr<TestLayer> layer = std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(layer.get(), reserveId), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 1);
    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), *reserveId);

    // add the video layer success, and the first afbd layer move to the 3th plane!
    std::shared_ptr<TestLayer> videoLayer =
            std::make_shared<TestLayer>(ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    EXPECT_EQ(mHungarianMatch->tryAddLayer(videoLayer.get()), true);
    EXPECT_EQ(mHungarianMatch->matchedLayers().size(), 2);

    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[0]->assign), 2);
    EXPECT_EQ(mHungarianMatch->matchedLayers()[0], layer.get());

    EXPECT_EQ(*(mHungarianMatch->matchedLayers()[1]->assign), 1);
    EXPECT_EQ(mHungarianMatch->matchedLayers()[1], videoLayer.get());
}

class PlannerTest : public ::testing::Test {
public:
    PlannerTest()
    {
        mStrategy = std::move(createHardwareFirstStrategy());

        mConstraint.MaxSlotPerChannel = 4;
        mConstraint.MaxBandwidth = -1;
        mConstraint.Output3D = 0;
        mConstraint.Dataspace = 0;
        mConstraint.ScreenTransformMatrix = new ScreenTransform();
        mConstraint.Detector = nullptr;

        mContext.FramebufferTarget = createLayer(0xff);
        mContext.Viewport = Rect{0, 0, 1280, 720};
    }

    ~PlannerTest() override { mStrategy->release(); }

    void SetUp() override {}
    void TearDown() override {}

    std::shared_ptr<Layer> createLayer(int zpos)
    {
        std::shared_ptr<Layer> out = std::make_shared<Layer>(mLayerId++, zpos, ePlaneFeatureAFBD);
        return out;
    }

protected:
    hwc2_layer_t mLayerId = 0;
    std::unique_ptr<StrategyBase> mStrategy;
    DisplayConstraint mConstraint;
    CompositionContext mContext;
};

TEST_F(PlannerTest, strategyCreateSuccess)
{
    ASSERT_NE(mStrategy, nullptr);
}

// zero input layer should return success.
TEST_F(PlannerTest, nullInputLayer)
{
    PlanningResult output;
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 0);
}

// skip layer should fallback to client composition
TEST_F(PlannerTest, skipLayer)
{
    PlanningResult output;
    auto layer = createLayer(1);
    layer->mRequestType = HWC2::Composition::Client;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), mContext.FramebufferTarget->id());

    EXPECT_EQ(layer->compositionFromValidated(), HWC2::Composition::Client);
}

// the AFBD plane should assign to client target
TEST_F(PlannerTest, clientCompositionWhenNoAvailablePlane)
{
    PlanningResult output;
    auto layer1 = createLayer(1);
    auto layer2 = createLayer(2);

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), mContext.FramebufferTarget->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);
}

// alpha layer should assign with a plane with alpha supported
TEST_F(PlannerTest, selectCorrectPlane)
{
    PlanningResult output;
    auto layer1 = createLayer(1);
    layer1->mRequest = ePlaneFeatureAlpha;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha);

    mContext.InputLayers.insert(layer1);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());
    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
}

// alpha layer should assign with a plane with alpha supported
// AFBC  layer should assign with a plane with AFBD  supported
TEST_F(PlannerTest, clientCompositionWhenNoAvailablePlane2)
{
    PlanningResult output;
    auto layer1 = createLayer(1);
    layer1->mRequest = ePlaneFeatureAlpha;
    auto layer2 = createLayer(2);

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer2->id());
}

// reserved video plane should be seized by client target
TEST_F(PlannerTest, reservedPlaneForVideoLayer)
{
    PlanningResult output;
    auto layer1 = createLayer(1);
    auto layer2 = createLayer(2);
    auto layer3 = createLayer(3);
    layer3->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer3->mRequest = ePlaneFeatureVideo;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Client);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), mContext.FramebufferTarget->id());
}

TEST_F(PlannerTest, reservedPlaneForVideoLayer2)
{
    PlanningResult output;
    auto layer1 = createLayer(1);
    auto layer2 = createLayer(3);
    layer2->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer2->mRequest = ePlaneFeatureVideo;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer2->id());
}

TEST_F(PlannerTest, reservedPlaneForVideoLayer3)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    layer1->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer1->mRequest = ePlaneFeatureVideo;

    auto layer2 = createLayer(1);
    layer2->mRequestType = HWC2::Composition::Client;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), mContext.FramebufferTarget->id());
}

TEST_F(PlannerTest, autoSwitchToAFBDPlane)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer2->mRequest = ePlaneFeatureLBC;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureLBC);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureLineBuffer2K);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer2->id());
}

TEST_F(PlannerTest, twoLayerMergeSuccess)
{
    PlanningResult output;

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer1->mRequest = layer2->mRequest = ePlaneFeatureAlpha;
    layer1->mDisplayFrame = layer1->mSourceCrop = hwc_rect_t{0, 0, 1280, 30};
    layer2->mDisplayFrame = layer2->mSourceCrop = hwc_rect_t{0, 700, 1280, 720};

    auto layer3 = createLayer(2);
    layer3->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer3->mRequest = ePlaneFeatureVideo;
    layer3->mDisplayFrame = hwc_rect_t{0, 40, 1280, 640};

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Device);
}

TEST_F(PlannerTest, ThreeNotInterectLayerCanMergeInOnePlane)
{
    PlanningResult output;

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer1->mRequest = layer2->mRequest = ePlaneFeatureAlpha;
    layer1->mDisplayFrame = layer1->mSourceCrop = hwc_rect_t{0, 0, 1280, 30};
    layer2->mDisplayFrame = layer2->mSourceCrop = hwc_rect_t{0, 700, 1280, 720};

    auto layer3 = createLayer(2);
    layer3->mRequest = ePlaneFeatureAlpha;
    layer3->mDisplayFrame = layer3->mSourceCrop = hwc_rect_t{0, 40, 1280, 640};

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Device);
}

TEST_F(PlannerTest, shouldNotMergeWhenAlphaNotEqual)
{
    PlanningResult output;

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer1->mRequest = layer2->mRequest = ePlaneFeatureAlpha;
    layer1->mDisplayFrame = layer1->mSourceCrop = hwc_rect_t{0, 0, 1280, 30};
    layer2->mDisplayFrame = layer2->mSourceCrop = hwc_rect_t{0, 700, 1280, 720};

    auto layer3 = createLayer(2);
    layer3->mAlpha = 0.5f;
    layer3->mRequest = ePlaneFeatureAlpha;
    layer3->mDisplayFrame = layer3->mSourceCrop = hwc_rect_t{0, 40, 1280, 640};

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(2, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[1]->id(), layer2->id());
    EXPECT_EQ(output.PlaneDatas[1]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer3->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Device);
}

TEST_F(PlannerTest, layerCanOverClientTargetWhenNotIntersect)
{
    PlanningResult output;

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer1->mRequest = layer2->mRequest = ePlaneFeatureAlpha;
    layer1->mDisplayFrame = layer1->mSourceCrop = hwc_rect_t{0, 0, 1280, 30};
    layer2->mDisplayFrame = layer2->mSourceCrop = hwc_rect_t{0, 700, 1280, 720};
    layer1->mRequestType = HWC2::Composition::Client;

    auto layer3 = createLayer(2);
    layer3->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer3->mRequest = ePlaneFeatureVideo;
    layer3->mDisplayFrame = hwc_rect_t{0, 40, 1280, 640};

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer3->id());
    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), mContext.FramebufferTarget->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Device);
}

TEST_F(PlannerTest, afbcLayerTakePlaneFirst)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    layer1->mRequest = ePlaneFeatureAlpha;
    layer1->mDisplayFrame = hwc_rect_t{0, 40, 1280, 640};

    auto layer2 = createLayer(1);
    auto layer3 = createLayer(2);
    layer2->mRequest = ePlaneFeatureAFBD | ePlaneFeatureAlpha;
    layer3->mRequest = ePlaneFeatureAFBD | ePlaneFeatureAlpha;
    layer2->mDisplayFrame = layer1->mSourceCrop = hwc_rect_t{0, 0, 1280, 30};
    layer3->mDisplayFrame = layer2->mSourceCrop = hwc_rect_t{0, 700, 1280, 720};

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD | ePlaneFeatureAlpha);
    mConstraint.HardwarePlanes.emplace_back(2, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    mContext.InputLayers.insert(layer3);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 3);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer3->compositionFromValidated(), HWC2::Composition::Device);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer2->id());

    EXPECT_EQ(output.PlaneDatas[1]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer3->id());

    EXPECT_EQ(output.PlaneDatas[2]->Id, 2);
    EXPECT_EQ(output.PlaneDatas[2]->InputLayers[0]->id(), mContext.FramebufferTarget->id());
}

TEST_F(PlannerTest, supportedTFBCPlane)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer2->mRequest = ePlaneFeatureTFBD;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureTFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), layer2->id());
}

TEST_F(PlannerTest, compressClientTargetGotTheAFBDPlane)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer2->mRequest = ePlaneFeatureTFBD;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureTFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), mContext.FramebufferTarget->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);
}

TEST_F(PlannerTest, TFBCFrameBufferGotTheTFBCPlane)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    layer2->mRequest = ePlaneFeatureAlpha | ePlaneFeatureAFBD;
    mContext.FramebufferTarget->mRequest = ePlaneFeatureTFBD;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureTFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 1);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    EXPECT_EQ(output.PlaneDatas[1]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[1]->InputLayers[0]->id(), mContext.FramebufferTarget->id());
}

TEST_F(PlannerTest, AFBCWithTransform)
{
    PlanningResult output;
    auto layer1 = createLayer(0);
    layer1->mRequest = ePlaneFeatureAFBD | ePlaneFeatureAFBD_ROT;
    layer1->mTransform = HWC_TRANSFORM_ROT_90;
    mContext.FramebufferTarget->mRequest = ePlaneFeatureTFBD;

    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAFBD | ePlaneFeatureTFBD | ePlaneFeatureAFBD_ROT);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAFBD);
    mContext.InputLayers.insert(layer1);
    int err = mStrategy->perform(mConstraint, &mContext, &output);
    EXPECT_EQ(err, 0);
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(output.PlaneDatas[0]->Id, 0);
    EXPECT_EQ(output.PlaneDatas[0]->InputLayers[0]->id(), layer1->id());

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
}

class StrategyNextTest : public ::testing::Test {
public:
    StrategyNextTest() : mConstraint({}) { mPlanner = std::make_unique<LayerPlanner>(); }

    ~StrategyNextTest() override {}

    void SetUp() override
    {
        mConstraint.MaxSlotPerChannel = 4;
        mConstraint.MaxBandwidth = -1;
        mConstraint.Output3D = 0;
        mConstraint.Dataspace = 0;
        mConstraint.ScreenTransformMatrix = new ScreenTransform();
        mConstraint.Detector = nullptr;

        mContext.FramebufferTarget = createLayer(0xff);
        mContext.Viewport = Rect{0, 0, 1280, 720};
    }

    void TearDown() override {}

    std::shared_ptr<Layer> createLayer(int zpos)
    {
        std::shared_ptr<Layer> out = std::make_shared<Layer>(mLayerId++, zpos, ePlaneFeatureAFBD);
        return out;
    }

protected:
    hwc2_layer_t mLayerId = 0;
    std::unique_ptr<LayerPlanner> mPlanner;
    DisplayConstraint mConstraint;
    CompositionContext mContext;
};

TEST_F(StrategyNextTest, debugPrint)
{
    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    mContext.InputLayers.insert(layer1);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

TEST_F(StrategyNextTest, testGpuOnlyStrategy)
{
    mPlanner->setStrategy(eGPUOnly);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

//
// SharedScaler Mode testing
//
TEST_F(StrategyNextTest, testNoScalerRequired)
{
    mConstraint.SharedScaler = true;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

TEST_F(StrategyNextTest, testNoScreenScale)
{
    mConstraint.SharedScaler = false;

    auto transform = new ScreenTransform();
    transform->setScreenSize(1920, 1080);
    transform->update();
    mConstraint.ScreenTransformMatrix = transform;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

TEST_F(StrategyNextTest, testNeedScreenScale)
{
    mConstraint.SharedScaler = true;

    auto transform = new ScreenTransform();
    transform->setScreenSize(1920, 1080);
    transform->update();
    mConstraint.ScreenTransformMatrix = transform;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    auto layer2 = createLayer(1);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

TEST_F(StrategyNextTest, testVideoLayerFirst)
{
    mConstraint.SharedScaler = true;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    layer1->mSourceCrop   = hwc_rect_t{0, 0, 640, 360};
    layer1->mDisplayFrame = hwc_rect_t{0, 0, 320, 180};

    auto layer2 = createLayer(1);
    // video layer with display frame scale
    layer2->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer2->mSourceCrop   = hwc_rect_t{0, 0, 640, 360};
    layer2->mDisplayFrame = hwc_rect_t{960, 540, 1280, 720};

    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Device);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}


TEST_F(StrategyNextTest, testVideoLayerSortByZorder)
{
    mConstraint.SharedScaler = true;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD | ePlaneFeatureVideo);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    layer1->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer1->mSourceCrop   = hwc_rect_t{0, 0, 640, 360};
    layer1->mDisplayFrame = hwc_rect_t{0, 0, 320, 180};

    auto layer2 = createLayer(1);
    // video layer with display frame scale
    layer2->mPixelFormat = HAL_PIXEL_FORMAT_YV12;
    layer2->mSourceCrop   = hwc_rect_t{0, 0, 640, 360};
    layer2->mDisplayFrame = hwc_rect_t{960, 540, 1280, 720};

    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 2);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Device);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

TEST_F(StrategyNextTest, testClientTargetGotScaler)
{
    mConstraint.SharedScaler = true;

    auto transform = new ScreenTransform();
    transform->setScreenSize(1920, 1080);
    transform->update();
    mConstraint.ScreenTransformMatrix = transform;

    mPlanner->setStrategy(eHardwareFirst);
    mConstraint.HardwarePlanes.emplace_back(0, ePlaneFeatureAlpha | ePlaneFeatureAFBD);
    mConstraint.HardwarePlanes.emplace_back(1, ePlaneFeatureAlpha | ePlaneFeatureAFBD);

    auto layer1 = createLayer(0);
    layer1->mPixelFormat = HAL_PIXEL_FORMAT_YV12;

    auto layer2 = createLayer(1);
    mContext.InputLayers.insert(layer1);
    mContext.InputLayers.insert(layer2);

    PlanningResult output;
    mPlanner->advanceFrame(mConstraint, &mContext, &output);
    mPlanner->postCommit();
    EXPECT_EQ(output.PlaneDatas.size(), 1);

    EXPECT_EQ(layer1->compositionFromValidated(), HWC2::Composition::Client);
    EXPECT_EQ(layer2->compositionFromValidated(), HWC2::Composition::Client);

    std::string str;
    mPlanner->dump(str);

    printf("\n%s\n", str.c_str());
}

} // namespace sunxi

int main(int argc, char** argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

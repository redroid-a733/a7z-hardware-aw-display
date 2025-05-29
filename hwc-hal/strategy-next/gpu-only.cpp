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

#include "Debug.h"
#include "Display.h"
#include "errorcode.h"
#include "planner.h"
#include "sunxi_hwc_types.h"
#include "track-helper.h"

namespace sunxi {

// All input layer will mark as GPU composition
// For debugging purposes only
class StrategyGPUOnly : public StrategyBase {
public:
    StrategyGPUOnly()
        : StrategyBase("GPUOnly")
    { }

    int perform(const DisplayConstraint& constraint, CompositionContext* context, PlanningResult* out);
    void release();

private:
    bool featureMatch(const FeatureMask& a, const FeatureMask& r);
    void updateHardwareLimits(FeatureMask& req,
                              const std::shared_ptr<Layer>& layer, bool scale);
    bool shouldSplitLayer(const DisplayConstraint& constraint,
                          const FeatureMask& req);

   private:
    FeatureBits mGpuCompressFeature{0};
    std::unique_ptr<FrameLayerTrack> mLayerTrack;
};

bool StrategyGPUOnly::featureMatch(const FeatureMask& a, const FeatureMask& r) {
    return ((a.mask & r.mask) == r.mask) && hardwareLimitSatisfy(a, r);
}

/*
 * update the line buffer limit requirement,
 */
void StrategyGPUOnly::updateHardwareLimits(FeatureMask& req,
                                           const std::shared_ptr<Layer>& layer,
                                           bool scale) {
    // we only check linebuffer limit when scale required or compressed buffer
    req.limit.maxYuvWidth = 0;
    req.limit.maxRgbWidth = 0;
    if (scale) {
        Rect crop(layer->sourceCrop());
        int w = crop.width();
        int h = crop.height();
        int32_t rotate = static_cast<int32_t>(layer->transform());
        if (rotate & HAL_TRANSFORM_ROT_90) {
            std::swap(w, h);
        }

        if (isYuvFormat(layer)) {
            req.limit.maxYuvWidth = w;
            req.limit.maxRgbWidth = 0;
        } else {
            req.limit.maxYuvWidth = 0;
            req.limit.maxRgbWidth = w;
        }
    }

    // compressed buffer stride
    req.limit.compressedBufferStride = 0;
    if ((req.mask & ePlaneFeatureAFBD) || (req.mask & ePlaneFeatureTFBD)) {
        Rect crop(layer->sourceCrop());
        req.limit.compressedBufferStride = crop.width();
    }
}

bool StrategyGPUOnly::shouldSplitLayer(const DisplayConstraint& constraint,
                                       const FeatureMask& req) {
    if (((req.mask & ePlaneFeatureAFBD) || (req.mask & ePlaneFeatureTFBD)) &&
        (req.limit.compressedBufferStride > constraint.MaxRgbWidth))
        return true;
    if (req.mask & ePlaneFeatureVideo) {
        return ((req.limit.maxYuvWidth >= constraint.MaxYuvWidth) &&
                (req.limit.maxYuvWidth % 4 == 0));
    } else {
        return req.limit.maxRgbWidth >= constraint.MaxRgbWidth;
    }
}

int StrategyGPUOnly::perform(
        const DisplayConstraint& constraint, CompositionContext* context, PlanningResult* out)
{
    mLayerTrack = std::make_unique<FrameLayerTrack>();

    // Make all input layers as GPU composition
    for (auto& layer : context->InputLayers) {
        layer->setValidatedType(HWC2::Composition::Client);
        trackRecordInternal(0, 1.0f, 1.0f, 0, layer, HWC2::Composition::Client,
                eForceGpuComposition, mLayerTrack.get());
    }

    if (context->FramebufferTarget && context->InputLayers.size()) {
        Layer::updateFeatureMask(context->FramebufferTarget, constraint.FramebufferCompress);
        mGpuCompressFeature = context->FramebufferTarget->featureMask().mask;
        FeatureMask feature = context->FramebufferTarget->featureMask();

        // check if need to scale from framebuffer to screen
        bool scale = constraint.ScreenTransformMatrix->scaled();
        updateHardwareLimits(feature, context->FramebufferTarget, scale);
        context->FramebufferTarget->setValidatedType(HWC2::Composition::Device);

        // We first attempt to exclude the video channel; if allocation fails, we remove this
        // restriction, allowing the video channel to participate in layer allocation as well.
        uint64_t excludeFeature = ePlaneFeatureVideo;
allocate_plane:
        // find a hardware plane for client target layer
        // !(pinfo.features.mask & ePlaneFeatureVideo) --> we want a UI channel to consumer the FramebufferTarget
        // TODO: we just check the feature bits but not the hardware limits here !
        std::optional<PlaneIdx> plane;
        for (size_t i = 0; i < constraint.HardwarePlanes.size(); ++i) {
            const auto& pinfo = constraint.HardwarePlanes[i];
            if (featureMatch(pinfo.features, feature) &&
                !(pinfo.features.mask & excludeFeature)) {
                plane = pinfo.id;
                break;
            }
        }

        if (plane) {
            context->FramebufferTarget->setValidatedType(HWC2::Composition::Device);
            auto data = std::make_shared<PlaneData>();
            data->Id = *plane;
            data->InputLayers.push_back(context->FramebufferTarget);
            out->PlaneDatas.push_back(data);
            out->TotalBandwidthConsume = computeLayerMemoryFootprint(context->FramebufferTarget);
            mLayerTrack->set_totalbandwidth(out->TotalBandwidthConsume);
            trackRecordInternal(*plane, 1.0f, 1.0f, 0, context->FramebufferTarget,
                    HWC2::Composition::Device, eClientTarget, mLayerTrack.get());
        } else if (shouldSplitLayer(constraint, feature)) {
            // try split large layer into 2 planes
            std::vector<PlaneIdx> likeys;
            feature.limit.maxRgbWidth /= 2;
            feature.limit.compressedBufferStride /= 2;
            for (size_t i = 0; i < constraint.HardwarePlanes.size(); ++i) {
                const auto& pinfo = constraint.HardwarePlanes[i];
                if (featureMatch(pinfo.features, feature) &&
                    !(pinfo.features.mask & excludeFeature)) {
                    likeys.push_back(pinfo.id);
                }
            }
            if (likeys.size() >= 2) {
                auto dataL = std::make_shared<PlaneData>();
                dataL->Id = likeys[0];
                dataL->InputLayers.push_back(context->FramebufferTarget);
                dataL->SplitMode = SPLIT_LEFT_HALF;
                trackRecordInternal(dataL->Id, 1.0f, 1.0f, dataL->SplitMode,
                                    context->FramebufferTarget,
                                    HWC2::Composition::Device, eClientTarget,
                                    mLayerTrack.get());
                out->PlaneDatas.push_back(dataL);

                auto dataR = std::make_shared<PlaneData>();
                dataR->Id = likeys[1];
                dataR->InputLayers.push_back(context->FramebufferTarget);
                dataR->SplitMode = SPLIT_RIGHT_HALF;
                trackRecordInternal(dataR->Id, 1.0f, 1.0f, dataR->SplitMode,
                                    context->FramebufferTarget,
                                    HWC2::Composition::Device, eClientTarget,
                                    mLayerTrack.get());
                out->PlaneDatas.push_back(dataR);

                out->TotalBandwidthConsume =
                    computeLayerMemoryFootprint(context->FramebufferTarget);
                mLayerTrack->set_totalbandwidth(out->TotalBandwidthConsume);
            } else {
                DLOGD_IF(kTagStrategy,
                         "can't find hardware plane for split client target, "
                         "request feature: %" PRIx64,
                         mGpuCompressFeature);
            }
        } else {
            DLOGD_IF(kTagStrategy,
                     "can't find hardware plane for client target, request feature: "
                     "%" PRIx64,
                     mGpuCompressFeature);
        }

        if (!out->PlaneDatas.size()) {
            if (excludeFeature != 0) {
                // Clear the excludeFeature of ePlaneFeatureVideo,
                // So that we can use the video channel as the client target plane !!!
                excludeFeature = 0;
                DLOGD_IF(kTagStrategy, "reset excludeFeature flag and try again for client target");
                goto allocate_plane;
            } else {
                DLOGE("can't find hardware plane for client target, request feature: "
                      "%" PRIx64,
                      mGpuCompressFeature);
            }
        }
    }

    out->Track = std::move(mLayerTrack);
    return 0;
}

void StrategyGPUOnly::release() {}

std::unique_ptr<StrategyBase> createGpuOnlyStrategy()
{
    return std::make_unique<StrategyGPUOnly>();
}

} // namespace sunxi

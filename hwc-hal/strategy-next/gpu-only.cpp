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
    FeatureMask mGpuCompressFeature{0};
    std::unique_ptr<FrameLayerTrack> mLayerTrack;
};

int StrategyGPUOnly::perform(
        const DisplayConstraint& constraint, CompositionContext* context, PlanningResult* out)
{
    mLayerTrack = std::make_unique<FrameLayerTrack>();

    // Make all input layers as GPU composition
    for (auto& layer : context->InputLayers) {
        layer->setValidatedType(HWC2::Composition::Client);
        trackRecordInternal(0, 1.0f, 1.0f, layer, HWC2::Composition::Client, eForceGpuComposition,
                mLayerTrack.get());
    }

    if (context->FramebufferTarget && context->InputLayers.size()) {
        Layer::updateFeatureMask(context->FramebufferTarget, constraint.FramebufferCompress);
        mGpuCompressFeature = context->FramebufferTarget->featureMask();
        context->FramebufferTarget->setValidatedType(HWC2::Composition::Device);

        // find a hardware plane for client target layer
        std::optional<PlaneIdx> plane;
        for (size_t i = 0; i < constraint.HardwarePlanes.size(); ++i) {
            const auto& pinfo = constraint.HardwarePlanes[i];
            if ((pinfo.features & mGpuCompressFeature) && !(pinfo.features & ePlaneFeatureVideo)) {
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
            trackRecordInternal(*plane, 1.0f, 1.0f, context->FramebufferTarget,
                    HWC2::Composition::Device, eClientTarget, mLayerTrack.get());
        } else {
            DLOGE("can't find hardware plane for client target, request feature: %" PRIx64,
                    mGpuCompressFeature);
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

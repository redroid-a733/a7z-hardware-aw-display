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

#include <utility>

#include "../strategy/BandwidthMeter.h"
#include "Debug.h"
#include "Display.h"
#include "errorcode.h"
#include "planner.h"
#include "track-helper.h"

namespace sunxi {

typedef const DisplayConstraint& ConstraintType;

typedef struct ScaleFactor {
    float x = 0.0f;
    float y = 0.0f;
} ScaleFactor_t;

static ScaleFactor_t computeLayerZoomFactor(
        const std::shared_ptr<Layer>& layer, const ScreenTransform* transform);

class StrategyHardwareFirst : public StrategyBase {
public:
    StrategyHardwareFirst();
   ~StrategyHardwareFirst();

    int perform(ConstraintType constraint, CompositionContext* context, PlanningResult* out);
    void release();

private:
    static constexpr float EPSINON = 0.001;

    enum AssignRetCode {
        ASSIGN_SUCCESS,
        ASSIGN_FAILED_NO_CLIENT_TARGET_CHANNEL,
        ASSIGN_FAILED_UNKOWN,
    };

    class LayerSet;

    int initAssignment(ConstraintType constraint, CompositionContext* context);
    AssignRetCode doAssignment(ConstraintType constraint, CompositionContext* context);
    int dispatchToHardware(ConstraintType constraint, const std::shared_ptr<Layer>& layer);
    std::pair<int, std::shared_ptr<LayerSet>> dispatchToNewPlane(
            ConstraintType constraint, const std::shared_ptr<Layer>& layer);
    std::optional<size_t> mergeToPreviousPlane(
            ConstraintType constraint, const std::shared_ptr<Layer>& layer);
    int dispatchToClientTarget(const std::shared_ptr<Layer>& layer, int reason);
    void acceptAssignResult(CompositionContext* context, PlanningResult* out);
    /*
     * The priority layer should take hardware plane first.
     */
    bool priorityLayer(const std::shared_ptr<Layer>& layer);

    /*
     * record the layer composition result
     */
    void trackRecord(const LayerSet* node, const std::shared_ptr<Layer>& layer,
            HWC2::Composition composition, FallbackErrorCode code);

    static inline bool scalerRequired(const ScaleFactor_t& zoom) {
        return zoom.x != 1.0f || zoom.y != 1.0f;
    }

    static void updateHardwareLimits(FeatureMask& req, const std::shared_ptr<Layer>& layer, bool scale);
    bool shouldSplitLayer(ConstraintType constraint, const FeatureMask& req);
    bool layerSplit(ConstraintType constraint, const std::shared_ptr<Layer>& layer, LayerSet* set);

    HungarianMatch mHungarianAlgo;
    /* mReservedPlanes: reserve planes for video layer */
    /* mNeedlessPlanes: reserved planes that not using by Planning process */
    std::unordered_map<hwc2_layer_t, ReserveInfo> mReservedPlanes;
    std::unordered_map<hwc2_layer_t, ReserveInfo> mNeedlessPlanes;

    /* hardware scaler count on shared scaler mode */
    int mScalerAvailable = 0;

    std::vector<std::shared_ptr<LayerSet>> mAssignedLayers;

    BandwidthMeter mBandwidthRecord;

    // This variable will set to true when the hardware channel is exhausted
    // and GPU composition is required.
    bool mChannelExhausted;
    bool mNeedClientTarget{false};

    // Point to the Client target, if needed
    std::shared_ptr<LayerSet> mClientTarget;
    int mGpuCompositonLayerCnt;
    // keep Track of the reason for being assigned as Client composition
    std::vector<std::pair<std::shared_ptr<Layer>, int>> mClientCompositionLayers;

    // proto-buf records of every layer
    std::unique_ptr<FrameLayerTrack> mLayerTrack;
    struct Record {
        std::shared_ptr<Layer> layer;
        const LayerSet* node;
        HWC2::Composition composition;
        FallbackErrorCode code;
    };
    std::vector<std::unique_ptr<Record>> mCompositionRecord;
};

class StrategyHardwareFirst::LayerSet : public PlaneData {
public:
    LayerSet();
    LayerSet(const FeatureMask& features);
    LayerSet(const LayerSet& rhs);

    bool intersect(const std::shared_ptr<Layer>& layer) const;
    bool merge(const std::shared_ptr<Layer>& layer, ScaleFactor_t& scale);
    void insert(const std::shared_ptr<Layer>& layer, const ScaleFactor_t& scale);
    void updateDisplayRegion(hwc_rect_t region);
    void setPlaneLimits(ConstraintType constraint);

    friend class StrategyHardwareFirst;

    // invalid LayerSet for all client composition track record
    static LayerSet* sEmptyLayerSet;

private:
    /* android_pixel_format_t of the input layer on first slot */
    int mPixelFormat = 0;
    FeatureMask mLayerFeature;
    HWC2::BlendMode mBlending;
    float mPlaneAlpha = 1.0f;
    std::vector<hwc_rect_t> mDisplayRegions;
    ScaleFactor_t mScale;

    /* layer node for HungarianMatch */
    LayerNode mNode;

    bool mSplitEnabled{false};
    std::shared_ptr<LayerSet> mExtraLayerSet; // extra LayerSet for split layer
};

StrategyHardwareFirst::LayerSet* StrategyHardwareFirst::LayerSet::sEmptyLayerSet =
        new StrategyHardwareFirst::LayerSet();

StrategyHardwareFirst::LayerSet::LayerSet()
{
    Id = 0;
    initFeatureMask(mLayerFeature);
    initFeatureMask(mNode.request);
    mNode.assign = 0;
    mScale.x = mScale.y = 1.0f;
}

StrategyHardwareFirst::LayerSet::LayerSet(const FeatureMask& feature) : mLayerFeature(feature)
{
    mNode.request = feature;
    mNode.assign = std::nullopt;
    mScale.x = mScale.y = 1.0f;
}

StrategyHardwareFirst::LayerSet::LayerSet(const LayerSet& rhs) : LayerSet(rhs.mLayerFeature) {}

static inline bool rectangle_intersect(const hwc_rect_t& a, const hwc_rect_t& b)
{
    int x0, y0, x1, y1;
    int distancex, distancey;
    int sumw, sumh;

    x0 = (a.right + a.left) / 2;
    y0 = (a.bottom + a.top) / 2;
    x1 = (b.right + b.left) / 2;
    y1 = (b.bottom + b.top) / 2;

    distancex = std::abs(x0 - x1);
    distancey = std::abs(y0 - y1);

    sumw = ((a.right - a.left) + (b.right - b.left)) / 2;
    sumh = ((a.bottom - a.top) + (b.bottom - b.top)) / 2;

    return (distancex <= sumw && distancey <= sumh);
}

bool StrategyHardwareFirst::LayerSet::intersect(const std::shared_ptr<Layer>& layer) const
{
    return std::any_of(mDisplayRegions.begin(), mDisplayRegions.end(),
            [&](const auto& rect) { return rectangle_intersect(rect, layer->displayFrame()); });
}

bool StrategyHardwareFirst::LayerSet::merge(
        const std::shared_ptr<Layer>& layer, ScaleFactor_t& scale)
{
    /* only support one afbc/tfbc layer per channel */
    FeatureMask request = layer->featureMask();
    StrategyHardwareFirst::updateHardwareLimits(request, layer, scalerRequired(scale)); // update line buffer limits

    if ((request.mask != mLayerFeature.mask) || !hardwareLimitSatisfy(mLayerFeature, request) ||
            (mLayerFeature.mask & ePlaneFeatureAFBD) || (mLayerFeature.mask & ePlaneFeatureTFBD) ||
            mSplitEnabled)
        return false;

    /* not support 2 soild color layer at one channel */
    if (!InputLayers.empty()) {
        if (isSoildLayer(layer) || isSoildLayer(InputLayers[0]))
            return false;
    }

    /* alpha mode must the same */
    if (mBlending != layer->blending())
        return false;

    /* The alpha of the layer in the same channel needs to be the same */
    if (fabs(layer->alpha() - mPlaneAlpha) > EPSINON)
        return false;

    /* the format must the same in the same channel, no matter video or ui */
    if (mPixelFormat != getLayerPixelFormat(layer))
        return false;

    if ((scale.x != mScale.x) || (scale.y != mScale.y))
        return false;

    /* dispatch to new plane if yuv need scale */
    if (isYuvFormat(layer) && (scale.x != 1.0f || scale.y != 1.0f))
        return false;

    /* DO NOT share a small buffer with other layers on a hardware channel ! */
    Rect crop{layer->sourceCrop()};
    if ((mScale.x != 1.0f || mScale.y != 1.0f) && (crop.width() < 16 || crop.height() < 16)) {
        return false;
    }

    return true;
}

void StrategyHardwareFirst::LayerSet::insert(
        const std::shared_ptr<Layer>& layer, const ScaleFactor_t& scale)
{
    // Init the channel attributes on first ref
    if (InputLayers.empty()) {
        mPlaneAlpha = layer->alpha();
        mPixelFormat = getLayerPixelFormat(layer);
        mScale = scale;
        mBlending = layer->blending();
    }

    InputLayers.push_back(layer);
    mDisplayRegions.push_back(layer->displayFrame());
}

void StrategyHardwareFirst::LayerSet::updateDisplayRegion(hwc_rect_t region)
{
    mDisplayRegions.push_back(region);
}

void StrategyHardwareFirst::LayerSet::setPlaneLimits(ConstraintType constraint)
{
    if (!mNode.assign) {
        DLOGE("not assign with a plane yet, should not happen !!!");
        return;
    }
    PlaneIdx id = *mNode.assign;
    for (const PlaneInfo& info : constraint.HardwarePlanes) {
        if (info.id == id) {
            mLayerFeature.limit.maxRgbWidth = info.features.limit.maxRgbWidth;
            mLayerFeature.limit.maxYuvWidth = info.features.limit.maxYuvWidth;
            return;
        }
    }
    DLOGE("invalid plane id %d, should not happen !!!", id);
}

StrategyHardwareFirst::StrategyHardwareFirst()
    : StrategyBase("HardwareFirst-V2"), mChannelExhausted(0), mGpuCompositonLayerCnt(0)
{
}

StrategyHardwareFirst::~StrategyHardwareFirst() {}

bool StrategyHardwareFirst::priorityLayer(const std::shared_ptr<Layer>& layer)
{
    /*
     * The priority layer should take hardware plane first.
     */
    return isYuvFormat(layer) || isAfbcBuffer(layer);
}

int StrategyHardwareFirst::initAssignment(
        const DisplayConstraint& constraint, CompositionContext* context)
{
    DLOGD_IF(kTagStrategy, "initAssignment: mNeedClientTarget=%d mNeedlessPlanes.size()=%zu",
            mNeedClientTarget, mNeedlessPlanes.size());

    // Reset all layer's validated type as **Invalid**
    for (const std::shared_ptr<Layer>& layer : context->InputLayers) {
        layer->setValidatedType(HWC2::Composition::Invalid);
        Layer::updateFeatureMask(layer);
    }
    Layer::updateFeatureMask(context->FramebufferTarget, constraint.FramebufferCompress);

    mHungarianAlgo.reset();
    mHungarianAlgo.updatePlaneSnapshots(constraint.HardwarePlanes);

    mBandwidthRecord.reset();
    mBandwidthRecord.setBandwidthlimitation(constraint.MaxBandwidth);
    DLOGD_IF(kTagStrategy, "Total available bandwidth: %d", constraint.MaxBandwidth);

    mAssignedLayers.clear();
    mClientCompositionLayers.clear();

    mClientTarget = nullptr;
    mGpuCompositonLayerCnt = 0;

    mChannelExhausted = false;
    mLayerTrack = std::make_unique<FrameLayerTrack>();
    mCompositionRecord.clear();
    mCompositionRecord.reserve(context->InputLayers.size() + 1);

    // Assume only one scaler available in shared scaler mode
    mScalerAvailable = constraint.SharedScaler ? 1 : constraint.HardwarePlanes.size();

    if (mNeedClientTarget) {
        auto id = context->FramebufferTarget->id();
        if (mReservedPlanes.count(id) == 0) {
            FeatureMask feature = context->FramebufferTarget->featureMask();
            ScaleFactor_t zoom = computeLayerZoomFactor(
                    context->FramebufferTarget, constraint.ScreenTransformMatrix);
            updateHardwareLimits(feature, context->FramebufferTarget, scalerRequired(zoom));
            DLOGD_IF(kTagStrategy, "layer zoom.x=%f zoom.y=%f", zoom.x, zoom.y);
            DLOGD_IF(kTagStrategy, "plane line buffer request maxRgbWidth=%d maxYuvWidth=%d compressedBufferStride=%d", feature.limit.maxRgbWidth, feature.limit.maxYuvWidth, feature.limit.compressedBufferStride);

            // split detect function for HungarianMatch reserve plane
            bool needScale = scalerRequired(zoom);
            SplitDetectFunction splitdetect = [&](const FeatureMask& reqfet) {
                if (needScale && mScalerAvailable < 2)
                    return false;
                return shouldSplitLayer(constraint, reqfet);
            };
            DLOGD_IF(kTagStrategy, "shouldSplitLayer=%d", splitdetect(feature));

            auto info = mHungarianAlgo.reservePlane(feature, splitdetect);
            if (info) {
                mReservedPlanes.emplace(id, *info);
                DLOGD_IF(kTagStrategy,
                         "reserved plane for client target: L=%d R=%d split=%d", info->LHalfPlaneId, info->RHalfPlaneId, info->split);
                mBandwidthRecord.add(computeLayerMemoryFootprint(context->FramebufferTarget));

                if (constraint.SharedScaler) {
                    if (scalerRequired(zoom)) {
                        mScalerAvailable -= (info->split ? 2 : 1);
                        DLOGD_IF(kTagStrategy, "reserved SCALER for client target");
                    }
                }
            } else {
                DLOGE("can't reserved plane for client target !");
                DLOGE(
                    "Client Target line buffer request maxRgbWidth=%d "
                    "maxYuvWidth=%d compressedBufferStride=%d, mask=0x%" PRIx64,
                    feature.limit.maxRgbWidth, feature.limit.maxYuvWidth,
                    feature.limit.compressedBufferStride, feature.mask);
                for (auto& info : constraint.HardwarePlanes) {
                    DLOGE(
                        " Plane %d: maxRgbWidth=%d maxYuvWidth=%d "
                        "compressedBufferStride=%d, "
                        "mask=0x%" PRIx64,
                        info.id, info.features.limit.maxRgbWidth,
                        info.features.limit.maxYuvWidth,
                        info.features.limit.compressedBufferStride,
                        info.features.mask);
                }
            }
        }
    }

    /* find out the layer which need to do plane reserve */
    std::vector<std::shared_ptr<Layer>> priorityList;
    std::for_each(context->InputLayers.begin(), context->InputLayers.end(),
            [&, this](const std::shared_ptr<Layer>& layer) {
                if (priorityLayer(layer) && !mNeedlessPlanes.count(layer->id())) {
                    priorityList.push_back(layer);
                }
            });

    // order the reserved layers: video, zorder ...
    if (constraint.SharedScaler) {
        std::sort(priorityList.begin(), priorityList.end(),
                [](const std::shared_ptr<Layer>& a, const std::shared_ptr<Layer>& b) {
                    int ascore = isYuvFormat(a) ? 1 : 0;
                    int bscore = isYuvFormat(b) ? 1 : 0;
                    if (ascore == bscore)
                        return a->zOrder() < b->zOrder();
                    else
                        return ascore > bscore;
                });
    }

    std::for_each(priorityList.begin(), priorityList.end(),
            [&, this](const std::shared_ptr<Layer>& layer) {
                int scalerNeed = 0;
                if (constraint.SharedScaler) {
                    ScaleFactor_t zoom = computeLayerZoomFactor(layer, constraint.ScreenTransformMatrix);
                    if (scalerRequired(zoom) && mScalerAvailable <= 0) {
                        DLOGD_IF(kTagStrategy, "No available SCALER for reserved plane");
                        return;
                    }
                    scalerNeed = scalerRequired(zoom) ? 1 : 0;
                }
                auto info =
                        mHungarianAlgo.reservePlane(layer->featureMask(),
                                                    [&](const FeatureMask& reqfet) {
                                                        if (scalerNeed && mScalerAvailable < 2)
                                                            return false;
                                                        return shouldSplitLayer(constraint, reqfet);
                                                    });
                if (info) {
                    mScalerAvailable -= (info->split ? 2 : 1);
                    mReservedPlanes.emplace(layer->id(), *info);
                    DLOGD_IF(kTagStrategy, "reserved plane: layer %" PRId64 " L=%d R=%d", layer->id(), info->LHalfPlaneId, info->RHalfPlaneId);
                }
            });

    return 0;
}

StrategyHardwareFirst::AssignRetCode StrategyHardwareFirst::doAssignment(
        const DisplayConstraint& constraint, CompositionContext* context)
{
    // Not any InputLayers, just return success.
    if (context->InputLayers.empty()) {
        return ASSIGN_SUCCESS;
    }

    for (const std::shared_ptr<Layer>& layer : context->InputLayers) {
        int error = 0;
        int fallbackReason = 0;
        bool gpuComposition = false;

        // SurfaceFlinger has mark this layer as GPU composition,
        // set to GPU composition
        if (isSkipLayer(layer)) {
            fallbackReason = eSkipBySurfaceFlinger;
            gpuComposition = true;
            goto __assign_as_gpu_composition;
        }

        if (layer->isColorTransformEnable()) {
            fallbackReason = eColorTransformNotSupport;
            gpuComposition = true;
            goto __assign_as_gpu_composition;
        }

        // If it intersects with the previous GPU composite layer,
        // set to GPU composition
        if (mClientTarget && mClientTarget->intersect(layer)) {
            fallbackReason = eCoverByClientTarget;
            gpuComposition = true;
            goto __assign_as_gpu_composition;
        }

        // Everything seems ok !
        // Try to assign to hardware composition
        error = dispatchToHardware(constraint, layer);
        if (error == 0) {
            // Success make it as hardware composition
            continue;
        } else {
            fallbackReason = error;
            gpuComposition = true;
            mChannelExhausted |= fallbackReason == eNoFreeChannel;
        }

    __assign_as_gpu_composition:
        // If uhe bandwidth is not enough for current layer, and the Client target
        // has not been assigned yet (It means that we had not enough memory bandwidth for client
        // target). So we need to roll back and reserve the Client target first.
        if (fallbackReason == eMemoryLimit && mClientTarget == nullptr) {
            auto id = context->FramebufferTarget->id();
            if (!mReservedPlanes.count(id)) {
                // not reserved plane for client yet !
                // it means that we have not enough memory bandwidth for client target.
                DLOGW_IF(kTagStrategy, "No available bandwidth for client target");
                return ASSIGN_FAILED_NO_CLIENT_TARGET_CHANNEL;
            }
        }

        if (gpuComposition) {
            if (mClientTarget == nullptr) {
                DLOGI_IF(kTagStrategy,
                        "init layer as gpu composition, try to alloc plane for client target");

                // not reserved plane for client target yet,
                // check if we have enough memory bandwidth for the client target layer.
                auto id = context->FramebufferTarget->id();
                if (!mReservedPlanes.count(id)) {
                    size_t memoryFootprint =
                            computeLayerMemoryFootprint(context->FramebufferTarget);
                    if (mBandwidthRecord.avaliable() < memoryFootprint) {
                        DLOGW_IF(kTagStrategy, "No enought memory bandwidth for client target");
                        DLOGW_IF(kTagStrategy, "Memory bandwidth available: %zu client target: %zu", mBandwidthRecord.avaliable(), memoryFootprint);
                        /* We will not failed out here for client target! */
                        /* return ASSIGN_FAILED_NO_CLIENT_TARGET_CHANNEL; */
                    }
                    mBandwidthRecord.add(memoryFootprint);
                }

                auto [err, newplane] = dispatchToNewPlane(constraint, context->FramebufferTarget);
                if (newplane == nullptr) {
                    DLOGI_IF(kTagStrategy, "No free plane for client target");
                    return ASSIGN_FAILED_NO_CLIENT_TARGET_CHANNEL;
                }
                mClientTarget = newplane;
                mClientTarget->mDisplayRegions.clear();
            }

            dispatchToClientTarget(layer, fallbackReason);
            mGpuCompositonLayerCnt++;
        }
    }

    return ASSIGN_SUCCESS;
}

// The zoom factor is the target window size to the source window size
static ScaleFactor_t computeLayerZoomFactor(
        const std::shared_ptr<Layer>& layer, const ScreenTransform* transform)
{
    ScaleFactor_t zoom;
    if (!layer || isSoildLayer(layer)) {
        zoom.x = 1.0f;
        zoom.y = 1.0f;
        return zoom;
    }

    Rect dst = transform->transform(Rect(layer->displayFrame()));

    Rect src(layer->sourceCrop());
    int src_width = src.width();
    int src_height = src.height();
    int32_t rotate = static_cast<int32_t>(layer->transform());
    if (rotate & HAL_TRANSFORM_ROT_90) {
        std::swap(src_width, src_height);
    }

    int dst_width = dst.width();
    if (src_width == 0 || src_width == 1)
        zoom.x = 1.0f;
    else
        zoom.x = ((float)dst_width) / ((float)src_width);

    int dst_height = dst.height();
    if (src_height == 0 || src_height == 1)
        zoom.y = 1.0f;
    else
        zoom.y = ((float)dst_height) / ((float)src_height);

    return zoom;
}

std::optional<size_t> StrategyHardwareFirst::mergeToPreviousPlane(
        ConstraintType constraint, const std::shared_ptr<Layer>& layer)
{
    // Find the lowest channel which has not intersect with this layer.
    size_t lowestNotIntersectPos = SIZE_MAX;
    for (int index = mAssignedLayers.size() - 1; index >= 0; --index) {
        const auto& p = mAssignedLayers[index];
        if (p->intersect(layer))
            break;
        lowestNotIntersectPos = index;
    }

    // Find the lowest match channle
    ScaleFactor_t zoom = computeLayerZoomFactor(layer, constraint.ScreenTransformMatrix);
    size_t matchIndex = lowestNotIntersectPos;
    while (matchIndex < mAssignedLayers.size()) {
        const auto& p = mAssignedLayers[matchIndex];
        if ((p->InputLayers.size() < constraint.MaxSlotPerChannel) && p->merge(layer, zoom)) {
            break;
        }
        ++matchIndex;
    }

    if (matchIndex == SIZE_MAX || matchIndex == mAssignedLayers.size()) {
        return std::nullopt;
    }

    // wow, merge success !!!
    mAssignedLayers[matchIndex]->insert(layer, zoom);
    trackRecord(mAssignedLayers[matchIndex].get(), layer, HWC2::Composition::Device, eHardwareLayer);

    return std::optional<size_t>{matchIndex};
}

/*
 * update the line buffer limit requirement,
 */
void StrategyHardwareFirst::updateHardwareLimits(
        FeatureMask& req, const std::shared_ptr<Layer>& layer, bool scale)
{
    // we only check linebuffer limit when scale required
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

bool StrategyHardwareFirst::shouldSplitLayer(ConstraintType constraint, const FeatureMask& req) {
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

bool StrategyHardwareFirst::layerSplit(ConstraintType constraint,
                                       const std::shared_ptr<Layer>& layer,
                                       LayerSet* set) {
    if (shouldSplitLayer(constraint, set->mNode.request)) {
        if (isYuvFormat(layer)) {
            set->mNode.request.limit.maxYuvWidth /= 2;
            set->mNode.request.limit.compressedBufferStride /= 2;
            set->mSplitEnabled = true;
            set->mExtraLayerSet = std::make_shared<LayerSet>(*set);
            set->SplitMode = SPLIT_LEFT_HALF;
            set->mExtraLayerSet->SplitMode = SPLIT_RIGHT_HALF;
            set->mExtraLayerSet->mNode = set->mNode;
            return true;
        } else {
            set->mNode.request.limit.maxRgbWidth /= 2;
            set->mNode.request.limit.compressedBufferStride /= 2;
            set->mSplitEnabled = true;
            set->mExtraLayerSet = std::make_shared<LayerSet>(*set);
            set->SplitMode = SPLIT_LEFT_HALF;
            set->mExtraLayerSet->SplitMode = SPLIT_RIGHT_HALF;
            set->mExtraLayerSet->mNode = set->mNode;
            return true;
        }
    }
    return false;
}

static inline bool isReserveSplitPlanes(const std::optional<ReserveInfo>& reserve)
{
    return (reserve && reserve->split);
}

std::pair<int, std::shared_ptr<StrategyHardwareFirst::LayerSet>>
StrategyHardwareFirst::dispatchToNewPlane(
        ConstraintType constraint, const std::shared_ptr<Layer>& layer)
{
    auto id = layer->id();
    std::optional<ReserveInfo> reservePlanes;
    std::optional<PlaneIdx> target;

    if (mReservedPlanes.count(id)) {
        reservePlanes = mReservedPlanes[id];
        target = mReservedPlanes[id].LHalfPlaneId;
        mReservedPlanes.erase(id);
    }

    // Check hardware scaler available when shared scaler enabled.
    // Note: We only check the scaler available count on non-reserved-planes,
    //       Because we will reserve the scaler along with the hardware plane if need.
    ScaleFactor_t zoom = computeLayerZoomFactor(layer, constraint.ScreenTransformMatrix);
    int need = 0;
    if (constraint.SharedScaler && scalerRequired(zoom)) {
        if (!reservePlanes && (mScalerAvailable <= 0)) {
            return std::pair<int, std::shared_ptr<LayerSet>>(eNoAvailableScaler, nullptr);
        }
        need = reservePlanes ? 0 : 1;
    }

    std::shared_ptr<LayerSet> newplane = std::make_shared<LayerSet>(layer->featureMask());
    updateHardwareLimits(newplane->mNode.request, layer, scalerRequired(zoom));
    DLOGD_IF(kTagStrategy, "layer zoom.x=%f zoom.y=%f", zoom.x, zoom.y);
    DLOGD_IF(kTagStrategy, "plane line buffer request maxRgbWidth=%d maxYuvWidth=%d, compressedBufferStride=%d",
            newplane->mNode.request.limit.maxRgbWidth, newplane->mNode.request.limit.maxYuvWidth, newplane->mNode.request.limit.compressedBufferStride);

    if (!isReserveSplitPlanes(reservePlanes)) {
        if (mHungarianAlgo.tryAddLayer(&newplane->mNode, target)) {
            mScalerAvailable -= need;
            newplane->insert(layer, zoom);
            newplane->setPlaneLimits(constraint);
            return std::pair<int, std::shared_ptr<LayerSet>>(0, newplane);
        }
    }

    // can split layer into two planes ?
    // 1. we will not split layer in shared scaler mode
    // 2. we will not split layer when layer without scale required
    if ((!constraint.SharedScaler || isReserveSplitPlanes(reservePlanes)) &&
        layerSplit(constraint, layer, newplane.get())) {
        DLOGD_IF(kTagStrategy, "split plane[L] line buffer request maxRgbWidth=%d maxYuvWidth=%d",
                newplane->mNode.request.limit.maxRgbWidth,
                newplane->mNode.request.limit.maxYuvWidth);
        DLOGD_IF(kTagStrategy, "split plane[R] line buffer request maxRgbWidth=%d maxYuvWidth=%d",
                newplane->mExtraLayerSet->mNode.request.limit.maxRgbWidth,
                newplane->mExtraLayerSet->mNode.request.limit.maxYuvWidth);
        if (mHungarianAlgo.tryAddSplitLayer(
                    &newplane->mNode, &newplane->mExtraLayerSet->mNode, reservePlanes)) {
            newplane->insert(layer, zoom);
            newplane->setPlaneLimits(constraint);
            return std::pair<int, std::shared_ptr<LayerSet>>(0, newplane);
        }
    }

    auto err = mHungarianAlgo.freePlaneSnapshotCount() ? eNoSuitablePlane : eNoFreeChannel;
    return std::pair<int, std::shared_ptr<LayerSet>>(err, nullptr);
}

int StrategyHardwareFirst::dispatchToHardware(
        ConstraintType constraint, const std::shared_ptr<Layer>& layer)
{
    bool soildLayer = isSoildLayer(layer);

    if (!soildLayer && layer->bufferHandle() == 0) {
        DLOGD_IF(kTagStrategy, "null buffer_handle_t");
        return eNullBufferHandle;
    }

    // Check memory bandwidth limit
    size_t memoryFootprint = computeLayerMemoryFootprint(layer);
    DLOGD_IF(kTagStrategy, "bandwidth limit: available %zu, request %zu",
            mBandwidthRecord.avaliable(), memoryFootprint);
    if (mBandwidthRecord.avaliable() < memoryFootprint) {
        return eMemoryLimit;
    }

    // Check whether can handle by hardware
    if (constraint.Detector != nullptr) {
        int error = constraint.Detector->capable(layer);
        if (error != 0) {
            if ((error == eTransformError) && isYuvFormat(layer) && isAfbcBuffer(layer)) {
                // special case for compressed yuv buffer, try DE online rotation
                DLOGD_IF(kTagStrategy, "continue for DE online rotation");
            } else {
                DLOGD_IF(kTagStrategy, "Hardware not capable: %d", error);
                return error;
            }
        }
    }

    // lowest hw pipe not support alpha
    if (mAssignedLayers.size() == 0 && (fabs(layer->alpha() - 1.0f) > EPSINON)) {
        DLOGD_IF(kTagStrategy, "layer %d not support alpha", layer->zOrder());
        // TODO: modify the errorcode.
        return eNotSupportFormat;
    }

    auto merge = mergeToPreviousPlane(constraint, layer);
    if (merge) {
        mBandwidthRecord.add(memoryFootprint);
        DLOGD_IF(kTagStrategy, "layer-%" PRId64 " merge to zOrder-%zu", layer->id(), *merge);
        return 0;
    }

    auto [err, newplane] = dispatchToNewPlane(constraint, layer);
    if (newplane) {
        mBandwidthRecord.add(memoryFootprint);
        mAssignedLayers.push_back(newplane);
        trackRecord(newplane.get(), layer, HWC2::Composition::Device, eHardwareLayer);
    }

    return err;
}

int StrategyHardwareFirst::dispatchToClientTarget(const std::shared_ptr<Layer>& layer, int reason)
{
    assert(mClientTarget != nullptr);

    // Just store the displayFrame, So that we can use this
    // to identify the region covered by client target.
    mClientTarget->updateDisplayRegion(layer->displayFrame());
    mClientCompositionLayers.emplace_back(std::make_pair(layer, reason));
    trackRecord(nullptr, layer, HWC2::Composition::Client, static_cast<FallbackErrorCode>(reason));
    return 0;
}

void StrategyHardwareFirst::acceptAssignResult(CompositionContext* context, PlanningResult* out)
{
    // the client target always on the top
    if (mClientTarget) {
        trackRecord(mClientTarget.get(), context->FramebufferTarget, HWC2::Composition::Device,
                eClientTarget);
        mAssignedLayers.push_back(std::move(mClientTarget));
    }

    std::for_each(mAssignedLayers.begin(), mAssignedLayers.end(),
            [&](const std::shared_ptr<LayerSet>& s) {
                s->Id = *s->mNode.assign;
                std::for_each(s->InputLayers.begin(), s->InputLayers.end(),
                        [](const std::shared_ptr<Layer>& layer) {
                            layer->setValidatedType(isSoildLayer(layer)
                                                            ? HWC2::Composition::SolidColor
                                                            : HWC2::Composition::Device);
                        });
                out->PlaneDatas.push_back(s);
                if (s->mSplitEnabled) {
                    // add extra PlaneData in PlanningResult for split layer mode
                    s->mExtraLayerSet->insert(s->InputLayers[0], s->mScale);
                    s->mExtraLayerSet->Id = *s->mExtraLayerSet->mNode.assign;
                    out->PlaneDatas.push_back(s->mExtraLayerSet);
                }
                out->PresentVideo |= (s->mLayerFeature.mask & ePlaneFeatureVideo) != 0;
            });

    // mark client composition layer
    std::for_each(mClientCompositionLayers.begin(), mClientCompositionLayers.end(),
            [](std::pair<std::shared_ptr<Layer>, int>& item) {
                item.first->setValidatedType(HWC2::Composition::Client);
            });

    // write layer track for debug
    std::for_each(mCompositionRecord.begin(), mCompositionRecord.end(),
            [&](const std::unique_ptr<Record>& r) {
                const LayerSet* n = r->node ? r->node : LayerSet::sEmptyLayerSet;
                trackRecordInternal(n->Id, n->mScale.x, n->mScale.y, n->SplitMode, r->layer,
                        r->composition, r->code, mLayerTrack.get());
            });
    mCompositionRecord.clear();

    mLayerTrack->set_totalbandwidth(mBandwidthRecord.getCurrentBandwidth());

    out->Track = std::move(mLayerTrack);
    out->TotalBandwidthConsume = mBandwidthRecord.getCurrentBandwidth();
}

int StrategyHardwareFirst::perform(
        const DisplayConstraint& constraint, CompositionContext* context, PlanningResult* out)
{
    DLOGD_IF(kTagStrategy, "Assign start >>>>");

    /* assume we don't need client target */
    mNeedClientTarget = false;
    mReservedPlanes.clear();
    mNeedlessPlanes.clear();

    // Try up to 100 times, if it fails, skip this frame
    int timeout = 100;

    while (true) {
        initAssignment(constraint, context);

        AssignRetCode error = doAssignment(constraint, context);

        if (error == ASSIGN_SUCCESS) {
            if (mChannelExhausted && !mReservedPlanes.empty()) {
                mNeedlessPlanes.merge(mReservedPlanes);
                mReservedPlanes.clear();
                // The UI channel has been runs out of, but there still reserved YUV channel not
                // used, reduce the reserved yuv channel, so that we can use it for rgb layer. We
                // has a new hardware channel, reset and perform another assignment.
                mChannelExhausted = false;
                // DO NOT reset mNeedClientTarget here, which will let to dead loop with
                // testcase: reservedPlaneForVideoLayer
                // mNeedClientTarget = false;
                DLOGD_IF(kTagStrategy, "Reduce YUV reserved plane and try again");
                continue;
            }

            // Wow, Assign finish!
            break;
        } else if (error == ASSIGN_FAILED_NO_CLIENT_TARGET_CHANNEL) {
            if (timeout-- == 0) {
                DLOGE("Layers assign failed with endless loop, why ???");
                break;
            }
            // If the mNeedClientTarget is already true, it means we have in dead loop!
            // So, we just let it crash!
            assert(mNeedClientTarget == false);
            mNeedClientTarget = true;
            // clear the mReservedPlanes so that we can reserved the video layer
            // and try again while mNeedClientTarget = true.
            mReservedPlanes.clear();
            DLOGD_IF(kTagStrategy, "Reserved Client target and try again");
            continue;
        } else {
            DLOGE("Failed with unknow error");
            return -1;
        }
    }

    acceptAssignResult(context, out);
    DLOGD_IF(kTagStrategy, "Assign finish <<<<");

    return timeout == 0 ? -ETIMEDOUT : 0;
}

void StrategyHardwareFirst::release()
{
    mHungarianAlgo.reset();

    mClientTarget = nullptr;
    mClientCompositionLayers.clear();
    mReservedPlanes.clear();
    mAssignedLayers.clear();
}

void StrategyHardwareFirst::trackRecord(const LayerSet* node, const std::shared_ptr<Layer>& layer,
        HWC2::Composition composition, FallbackErrorCode code)
{
    std::unique_ptr<Record> record = std::make_unique<Record>();
    record->node = node;
    record->layer = layer;
    record->composition = composition;
    record->code = code;
    mCompositionRecord.push_back(std::move(record));

    // record the split plane
    if (node && node->mExtraLayerSet)
        trackRecord(node->mExtraLayerSet.get(), layer, composition, code);
}

std::unique_ptr<StrategyBase> createHardwareFirstStrategy()
{
    return std::make_unique<StrategyHardwareFirst>();
}

} // namespace sunxi

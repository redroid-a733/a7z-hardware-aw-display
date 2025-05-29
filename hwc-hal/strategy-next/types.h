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

#ifndef SUNXI_DRM_HWC_TYPES_H_
#define SUNXI_DRM_HWC_TYPES_H_

#include <stdint.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "Feature.h"
#include "PlaneInfo.h"

namespace sunxi {

struct LayerNode;

struct PlaneSnapshot {
    PlaneInfo info;
    /* the pointer of this planes's owner */
    std::optional<LayerNode*> owner;

    /* reserve this plane for special layer */
    bool reserve{false};

    PlaneSnapshot(const PlaneInfo& in);
};

class Layer;

struct LayerNode {
    FeatureMask request;
    std::optional<PlaneIdx> assign;
};

struct ReserveInfo {
    PlaneIdx LHalfPlaneId;
    PlaneIdx RHalfPlaneId;
    bool split;
};

using SplitDetectFunction = std::function<bool(const FeatureMask&)>;

class HungarianMatch {
public:
    HungarianMatch();

    void reset();
    void updatePlaneSnapshots(const std::vector<PlaneInfo>& planes);
    const std::vector<LayerNode*>& matchedLayers();
    bool tryAddLayer(LayerNode* layer, std::optional<PlaneIdx> target = std::nullopt);
    bool tryAddSplitLayer(LayerNode* layerLH, LayerNode* layerRH, std::optional<ReserveInfo> reservePlanes = std::nullopt);
    std::optional<ReserveInfo> reservePlane(
            const FeatureMask& mask, SplitDetectFunction splitDetect);
    size_t freePlaneSnapshotCount() const;

private:
    static bool featureMatch(const FeatureMask& a, const FeatureMask& r);
    int planeSnapshotAvailableCount() const;
    PlaneSnapshot* findFreePlaneSnapshot(const FeatureMask& mask);
    PlaneSnapshot* editPlaneSnapshot(PlaneIdx id);
    /*
     * Add an additional param 'extra LayerNode' to support the splitting layer match,
     * We will split the 4k layer into left and right half-images.
     */
    bool hungarian(LayerNode* layer, LayerNode* extra = nullptr);
    static bool find(
            LayerNode* layer, std::vector<PlaneSnapshot>& snapshots, std::vector<int>& hit);
    void bindLayerToPlaneSnapshot(PlaneSnapshot* snapshot, LayerNode* layer);

private:
    std::vector<LayerNode*> mMatchedLayers;
    std::vector<PlaneSnapshot> mSnapshots;
};

} // namespace sunxi

#endif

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
#include <memory>
#include <optional>
#include <vector>
#include "Feature.h"

namespace sunxi {

typedef uint32_t PlaneIdx;

struct PlaneInfo {
    PlaneIdx id;
    FeatureMask features;

    PlaneInfo(PlaneIdx id, FeatureMask f);
};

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

class HungarianMatch {
public:
    HungarianMatch();

    void reset();
    void updatePlaneSnapshots(const std::vector<PlaneInfo>& planes);
    const std::vector<LayerNode*>& matchedLayers();
    bool tryAddLayer(LayerNode* layer, std::optional<PlaneIdx> target = std::nullopt);
    std::optional<PlaneIdx> reservePlane(FeatureMask mask);
    size_t freePlaneSnapshotCount() const;

private:
    static bool featureMatch(FeatureMask a, FeatureMask r);
    int planeSnapshotAvailableCount() const;
    PlaneSnapshot* findFreePlaneSnapshot(FeatureMask mask);
    PlaneSnapshot* editPlaneSnapshot(PlaneIdx id);
    bool hungarian(LayerNode* layer);
    static bool find(
            LayerNode* layer, std::vector<PlaneSnapshot>& snapshots, std::vector<int>& hit);

private:
    std::vector<LayerNode*> mMatchedLayers;
    std::vector<PlaneSnapshot> mSnapshots;
};

} // namespace sunxi

#endif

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

#include <algorithm>

#include "types.h"

namespace sunxi {

PlaneSnapshot::PlaneSnapshot(const PlaneInfo& in) : info(in) {}

PlaneInfo::PlaneInfo(PlaneIdx id, FeatureMask f)
{
    this->id = id;
    this->features = f;
}

HungarianMatch::HungarianMatch() = default;

void HungarianMatch::reset()
{
    mSnapshots.clear();
    mMatchedLayers.clear();
}

void HungarianMatch::updatePlaneSnapshots(const std::vector<PlaneInfo>& planes)
{
    mSnapshots.clear();
    mSnapshots.reserve(planes.size());
    for (auto& p : planes) mSnapshots.emplace_back(p);
}

const std::vector<LayerNode*>& HungarianMatch::matchedLayers()
{
    return mMatchedLayers;
}

int HungarianMatch::planeSnapshotAvailableCount() const
{
    int sum = 0;
    for (const auto& s : mSnapshots) {
        if (!s.owner && !s.reserve)
            sum++;
    }
    return sum;
}

PlaneSnapshot* HungarianMatch::editPlaneSnapshot(PlaneIdx id)
{
    for (size_t i = 0; i < mSnapshots.size(); ++i) {
        if (mSnapshots[i].info.id == id) {
            return &mSnapshots[i];
        }
    }
    return nullptr;
}

std::optional<PlaneIdx> HungarianMatch::reservePlane(FeatureMask mask)
{
    PlaneSnapshot* snapshot = findFreePlaneSnapshot(mask);
    if (snapshot) {
        snapshot->reserve = true;
        return std::optional<PlaneIdx>{snapshot->info.id};
    }
    return std::nullopt;
}

size_t HungarianMatch::freePlaneSnapshotCount() const
{
    return planeSnapshotAvailableCount();
}

bool HungarianMatch::featureMatch(FeatureMask a, FeatureMask r)
{
    return (a & r) == r;
}

PlaneSnapshot* HungarianMatch::findFreePlaneSnapshot(FeatureMask mask)
{
    size_t index = 0;
    std::optional<size_t> found;

    for (auto& s : mSnapshots) {
        if (!s.owner && !s.reserve && featureMatch(s.info.features, mask)) {
            if (!found || mSnapshots[*found].info.features > s.info.features) {
                found = index;
            }
        }
        index++;
    }

    return found ? &mSnapshots[*found] : nullptr;
}

bool HungarianMatch::tryAddLayer(LayerNode* layer, std::optional<PlaneIdx> target)
{
    if (target) {
        /* edit the target plane directly, if we have specified the reserve palne index */
        PlaneSnapshot* t = editPlaneSnapshot(*target);
        if (t->owner || !t->reserve) {
            return false;
        }
        /*
         * Reset the reserve flag !
         * So that we can join hungarian matching after assign a layer.
         */
        t->reserve = false;
        layer->assign = t->info.id;
        mMatchedLayers.push_back(layer);
        t->owner = layer;
        return true;
    }

    /* when no any free plane, just return failure! */
    if (planeSnapshotAvailableCount() == 0)
        return false;

    PlaneSnapshot* found = findFreePlaneSnapshot(layer->request);
    if (found) {
        layer->assign = found->info.id;
        mMatchedLayers.push_back(layer);
        found->owner = layer;
        return true;
    }

    return hungarian(layer);
}

bool HungarianMatch::find(
        LayerNode* layer, std::vector<PlaneSnapshot>& snapshots, std::vector<int>& hit)
{
    for (size_t i = 0; i < snapshots.size(); ++i) {
        if (featureMatch(snapshots[i].info.features, layer->request) && !snapshots[i].reserve &&
                !hit[i]) {
            hit[i] = 1;
            if (!snapshots[i].owner || find(*snapshots[i].owner, snapshots, hit)) {
                snapshots[i].owner = layer;
                return true;
            }
        }
    }

    return false;
}

bool HungarianMatch::hungarian(LayerNode* layer)
{
    std::vector<LayerNode*> layers;
    layers.reserve(mMatchedLayers.size() + 1);
    layers.assign(mMatchedLayers.begin(), mMatchedLayers.end());
    layers.push_back(layer);

    std::vector<PlaneSnapshot> snapshots;
    snapshots.reserve(mSnapshots.size());
    snapshots.assign(mSnapshots.begin(), mSnapshots.end());
    std::for_each(snapshots.begin(), snapshots.end(), [](PlaneSnapshot& s) { s.owner.reset(); });

    int found = 0;
    for (size_t i = 0; i < layers.size(); ++i) {
        std::vector<int> hit(snapshots.size(), 0);
        if (find(layers[i], snapshots, hit))
            found++;
    }

    if (found == layers.size()) {
        // update PlaneIdx of all matched layers
        std::for_each(snapshots.begin(), snapshots.end(), [](PlaneSnapshot& s) {
            if (s.owner) {
                (*s.owner)->assign = s.info.id;
            }
        });
        mSnapshots.swap(snapshots);
        mMatchedLayers.swap(layers);
        return true;
    }

    return false;
}

} // namespace sunxi

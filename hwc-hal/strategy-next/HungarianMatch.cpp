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

std::optional<ReserveInfo> HungarianMatch::reservePlane(
        const FeatureMask& mask, SplitDetectFunction splitDetect)
{
    PlaneSnapshot* snapshot = findFreePlaneSnapshot(mask);
    if (snapshot) {
        snapshot->reserve = true;

        ReserveInfo info;
        info.LHalfPlaneId = snapshot->info.id;
        info.RHalfPlaneId = 0;
        info.split = false;
        return info;
    }

    if (splitDetect(mask)) {
        FeatureMask newmask = mask;
        newmask.limit.maxRgbWidth /= 2;
        newmask.limit.maxYuvWidth /= 2;
        newmask.limit.compressedBufferStride /= 2;

        int i = 0;
        PlaneSnapshot* snapshots[2];
        while (i < 2) {
            snapshots[i] = findFreePlaneSnapshot(newmask);
            if (!snapshots[i])
                break;
            snapshots[i]->reserve = true;
            i++;
        }

        if (i == 2) {
            ReserveInfo info;
            info.LHalfPlaneId = snapshots[0]->info.id;
            info.RHalfPlaneId = snapshots[1]->info.id;
            info.split = true;
            return info;
        }

        // release the palne when failed out !
        for (int c = 0; c < i; c++) {
            snapshots[c]->reserve = false;
        }
    }
    return std::nullopt;
}

size_t HungarianMatch::freePlaneSnapshotCount() const
{
    return planeSnapshotAvailableCount();
}

bool HungarianMatch::featureMatch(const FeatureMask& a, const FeatureMask& r)
{
    return ((a.mask & r.mask) == r.mask) && hardwareLimitSatisfy(a, r);
}

PlaneSnapshot* HungarianMatch::findFreePlaneSnapshot(const FeatureMask& mask)
{
    size_t index = 0;
    std::optional<size_t> found;

    for (auto& s : mSnapshots) {
        if (!s.owner && !s.reserve && featureMatch(s.info.features, mask)) {
            if (!found || mSnapshots[*found].info.features.mask > s.info.features.mask) {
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
        if (!featureMatch(t->info.features, layer->request)) {
            /*
             * if the reserved plane is not satisfy with this layer,
             * clear the reserve flag, so that we can reuse it on the following process.
             */
            t->reserve = false;
            return false;
        }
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

void HungarianMatch::bindLayerToPlaneSnapshot(PlaneSnapshot* snapshot, LayerNode* layer)
{
    layer->assign = snapshot->info.id;
    mMatchedLayers.push_back(layer);
    snapshot->owner = layer;
    snapshot->reserve = false;
}

bool HungarianMatch::tryAddSplitLayer(
        LayerNode* layerLH, LayerNode* layerRH, std::optional<ReserveInfo> reservePlanes)
{
    if (reservePlanes && reservePlanes->split) {
        PlaneSnapshot* lh = editPlaneSnapshot(reservePlanes->LHalfPlaneId);
        PlaneSnapshot* rh = editPlaneSnapshot(reservePlanes->RHalfPlaneId);

        // reservePlanes are busy, just failed out !
        if ((lh->owner || !lh->reserve) || (rh->owner || !rh->reserve))
            return false;

        bindLayerToPlaneSnapshot(lh, layerLH);
        bindLayerToPlaneSnapshot(rh, layerRH);
        return true;
    }

    /* when no any free plane, just return failure! */
    if (planeSnapshotAvailableCount() < 2)
        return false;

    PlaneSnapshot* snapshotLH = findFreePlaneSnapshot(layerLH->request);
    if (snapshotLH) {
        // assign the owner first, so that we can find another snapshot for layerRH
        snapshotLH->owner = layerLH;

        PlaneSnapshot* snapshotRH = findFreePlaneSnapshot(layerRH->request);
        if (snapshotRH) {
            bindLayerToPlaneSnapshot(snapshotLH, layerLH);
            bindLayerToPlaneSnapshot(snapshotRH, layerRH);
            return true;
        }

        // free the LH snapshot on failure, and fallback to hungarian(LH, RH)
        snapshotLH->owner = std::nullopt;
    }

    return hungarian(layerLH, layerRH);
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

bool HungarianMatch::hungarian(LayerNode* layer, LayerNode* extra)
{
    std::vector<LayerNode*> layers;
    layers.reserve(mMatchedLayers.size() + 1);
    layers.assign(mMatchedLayers.begin(), mMatchedLayers.end());
    layers.push_back(layer);

    if (extra)
        layers.push_back(extra);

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

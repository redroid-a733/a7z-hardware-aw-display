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

#ifndef SUNXI_HWC3_PLANNER_H_
#define SUNXI_HWC3_PLANNER_H_

#include <layer.pb.h>
#include <mutex>
#include <unordered_map>

#include "CompressBuffer.h"
#include "Layer.h"
#include "ScreenTransform.h"
#include "sunxi_hwc_types.h"
#include "types.h"

namespace sunxi {

struct CompositionContext;

enum StrategyType {
    /*
     * All layers are GPU composition,
     * for debugging or other purposes
     */
    eGPUOnly = 0x01,

    /*
     * Make the layer use hardware composite first,
     * and if the hardware can't support it, take the GPU composite.
     */
    eHardwareFirst = 0x02,

    /*
     * Top layer first for bandwidth stress test purposes.
     */
    eTopLayerFirst = 0x03,
};

struct DisplayConstraint {

    std::vector<PlaneInfo> HardwarePlanes;
    int MaxSlotPerChannel;

    // Max bandwidth of current frame, in Bytes.
    int MaxBandwidth;

    // Indicate whether it is currently 3D output
    // Only for HDMI device
    bool Output3D;

    // indicate in hdr or sdr mode
    int Dataspace;

    // compress type of client target
    FeatureBits FramebufferCompress;

    // Transform from framebuffer space to screen spac,
    // We need this matrix to calculate the final display window.
    const ScreenTransform* ScreenTransformMatrix;

    // In shared scaler mode, the display engine can only process
    // one scaled layer at a time !
    bool SharedScaler = 0;

    // Max RGB & YUV buffer width supported by hardware
    int MaxRgbWidth = 2048;
    int MaxYuvWidth = 2048;

    class IHWLayerDetector {
    public:
        // If the hardware supports this layer, ERROR_NONE will be return,
        // Otherwise it returns the corresponding error code.
        virtual int capable(const std::shared_ptr<Layer>& layer) = 0;
        virtual ~IHWLayerDetector() = default;
    };
    std::shared_ptr<IHWLayerDetector> Detector;
};

/*
 * Config data for every drm plane.
 */
struct PlaneData {
    PlaneIdx Id;
    std::vector<std::shared_ptr<Layer>> InputLayers;
    ImageSplitMode SplitMode = SPLIT_NONE;
};

struct PlanningResult {
    std::vector<std::shared_ptr<PlaneData>> PlaneDatas;
    std::unique_ptr<FrameLayerTrack> Track;
    std::size_t TotalBandwidthConsume;
    bool PresentVideo = false;
};

class StrategyBase {
public:
    StrategyBase(const char* name) : mName(name) {}
    virtual ~StrategyBase() {}

    // constraint: restrictions related to hardware platforms
    // context   : all relevant information of current composition
    // out       : hardware channgel config
    virtual int perform(const DisplayConstraint& constraint, CompositionContext* context,
            PlanningResult* output) = 0;
    virtual void release() = 0;

    const char* name() const { return mName.c_str(); }

private:
    std::string mName;
};

class LayerPlanner {
public:
    LayerPlanner();

    void setStrategy(StrategyType type);
    void advanceFrame(const DisplayConstraint& constraint, CompositionContext* context,
            PlanningResult* output);
    void postCommit();
    void dump(std::string& out);

private:
    void debugPrint(std::string* out, bool print = false);

    StrategyBase* mActiveStrategy;
    std::unordered_map<int, std::unique_ptr<StrategyBase>> mStrategyTable;
    std::mutex mMutex;
    std::unique_ptr<FrameLayerTrack> mTrack;
};

std::unique_ptr<StrategyBase> createGpuOnlyStrategy();
std::unique_ptr<StrategyBase> createHardwareFirstStrategy();

} // namespace sunxi

#endif // SUNXI_HWC3_PLANNER_H_

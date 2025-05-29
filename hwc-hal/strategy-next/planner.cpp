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

#include <android-base/stringprintf.h>
#include <layer.pb.h>

#include "Debug.h"
#include "errorcode.h"
#include "planner.h"
#include "utils.h"

using android::base::StringPrintf;

namespace sunxi {

LayerPlanner::LayerPlanner()
    : mActiveStrategy(nullptr),
      mStrategyTable()
{
    mStrategyTable.emplace(eHardwareFirst, std::move(createHardwareFirstStrategy()));
    mStrategyTable.emplace(eGPUOnly, std::move(createGpuOnlyStrategy()));
}

void LayerPlanner::setStrategy(StrategyType type)
{
    std::unique_lock<std::mutex> lock(mMutex);

    if (mStrategyTable.count(type) == 0) {
        DLOGE("LayerPlanner: unknown strategy type (%d)", type);
        return;
    }
    if (mActiveStrategy != nullptr)
        mActiveStrategy->release();

    mActiveStrategy = mStrategyTable.at(type).get();
    DLOGI_IF(kTagStrategy, "LayerPlanner: switch to composition strategy: %s",
            mActiveStrategy->name());
}

void LayerPlanner::advanceFrame(
        const DisplayConstraint& constraint, CompositionContext* context, PlanningResult* output)
{
    // DTRACE_FUNC();
    std::unique_lock<std::mutex> lock(mMutex);

    int error = mActiveStrategy->perform(constraint, context, output);
    if (error) {
        // std::shared_ptr<StrategyBase> gpustrategy = mStrategyTable.at(eGPUOnly);
        // gpustrategy->perform(constraint, context, output);
        DLOGI("LayerPlanner: %s advanceFrame error (%d), fallback into GPU only strategy",
                mActiveStrategy->name(), error);
    }

    mTrack = std::make_unique<FrameLayerTrack>();
    mTrack->CopyFrom(*output->Track.get());

    if (DEBUG_ENABLE(kTagStrategy)) {
        debugPrint(nullptr, true);
    }
}

void LayerPlanner::dump(std::string& out)
{
    std::unique_lock<std::mutex> lock(mMutex);
    debugPrint(&out);
}

void LayerPlanner::postCommit()
{
    std::unique_lock<std::mutex> lock(mMutex);
    mActiveStrategy->release();
}

#define LOG_OR_PRINT(p_, o_, m_)         \
    do {                                 \
        if (p_) DLOGD("%s", m_.c_str()); \
        else if (o_) *o_ += m_ + "\n";   \
        m_.clear();                      \
    } while (0)

void LayerPlanner::debugPrint(std::string* out, bool print)
{
    if (!mTrack)
        return;

    std::string msg;
    msg += std::string(
            "  |Composition|PLN| ZO|Alpha| BlendingMode|Transform| Dataspace| PixelFormat | FBC|    "
            "  Handle      |    sourceCrop(LTRB)   |   displayFrame(LTRB)  |  scale  |S|  reason");
    LOG_OR_PRINT(print, out, msg);

    msg += std::string(
            "--+-----------+---+---+-----+-------------+---------+----------+-------------+----+---"
            "---------------+-----------------------+-----------------------+---------+-+--------");
    LOG_OR_PRINT(print, out, msg);

    for (int i = 0; i < mTrack->layer_size(); ++i) {
        const LayerInfo& info = mTrack->layer(i);
        msg += StringPrintf("%02d|%11s|%3d|%3d|%5.3f|%13s|%9s|0x%08x|%13s|%4s|0x%016" PRIx64
                            "|%5d,%5d,%5d,%5d|%5d,%5d,%5d,%5d|%4.2f %4.2f|%d| 0x%016" PRIx64 "  %s  %s",
                i, to_string(static_cast<HWC2::Composition>(info.composition())).c_str(),
                info.planeid(), info.zpos(), info.alpha(),
                to_string(static_cast<HWC2::BlendMode>(info.blending())).c_str(),
                to_string(static_cast<HWC2::Transform>(info.transform())).c_str(), info.dataspace(),
                getHalPixelFormatString(info.pixelformat()), compress_feature_name(info.compress()),
                info.has_color() ? (uint64_t)info.color() : info.handle(), info.crop().left(),
                info.crop().top(), info.crop().right(), info.crop().bottom(),
                info.displayframe().left(), info.displayframe().top(), info.displayframe().right(),
                info.displayframe().bottom(), info.xscale(), info.yscale(),
                info.split(),
                info.features(),
                getErrorCodeString(info.errorcode()), getHalDataspaceString((android_dataspace_t)info.dataspace()).c_str());
        LOG_OR_PRINT(print, out, msg);
    }

    msg += StringPrintf("\nTotal bandwidth required: %" PRId64 " (MB/s)",
            mTrack->totalbandwidth() * 60 / 1024 / 1024);
    LOG_OR_PRINT(print, out, msg);
}

} // namespace sunxi

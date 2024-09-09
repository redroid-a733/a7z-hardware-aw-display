/*
 * -*- coding: utf-8 -*-
 *
 * Author: yajianz <yajianz@allwinnertech.com>
 * Create: 2023-09-30 22:24:58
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

#include <set>
#include <android-base/stringprintf.h>

#include "Debug.h"
#include "drmPerf.h"
#include "errorcode.h"

using android::base::StringPrintf;

namespace sunxi {

DePerf::DePerf()
{
    mPerfData = { };
}

DePerf::~DePerf()
{

}

void DePerf::addSample(const PlanningResult* po)
{
    // check if we should toggle the perf monitor state
    if (PerfRequest::get().enabled() != mEnabled) {
        mEnabled = !mEnabled;
        DLOGI("DE Perf enable: %d", mEnabled);

        if (mEnabled)
            mPerfData = {};
    }

    if (mEnabled)
        parsePlanningOutput(po);
}

#define INC_USAGE_TRACER(_tracer, _index) \
    do {                                  \
        if (_index >= UsageArrarySize)    \
            _index = UsageArrarySize - 1; \
        _tracer[_index] += 1;             \
    } while (0)

void DePerf::parsePlanningOutput(const PlanningResult* po)
{
    if (po->Track == nullptr)
        return;

    mPerfData.totalFrameCount += 1;

    std::set<int> errors;
    for (int i = 0; i < po->Track->layer_size(); ++i) {
        const LayerInfo& info = po->Track->layer(i);
        errors.insert(info.errorcode());
    }

    // hardware channel runout
    int clientTarget = errors.count(eClientTarget);
    bool runout = false;
    if (errors.count(eNoFreeChannel)) {
        mPerfData.channelRunout += 1;
        runout = true;
    }

    // hardware channel use count
    int layer_count   = (po->Track->layer_size()) > 0 ? (po->Track->layer_size() - clientTarget) : 0;
    int channel_count = 0;
    int scaler_count  = 0;
    int overlay_count = 0;
    int afbd_count    = 0;
    int rotate_count  = 0;
    int tfbc_count    = 0;

    for (const auto& dat : po->PlaneDatas) {
        int overlay = 0;
        bool enable = dat->Id > 0;

        for (int i = 0; i < dat->InputLayers.size(); i++) {
            overlay++;
            if (dat->InputLayers[i]->transform() != HWC2::Transform::None)
                rotate_count += 1;
        }

        if (enable) {
            channel_count += 1;
        }

        overlay_count = std::max(overlay, overlay_count);
    }

    for (int i = 0; i < po->Track->layer_size(); ++i) {
        const LayerInfo& info = po->Track->layer(i);

        DLOGD("id:%d mask:%08x", info.planeid(), info.compress());
        if (info.planeid() == 0)
            continue;

        if (info.composition() == static_cast<uint32_t>(HWC2::Composition::Device)) {
            if (info.xscale() != 1.0f || info.yscale() != 1.0f)
                scaler_count += 1;

            if (info.compress() & ePlaneFeatureAFBD)
                afbd_count += 1;
            if (info.compress() & ePlaneFeatureTFBD)
                tfbc_count += 1;
        }
    }

    INC_USAGE_TRACER(mPerfData.layer, layer_count);
    INC_USAGE_TRACER(mPerfData.hardwareChannel, channel_count);
    INC_USAGE_TRACER(mPerfData.scaler, scaler_count);
    INC_USAGE_TRACER(mPerfData.overlay, overlay_count);
    INC_USAGE_TRACER(mPerfData.afbd, afbd_count);
    INC_USAGE_TRACER(mPerfData.tfbc, tfbc_count);
    INC_USAGE_TRACER(mPerfData.g2d, rotate_count);
}

void DePerf::printOneFrame() {}

void DePerf::formatUsageTracer(std::string& out, const char* prefix,
                               const DePerf::UsageTracer& tracer)
{
    out += StringPrintf(" %10s: %8d| %8d| %8d| %8d| %8d| %8d| %8d| %8d|\n", prefix, tracer[0],
                        tracer[1], tracer[2], tracer[3], tracer[4], tracer[5], tracer[6],
                        tracer[7]);
}

void DePerf::formatUsageTracerHeader(std::string& out)
{
    out += StringPrintf(" %10s| %8d| %8d| %8d| %8d| %8d| %8d| %8d| %8d|\n",
                        "name", 0, 1, 2, 3, 4, 5, 6, 7);
    out += StringPrintf(" ----------+---------+---------+---------+---------+---------+---------+---------+---------+\n");
}

void DePerf::dump(std::string& out)
{
    // print perf summary data
    out += StringPrintf("\nDE-Perf [%s]\n", mEnabled ? "enabled" : "disabled");

    if (mEnabled) {
        out += StringPrintf("DE-Perf summary: total frames: %d, channel depleted: %d\n",
                            mPerfData.totalFrameCount, mPerfData.channelRunout);
        formatUsageTracerHeader(out);
        formatUsageTracer(out, "LAYER", mPerfData.layer);
        formatUsageTracer(out, "CHANNEL", mPerfData.hardwareChannel);
        formatUsageTracer(out, "SCALER", mPerfData.scaler);
        formatUsageTracer(out, "OVERLAY", mPerfData.overlay);
        formatUsageTracer(out, "AFBD", mPerfData.afbd);
        formatUsageTracer(out, "TFBC", mPerfData.tfbc);
        formatUsageTracer(out, "G2D", mPerfData.g2d);
    }
}

} // namespace sunxi

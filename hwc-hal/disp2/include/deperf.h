/*
 * -*- coding: utf-8 -*-
 *
 * Author: yajianz <yajianz@allwinnertech.com>
 * Create: 2023-09-30 21:37:55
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

#ifndef DEPERF_H
#define DEPERF_H

#include <array>
#include <android-base/unique_fd.h>

#include "LayerPlanner.h"

namespace sunxi {
class DePerf {
public:
    DePerf();
   ~DePerf();

    void addSample(const PlanningOutput* po);
    void dump(std::string& out);

private:
    void parsePlanningOutput(const PlanningOutput* po);
    void printOneFrame();

private:
    /*
     * record perf data:
     *  1. Hardware channel not enought
     *  2. AFBD channel not enought
     *  3. layer count
     *  4. Hardware channel usage
     *  5. Scaler usage
     *  6. Overlay channel usage
     *  7. Afbd layer usage
     *  8. Rotate layer usage
     *  9. Channel CSC usage
     */
    const static size_t UsageArrarySize = 8;
    typedef std::array<int32_t, UsageArrarySize> UsageTracer;

    void formatUsageTracer(std::string& out, const char* prefix, const UsageTracer& tracer);
    void formatUsageTracerHeader(std::string& out);

    struct PerfData {
        int32_t totalFrameCount;
        int32_t channelRunout;
        int32_t afbdRunout;
        UsageTracer layer;
        UsageTracer hardwareChannel;
        UsageTracer scaler;
        UsageTracer overlay;
        UsageTracer afbd;
        UsageTracer g2d;
        UsageTracer csc;
    } mPerfData;

    bool mEnabled {false};
    android::base::unique_fd mDumpFd;
};

} // namespace sunxi

#endif

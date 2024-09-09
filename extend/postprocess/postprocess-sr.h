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

#pragma once

#include <postprocess/postprocess.h>
#include <awsr_mode.h>
#include <ai-sr.h>
#include "scale_helper.h"

namespace sunxi {

struct AwsrPostProcessInfo {
    unsigned int srcWidth;
    unsigned int srcHeight;
    unsigned int dstWidth;
    unsigned int dstHeight;
    unsigned int inSize;
    unsigned int outSize;
    Awsr_Context_t *context;
};

class PostProcessSR : public PostProcess {
public:
    PostProcessSR();
   ~PostProcessSR();

    int initialize() override;
    int terminated() override;
    bool capable(const Input& in, Output& out) override;
    int perform(const Input& in, ANativeWindowBuffer* outBuf) override;
    void disable() override { }

private:
    AwsrPostProcessInfo mInfos[sizeof(AwsrModeArray) / sizeof(AwsrModeInfo)];
    std::unique_ptr<ScaleHelper> mScaleHelper;
    AwsrPostProcessInfo *mCurrentInfo = nullptr;
    long mLastNotifyTime = -1;
    void notifyAisrInfoChanged(AwsrPostProcessInfo *info);
};

} // namespace sunxi

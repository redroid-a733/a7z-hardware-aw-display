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

#include <list>
#include <unordered_map>
#include <utils/RefBase.h>
#include <postprocess/postprocess.h>
#include <aw_opencl_helper.h>
#include "scaler2D.hpp"

namespace sunxi {

class G2dWrapper : public ::android::RefBase {

  public:
    G2dWrapper(int device = 0);
    int demo(const PostProcess::Input& in, ANativeWindowBuffer* outBuf);
    int demo2(const PostProcess::Input& in, ANativeWindowBuffer* outBuf);
    int scaleUv(const PostProcess::Input& in, ANativeWindowBuffer* outBuf);

private:
    ~G2dWrapper();
    int mDevice = 0;
    int mG2dFd = -1;
    Scaler2D *mScaler = nullptr;
    Aw_Opencl_Context *clContext = nullptr;
};

} // namespace sunxi

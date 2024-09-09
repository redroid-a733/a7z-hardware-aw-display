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

#ifndef _SUNXI_LAYER_TEST_H_
#define _SUNXI_LAYER_TEST_H_

#include <memory>
#include <vector>
#include <json/json.h>

#include <hardware/hwcomposer2.h>

namespace sunxi {

// layer params from json config file
struct LayerProperty {
    int PixelFormat;
    uint32_t Zorder;
    float Alpha;
    int32_t BlendMode;
    int32_t Composition;
    int32_t Dataspace;
    int32_t Transform;
    bool Afbc;
    int32_t Pattern;

    float Width;
    float Height;
    hwc_frect_t Crop;
    hwc_frect_t DisplayFrame;
};

class TestCaseInfo {
public:
    std::string Name;
    std::vector<LayerProperty> mLayerProps;
};

class LayerTestCaseLoader {
public:
    void load(const char* file);
    const std::vector<std::shared_ptr<TestCaseInfo>>& getTestCaseList() const {
        return mTestCaseList;
    }

private:
    std::shared_ptr<TestCaseInfo> parseCase(const Json::Value& cinfo);
    std::vector<LayerProperty> parseInputLayers(const Json::Value& layerList);
    static void dumpLayerInfo(const LayerProperty& prop);

private:
    std::vector<std::shared_ptr<TestCaseInfo>> mTestCaseList;
};

} // namespace sunxi

#endif


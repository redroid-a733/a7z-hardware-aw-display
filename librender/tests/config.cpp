
#include <stdio.h>
#include <fstream>
#include <streambuf>

#include <system/graphics.h>
#include <hardware/graphics-sunxi.h>

#include "config.h"

int32_t string2PixelFormat(const std::string& str)
{
    if (str == std::string("HAL_PIXEL_FORMAT_RGBA_8888"))
        return HAL_PIXEL_FORMAT_RGBA_8888;
    if (str == std::string("HAL_PIXEL_FORMAT_BGRA_8888"))
        return HAL_PIXEL_FORMAT_BGRA_8888;
    if (str == std::string("HAL_PIXEL_FORMAT_AW_NV12"))
        return HAL_PIXEL_FORMAT_AW_NV12;
    if (str == std::string("HAL_PIXEL_FORMAT_YCBCR_P010"))
        return HAL_PIXEL_FORMAT_YCBCR_P010;
    if (str == std::string("HAL_PIXEL_FORMAT_AW_P010_UV"))
        return HAL_PIXEL_FORMAT_AW_P010_UV;
    if (str == std::string("HAL_PIXEL_FORMAT_AW_NV21_10bit"))
        return HAL_PIXEL_FORMAT_AW_NV21_10bit;
    if (str == std::string("HAL_PIXEL_FORMAT_YCrCb_420_SP"))
        return HAL_PIXEL_FORMAT_YCrCb_420_SP;

    return HAL_PIXEL_FORMAT_RGBA_8888;
}

class JsonPaser {
public:

    static bool decodeSize(const Json::Value& node, sunxi::buf_size_t& rhs) {
        if(!node.isArray() || node.size() != 2) {
            return false;
        }
        rhs.width  = node[0].asInt();
        rhs.height = node[1].asInt();
        return true;
    }

    static bool decodeRect(const Json::Value& node, hwc_rect_t& rhs) {
        if(!node.isArray() || node.size() != 4) {
            return false;
        }
        rhs.left   = node[0].asInt();
        rhs.top    = node[1].asInt();
        rhs.right  = node[2].asInt();
        rhs.bottom = node[3].asInt();
        return true;
    }

    static bool decodeInput(const Json::Value& node, sunxi::InputProperty& rhs) {
        if(node.size() != 5) {
            return false;
        }
        rhs.FileName = node["FileName"].asString();
        rhs.PixelFormat = string2PixelFormat(node["PixelFormat"].asString());
        rhs.Compress = node["Compress"].asInt();
        JsonPaser::decodeSize(node["Size"], rhs.Size);
        JsonPaser::decodeRect(node["Crop"], rhs.Crop);
        return true;
    }

    static bool decodeOutput(const Json::Value& node, sunxi::OutputProperty& rhs) {
        if(node.size() != 2) {
            return false;
        }
        rhs.PixelFormat = string2PixelFormat(node["PixelFormat"].asString());
        JsonPaser::decodeSize(node["Size"], rhs.Size);
        return true;
    }
};


namespace sunxi {

Config::Config(const char* path): mConfigFile(path) { }

int Config::init()
{
    std::ifstream t(mConfigFile);
    std::string json((std::istreambuf_iterator<char>(t)),
            std::istreambuf_iterator<char>());

    Json::Reader read;
    Json::Value  root;

    if (!read.parse(json, root)) {
        if (!root.isObject()) {
            printf("parse json '%s' return error\n", mConfigFile);
            return -1;
        }
    }

    printf("rootNode's size: %u\n", root.size());
    for(Json::Value::iterator it = root.begin(); it != root.end(); ++it) {
        const Json::Value& lnode = *it;
        TestInfo* info = parseCase(lnode);
        mTestList.push_back(info);
    }

    return 0;
}

const std::vector<TestInfo*>& Config::getTestInfos() const
{
    return mTestList;
}

const TestInfo* Config::queryTestInfo(const char* name)
{
    for (const auto& it : mTestList) {
        if (it->name == std::string(name))
            return &(*it);
    }
    return nullptr;
}

TestInfo* Config::parseCase(const Json::Value& cinfo)
{
    TestInfo* caseInfo = new TestInfo();

    caseInfo->name = cinfo["CaseName"].asString();
    JsonPaser::decodeInput (cinfo["Input"],  caseInfo->input);
    JsonPaser::decodeOutput(cinfo["Output"], caseInfo->output);

    printf("parse test case: %s\n", caseInfo->name.c_str());

    return caseInfo;
}

void dumpTestInfo(const TestInfo* info)
{
    printf("%s:\n", info->name.c_str());
    printf("  input: %s\n", info->input.FileName.c_str());
    printf("    Format  : 0x%08x\n", info->input.PixelFormat);
    printf("    Compress: %d\n", info->input.Compress);
    printf("    Size    : %dx%d\n", info->input.Size.width, info->input.Size.height);
    printf("    Size    : [%d, %d, %d, %d]\n",
            info->input.Crop.left,
            info->input.Crop.top,
            info->input.Crop.right,
            info->input.Crop.bottom);

    printf("  output:\n");
    printf("    Format  : 0x%08x\n", info->output.PixelFormat);
    printf("    Size    : %dx%d\n",  info->output.Size.width, info->output.Size.height);
}

} // namespace sunxi


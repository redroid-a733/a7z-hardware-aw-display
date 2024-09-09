
#include <assert.h>
#include <string>
#include <fstream>
#include <streambuf>

#include <hardware/graphics-sunxi.h>
#include "LayerTest.h"

#define DEBUG_ON 1
#ifdef  DEBUG_ON
#define DEBUG(...) printf(__VA_ARGS__)
#else
#define DEBUG(...)
#endif

namespace sunxi {

HWC2::Composition string2Composition(const std::string& str)
{
    if (str == std::string("Device"))
        return HWC2::Composition::Device;
    if (str == std::string("Client"))
        return HWC2::Composition::Client;
    if (str == std::string("SolidColor"))
        return HWC2::Composition::SolidColor;
    if (str == std::string("Cursor"))
        return HWC2::Composition::Cursor;
    if (str == std::string("Invalid"))
        return HWC2::Composition::Invalid;

    return HWC2::Composition::Invalid;
}

HWC2::BlendMode string2BlendMode(const std::string& str)
{
    if (str == std::string("Premultiplied"))
        return HWC2::BlendMode::Premultiplied;
    if (str == std::string("Coverage"))
        return HWC2::BlendMode::Coverage;
    if (str == std::string("Invalid"))
        return HWC2::BlendMode::Invalid;
    if (str == std::string("None"))
        return HWC2::BlendMode::None;

    return HWC2::BlendMode::Invalid;
}

int32_t string2PixelFormat(const std::string& str)
{
    if (str == std::string("HAL_PIXEL_FORMAT_RGBA_8888"))
        return HAL_PIXEL_FORMAT_RGBA_8888;
    if (str == std::string("HAL_PIXEL_FORMAT_BGRA_8888"))
        return HAL_PIXEL_FORMAT_BGRA_8888;
    if (str == std::string("HAL_PIXEL_FORMAT_BGRX_8888"))
        return HAL_PIXEL_FORMAT_BGRX_8888;
    if (str == std::string("HAL_PIXEL_FORMAT_YV12"))
        return HAL_PIXEL_FORMAT_YV12;
    if (str == std::string("HAL_PIXEL_FORMAT_YCRCB_420_SP"))
        return HAL_PIXEL_FORMAT_YCRCB_420_SP;

    return HAL_PIXEL_FORMAT_RGBA_8888;
}


class JsonPaser {
public:
    static bool decodeFloatRect(const Json::Value& node, hwc_frect_t& rhs) {
        if(!node.isArray() || node.size() != 4) {
            return false;
        }
        rhs.left   = node[0].asFloat();
        rhs.top    = node[1].asFloat();
        rhs.right  = node[2].asFloat();
        rhs.bottom = node[3].asFloat();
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

    static bool decodeSize(const Json::Value& node, float& width, float& height) {
        if(!node.isArray() || node.size() != 2) {
            return false;
        }
        width  = node[0].asFloat();
        height = node[1].asFloat();
        return true;
    }

    static bool decodeLayerProperty(const Json::Value& node, LayerProperty& rhs) {
        if(node.size() < 11) {
            return false;
        }
        rhs.PixelFormat = string2PixelFormat(node["PixelFormat"].asString());
        rhs.Zorder = node["Zorder"].asInt();
        rhs.Alpha = node["Alpha"].asFloat();
        rhs.BlendMode = (int32_t)string2BlendMode(node["BlendMode"].asString());
        rhs.Composition = (int32_t)string2Composition(node["Composition"].asString());
        rhs.Dataspace = node["Dataspace"].asInt();
        rhs.Transform = node["Transform"].asInt();
        JsonPaser::decodeFloatRect(node["Crop"], rhs.Crop);
        rhs.Afbc = node["Afbc"].asInt() ? true : false;
        JsonPaser::decodeFloatRect(node["DisplayFrame"], rhs.DisplayFrame);
        JsonPaser::decodeSize(node["Size"], rhs.Width, rhs.Height);

        rhs.Pattern = 0;
        if (node.isMember("Pattern")) {
            rhs.Pattern = node["Pattern"].asInt();
        }

        return true;
    }
};

void LayerTestCaseLoader::dumpLayerInfo(const LayerProperty& prop)
{
    printf("LayerProperty:\n"
           "  format %d z %u alpha %.2f blend %d composition %d dataspace %d transform %d afbc %d\n"
           "  Crop  [%.2f %.2f %.2f %.2f]\n"
           "  Frame [%.2f %.2f %.2f %.2f]\n",
           prop.PixelFormat, prop.Zorder, prop.Alpha, prop.BlendMode, prop.Composition,
           prop.Dataspace, prop.Transform, prop.Afbc, prop.Crop.left, prop.Crop.top,
           prop.Crop.right, prop.Crop.bottom, prop.DisplayFrame.left, prop.DisplayFrame.top,
           prop.DisplayFrame.right, prop.DisplayFrame.bottom);
}

std::vector<LayerProperty> LayerTestCaseLoader::parseInputLayers(const Json::Value& layerList)
{
    std::vector<LayerProperty> out;

    for (Json::Value::const_iterator it = layerList.begin(); it != layerList.end(); ++it) {
        const Json::Value& lnode = *it;
        LayerProperty prop;
        JsonPaser::decodeLayerProperty(lnode["Property"], prop);
        out.push_back(prop);
#ifdef DEBUG_ON
        dumpLayerInfo(prop);
#endif
    }
    return out;
}

std::shared_ptr<TestCaseInfo> LayerTestCaseLoader::parseCase(const Json::Value& cinfo)
{
    assert(cinfo.size() == 2);

    std::shared_ptr<TestCaseInfo> caseInfo = std::make_shared<TestCaseInfo>();
    caseInfo->Name = cinfo["CaseName"].asString();

    const Json::Value& inputLayers = cinfo["InputLayers"];
    caseInfo->mLayerProps = parseInputLayers(inputLayers);

    DEBUG("parse test case: %s total input layer %zu\n", caseInfo->Name.c_str(), caseInfo->mLayerProps.size());
    return caseInfo;
}

void LayerTestCaseLoader::load(const char *file)
{
    std::ifstream t(file);
    std::string json((std::istreambuf_iterator<char>(t)),
            std::istreambuf_iterator<char>());

    Json::Reader read;
    Json::Value  root;

    if (!read.parse(json, root)) {
        if (!root.isObject()) {
            printf("parse json '%s' return error", file);
        }
        printf("Message: %s", read.getFormattedErrorMessages().c_str());
    }

    DEBUG("rootNode's size: %u\n", root.size());
    for(Json::Value::iterator it = root.begin(); it != root.end(); ++it) {
        const Json::Value& lnode = *it;
        std::shared_ptr<TestCaseInfo> caseInfo = parseCase(lnode);
        mTestCaseList.push_back(caseInfo);
    }
}

} // namespace sunxi


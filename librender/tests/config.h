
#ifndef __LIBRENDER_TEST_CONFIG_H__
#define __LIBRENDER_TEST_CONFIG_H__

#include <memory>
#include <vector>
#include <json/json.h>
#include <hardware/hwcomposer2.h>

namespace sunxi {

typedef struct buf_size {
    int width;
    int height;
} buf_size_t;

struct InputProperty {
    std::string FileName;
    int PixelFormat;
    int Compress;
    buf_size_t Size;
    hwc_rect_t Crop;
};

struct OutputProperty {
    int PixelFormat;
    buf_size_t Size;
};

struct TestInfo {
    std::string name;
    InputProperty input;
    OutputProperty output;
};

class Config {
public:
    Config(const char* path);

    int init();
    const std::vector<TestInfo*>& getTestInfos() const;
    const TestInfo* queryTestInfo(const char* name);

private:
    TestInfo* parseCase(const Json::Value& cinfo);

private:
    const char* mConfigFile;
    std::vector<TestInfo*> mTestList;
};

void dumpTestInfo(const TestInfo* info);

} //namespace sunxi

#endif

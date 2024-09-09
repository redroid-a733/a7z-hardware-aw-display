
#include "DeviceConfig.h"

int main(int, char**)
{
    sunxi::DeviceConfig& config = sunxi::DeviceConfig::getInstance();
    std::string dumpstr;
    config.dump(dumpstr);
    printf("%s\n", dumpstr.c_str());
    return 0;
}

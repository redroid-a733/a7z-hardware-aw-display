
#include <stdio.h>
#include "config.h"

using namespace sunxi;

int main(int, char**)
{
    Config tc("/data/glscale-test-data/default.json");

    tc.init();
    auto list = tc.getTestInfos();

    for (const auto& it : list) {
        dumpTestInfo(it);
    }

    return 0;
}


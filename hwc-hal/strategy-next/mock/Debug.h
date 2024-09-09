
#ifndef MOCK_DEBUG_H_
#define MOCK_DEBUG_H_

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MESSAGE(type, format, ...)                            \
    do {                                                      \
        fprintf(stderr, type " " format "\n", ##__VA_ARGS__); \
    } while (0)

#define DLOGE(format, ...)         MESSAGE("[      ERR ]", format, ##__VA_ARGS__)
#define DLOGW(format, ...)         MESSAGE("[      WAN ]", format, ##__VA_ARGS__)
#define DLOGD(format, ...)         MESSAGE("[      DBG ]", format, ##__VA_ARGS__)
#define DLOGI(format, ...)         MESSAGE("[      INF ]", format, ##__VA_ARGS__)
#define DLOGD_IF(tag, format, ...) MESSAGE("[      DBG ]", format, ##__VA_ARGS__)
#define DLOGW_IF(tag, format, ...) MESSAGE("[      WAN ]", format, ##__VA_ARGS__)
#define DLOGI_IF(tag, format, ...) MESSAGE("[      INF ]", format, ##__VA_ARGS__)

#define DEBUG_ENABLE(x) (1)
#endif

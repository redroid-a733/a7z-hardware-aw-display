
#ifndef DISPLAYD_UTILS_H_
#define DISPLAYD_UTILS_H_

#include <unistd.h>
#include "hardware/sunxi_display2.h"

#undef  NELEM
#define NELEM(name) (sizeof(name) / sizeof(name[0]))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

int getConnectStateFromFile(const char *path);
int readIntFromFile(const char *path);
int writeIntToFile(const char *path, int t);
int read_from_file(const char *path, char *buf, size_t size);
void saveDeviceConfigToFile(unsigned int de_id, const disp_device_config& config);
void saveDevicePriorityToSst(unsigned int primary, unsigned int extend0,
                              unsigned int extend1, unsigned int extend2);
int getDevicePriorityFromSst(int *priority);

#include "sunxi_typedef.h"
const char *toString(output_layer_mode_t mode);

#endif

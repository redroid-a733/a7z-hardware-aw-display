
#include "debug.h"
#include "utils.h"
#include "hardware/sunxi_display2.h"
#include "secure_storage.h"
#include <cutils/properties.h>

#define MAX_MODE_STRING_LEN (128)
#define MODE_FILE_NAME      "/Reserve0/disp_rsl.fex"

#define SEC_BLK_SIZE                        (4096)
#define DISP_DEVICE_PRIORITY   "disp_dev_prio"
#define DISPLAY_RERANGE_OUTPUT_PROPERTY  "persist.vendor.display.disp_priority"

extern int write_to_file(const char *path, const char *buffer, int i);
extern int read_from_file(const char *path, char *buf, size_t size);
extern int write_to_file_with_sync(const char *path, const char *buffer, int size);

static inline int typeToLineNumbers(int type) {
    switch (type) {
        case DISP_OUTPUT_TYPE_TV:   return 0;
        case DISP_OUTPUT_TYPE_HDMI: return 1;
        case DISP_OUTPUT_TYPE_VGA:  return 2;
        case DISP_OUTPUT_TYPE_LCD:  return 3;
        default: return -1;
    }
}

// save device config to /Resolve0::disp_rsl.fex
void saveDeviceConfigToFile(unsigned int de_id, const disp_device_config& config)
{
    int type = config.type;
    int mode = config.mode;
    int id = de_id;
    int pack = (((type & 0xFF) << 8) | (mode & 0xFF)) << (16 * id);
    int lineNumbers = typeToLineNumbers(type);

    if (lineNumbers < 0) {
        // unknow output type
        return;
    }

    char valueString[MAX_MODE_STRING_LEN] = {0};
    int length = read_from_file(MODE_FILE_NAME, valueString, MAX_MODE_STRING_LEN);
    if (length <= 0) {
        dd_error("getFileData failed with I/O error");
    }


    // pack fromat decode from file
    int values[4] = {0, 0, 0, 0};
    char *hdmiconfigStr = nullptr;
    if (length > 0) {
        char *begin = valueString;
        char *iter  = valueString;
        char *end   = valueString + length;
        for(int i = 0; (i < 5) && (iter != end); iter++) {
            if ((*iter == '\n') || (*iter == '\0')) {
                *iter = '\0';
                if (strstr(begin, "hdmi_config=")) {
                    asprintf(&hdmiconfigStr, "%s", begin);
                    begin = iter + 1;
                    continue;
                }
                values[i] = (int)strtoul(begin, NULL, 16);
                begin = iter + 1;
                i++;
            }
        }
    }

    values[lineNumbers] = pack | (values[lineNumbers] & (0xFFFF0000 >> (16 * id)));
    memset(valueString, 0, MAX_MODE_STRING_LEN);
    int slen = sprintf(valueString, "%x\n%x\n%x\n%x\n", values[0], values[1], values[2], values[3]);

    // append hdmi device config at the end of file
    if (type == DISP_OUTPUT_TYPE_HDMI) {
        slen += sprintf(valueString + slen, "hdmi_config=%d,%d,%d,%d,%d\n",
                config.format, config.bits, config.eotf, config.cs, config.dvi_hdmi);
    } else if (hdmiconfigStr != nullptr) {
        slen += sprintf(valueString + slen, "%s\n", hdmiconfigStr);
        free(hdmiconfigStr);
    }

    /* The reason for NOT using write_to_file:
     *
     * If the power is turned off immediately after setting the resolution,
     * it is NOT actually written to the disk at this time, but in the buffer,
     * which ultimately leads to incorrect resolution at startup.
     */
    write_to_file_with_sync(MODE_FILE_NAME, valueString, slen);
}

int secureStorageWrite(const char *item_name, char *buffer, int length)
{
	int ret;
    char buffer_bak[SEC_BLK_SIZE];
    char name[128];
    strncpy(name, item_name, strnlen(item_name, 128));

	memset(buffer_bak, 0, SEC_BLK_SIZE);
    memcpy(buffer_bak, buffer, length);

    ret = secure_storage_support();
    if(!ret){ /*support*/
        if( sunxi_secure_storage_init() < 0){
            ALOGE("[private_data_write]:Secure storage init fail\n");
            return -1;
        }
        if( sunxi_secure_object_write(name, buffer_bak, length) <0){
            ALOGE("[private_data_write]: Secure storage write fail\n");
            sunxi_secure_storage_exit(0);
            return -1;
        }

        if( sunxi_secure_storage_exit(0) < 0){
            ALOGE("[private_data_write]:Secure storage exit fail\n");
            return -1;
        }
        ALOGD("[private_data_write]: write data to secure storage done\n");
		return 0;
    }

    return -1;
}

int secureStorageRead(const char *item_name, char *buffer, int buffer_len, int *data_len)
{
    int ret ;
    char name[128];
    strncpy(name, item_name, strnlen(item_name, 128));
    ret = secure_storage_support();
    if(!ret){ /*support*/
        if( sunxi_secure_storage_init() < 0){
            ALOGE("[secure_storage_read]:Secure storage init fail\n");
			return -1;
        }
        if( sunxi_secure_object_read(name, buffer, buffer_len, data_len) < 0){
            ALOGE("[secure_storage_read]: Secure storage read fail\n");
            sunxi_secure_storage_exit(0);
			return -1;
        }

        if( sunxi_secure_storage_exit(0) < 0){
            ALOGE("[private_data_read]:Secure storage exit fail\n");
			return -1;
        }
        ALOGD("[private_data_read]: read data to secure storage done\n");
        return 0;
    }

	return -1;

}

void saveDevicePriorityToSst(unsigned int primary, unsigned int extend0,
							  unsigned int extend1, unsigned int extend2)
{
	char priorityStr[10] = {0};
	int ret = 0;

    sprintf(priorityStr, "%u,%u,%u,%u",
                primary, extend0, extend1, extend2);
	ALOGD("Disp dev priority write to sst:%s", priorityStr);
	ret = secureStorageWrite(DISP_DEVICE_PRIORITY, priorityStr, strlen(priorityStr));
	if (ret)
		return;

	usleep(10*1000);

	property_set(DISPLAY_RERANGE_OUTPUT_PROPERTY, priorityStr);
}

int getDevicePriorityFromSst(int *priority)
{
	char buf[128] = {0};
	int len;

	secureStorageRead(DISP_DEVICE_PRIORITY, buf, 128, &len);
	ALOGD("Disp device priority read from sst:%s", buf);

    int tmp[4];
    int count = sscanf(buf, "%d,%d,%d,%d",
                   &tmp[0], &tmp[1], &tmp[2], &tmp[3]);

	if (count != 4)
		return -1;

    *priority++ = tmp[0];
    *priority++ = tmp[1];
    *priority++ = tmp[2];
    *priority++ = tmp[3];

	return 0;
}

/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef SUNXI_CEC_DEV_2_H
#define SUNXI_CEC_DEV_2_H

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <cutils/log.h>
#include <linux/cec.h>

#include "CecDevice.h"
#include "uniquefd.h"

namespace sunxi {

class Hdmi2xCecDevice : public ICecDevice {
public:
    Hdmi2xCecDevice();
   ~Hdmi2xCecDevice();

    void setAddress(int addr) override;
    uint16_t getPhysicalAddress() override;
    int transmit(const cec_message_t *msg) override;
    int receive(cec_message_t *msg) override;
    int getPollingFd() override;

private:
    bool isLogicalAddressActive(int addr);
    void clearAddress(void);
    void handleReplyMessage(struct cec_msg *tx_msg, bool reply);
    uniquefd _devfd;
};

Hdmi2xCecDevice::Hdmi2xCecDevice()
{
    int fd = open("/dev/cec0", O_RDWR);
    if (fd < 0) {
        ALOGE("open /dev/cec0 failed: %s", strerror(errno));
        return;
    }
    _devfd = uniquefd(fd);

    // change block mode
    int flags = fcntl(_devfd.get(), F_GETFL) & ~O_NONBLOCK;
    if (fcntl(_devfd.get(), F_SETFL, flags) == -1) {
        ALOGE("failed to clear 'O_NONBLOCK' flag: %s", strerror(errno));
    }

    /* CEC_MODE_EXCL_FOLLOWER_PASSTHRU:
     *
     * EXCL: If someone else is already the exclusive follower then an attempt
     * to become one will return the EBUSY error code.
     *
     * PASSTHRU: It will put the CEC device into passthrough mode,
     * allowing the exclusive follower to handle most core messages instead of
     * relying on the CEC framework for that.
     *
     * The Android cec framework will parse and respond to messages,
     * so there is no need for the kernel cec framework to process messages.
     */
    uint32_t mode = CEC_MODE_INITIATOR | CEC_MODE_EXCL_FOLLOWER_PASSTHRU;
    if (ioctl(_devfd.get(), CEC_S_MODE, &mode)) {
        ALOGE("ioctl 'CEC_S_MODE' failed: %s", strerror(errno));
    }
}

Hdmi2xCecDevice::~Hdmi2xCecDevice() { }

void Hdmi2xCecDevice::setAddress(int addr)
{
    struct cec_log_addrs log_addrs = {};

    log_addrs.log_addr[0] = addr;
    log_addrs.num_log_addrs = 1;

    log_addrs.cec_version = CEC_OP_CEC_VERSION_1_4;
    log_addrs.flags = CEC_LOG_ADDRS_FL_ALLOW_UNREG_FALLBACK;

    switch (addr) {
        case CEC_LOG_ADDR_TV:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_TV;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_TV;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_TV;
            break;
        case CEC_LOG_ADDR_AUDIOSYSTEM:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_AUDIOSYSTEM;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_AUDIOSYSTEM;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_AUDIOSYSTEM;
            break;
        case CEC_LOG_ADDR_PLAYBACK_1:
        case CEC_LOG_ADDR_PLAYBACK_2:
        case CEC_LOG_ADDR_PLAYBACK_3:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_PLAYBACK;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_PLAYBACK;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_PLAYBACK;
            break;
        case CEC_LOG_ADDR_RECORD_1:
        case CEC_LOG_ADDR_RECORD_2:
        case CEC_LOG_ADDR_RECORD_3:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_RECORD;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_RECORD;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_RECORD;
            break;
        case CEC_LOG_ADDR_TUNER_1:
        case CEC_LOG_ADDR_TUNER_2:
        case CEC_LOG_ADDR_TUNER_3:
        case CEC_LOG_ADDR_TUNER_4:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_TUNER;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_TUNER;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_TUNER;
            break;
        default:
            log_addrs.primary_device_type[0] = CEC_OP_PRIM_DEVTYPE_SWITCH;
            log_addrs.log_addr_type[0]       = CEC_LOG_ADDR_TYPE_UNREGISTERED;
            log_addrs.all_device_types[0]    = CEC_OP_ALL_DEVTYPE_SWITCH;
            break;
    }

    if (ioctl(_devfd.get(), CEC_ADAP_S_LOG_ADDRS, &log_addrs)) {
        ALOGE("ioctl 'CEC_S_LOG_ADDR' failed: %s(%d)", strerror(errno), errno);
    }
}

void Hdmi2xCecDevice::clearAddress(void)
{
    struct cec_log_addrs log_addrs = {};
    if (ioctl(_devfd.get(), CEC_ADAP_S_LOG_ADDRS, &log_addrs)) {
        ALOGE("ioctl 'CEC_S_LOG_ADDR' failed: %s(%d)", strerror(errno), errno);
    }
}

bool Hdmi2xCecDevice::isLogicalAddressActive(int addr)
{
    struct cec_log_addrs log_addrs = {};

    if (ioctl(_devfd.get(), CEC_ADAP_G_LOG_ADDRS, &log_addrs)) {
        ALOGE("ioctl 'CEC_G_LOG_ADDR' failed: %s(%d)", strerror(errno), errno);
        return false;
    }

    for (int i = 0; i < log_addrs.num_log_addrs; i++) {
        if (log_addrs.log_addr[i] == addr)
            return true;
    }

    return false;
}

uint16_t Hdmi2xCecDevice::getPhysicalAddress()
{
    uint16_t addr = 0;
    if (ioctl(_devfd.get(), CEC_ADAP_G_PHYS_ADDR, &addr)) {
        ALOGE("ioctl 'CEC_G_PHYS_ADDR' failed: %s", strerror(errno));
        return 0;
    }
    return addr;
}

void Hdmi2xCecDevice::handleReplyMessage(struct cec_msg *tx_msg, bool reply)
{
    if (tx_msg->len < 2)
        return ;

    /* Force NOT to wait for reply */
    if (!reply)
        return ;

    /* Some messages require waiting for a period of time
     * for the other devices to reply.
     */

    struct reply_msg_t {
        unsigned char msg;
        unsigned char reply_msg;
    };
    /* Ref: linux/cec-funcs.h */
    struct reply_msg_t reply_msgs[] = {
        {CEC_MSG_REQUEST_ACTIVE_SOURCE,          CEC_MSG_ACTIVE_SOURCE},
        {CEC_MSG_ROUTING_CHANGE,                 CEC_MSG_ROUTING_INFORMATION},

        /* TODO: support record on */
        {CEC_MSG_RECORD_OFF,                     CEC_MSG_RECORD_STATUS},
        {CEC_MSG_RECORD_TV_SCREEN,               CEC_MSG_RECORD_ON},

        {CEC_MSG_CLEAR_ANALOGUE_TIMER,           CEC_MSG_TIMER_CLEARED_STATUS},
        {CEC_MSG_CLEAR_DIGITAL_TIMER,            CEC_MSG_TIMER_CLEARED_STATUS},
        {CEC_MSG_CLEAR_EXT_TIMER,                CEC_MSG_TIMER_CLEARED_STATUS},
        {CEC_MSG_SET_ANALOGUE_TIMER,             CEC_MSG_TIMER_STATUS},
        {CEC_MSG_SET_DIGITAL_TIMER,              CEC_MSG_TIMER_STATUS},
        {CEC_MSG_SET_EXT_TIMER,                  CEC_MSG_TIMER_STATUS},

        {CEC_MSG_GET_CEC_VERSION,                CEC_MSG_CEC_VERSION},
        {CEC_MSG_GIVE_PHYSICAL_ADDR,             CEC_MSG_REPORT_PHYSICAL_ADDR},
        {CEC_MSG_GET_MENU_LANGUAGE,              CEC_MSG_SET_MENU_LANGUAGE},
        {CEC_MSG_GIVE_FEATURES,                  CEC_MSG_REPORT_FEATURES},
        {CEC_MSG_GIVE_DEVICE_VENDOR_ID,          CEC_MSG_DEVICE_VENDOR_ID},
        {CEC_MSG_GIVE_OSD_NAME,                  CEC_MSG_SET_OSD_NAME},
        {CEC_MSG_MENU_REQUEST,                   CEC_MSG_MENU_STATUS},
        {CEC_MSG_GIVE_DEVICE_POWER_STATUS,       CEC_MSG_REPORT_POWER_STATUS},

        {CEC_MSG_GIVE_AUDIO_STATUS,              CEC_MSG_REPORT_AUDIO_STATUS},
        {CEC_MSG_SYSTEM_AUDIO_MODE_REQUEST,      CEC_MSG_SET_SYSTEM_AUDIO_MODE},
        {CEC_MSG_GIVE_SYSTEM_AUDIO_MODE_STATUS,  CEC_MSG_SYSTEM_AUDIO_MODE_STATUS},
        {CEC_MSG_REQUEST_SHORT_AUDIO_DESCRIPTOR, CEC_MSG_REPORT_SHORT_AUDIO_DESCRIPTOR},

        {CEC_MSG_INITIATE_ARC,                   CEC_MSG_REPORT_ARC_INITIATED},
        {CEC_MSG_REQUEST_ARC_INITIATION,         CEC_MSG_INITIATE_ARC},
        {CEC_MSG_TERMINATE_ARC,                  CEC_MSG_REPORT_ARC_TERMINATED},
        {CEC_MSG_REQUEST_ARC_TERMINATION,        CEC_MSG_TERMINATE_ARC},
        {CEC_MSG_REQUEST_CURRENT_LATENCY,        CEC_MSG_REPORT_CURRENT_LATENCY},
    };

    for (int i = 0; i < (sizeof(reply_msgs) / sizeof(*reply_msgs)); i++) {
        if (tx_msg->msg[1] == reply_msgs[i].msg) {
            tx_msg->reply = reply_msgs[i].reply_msg;
            tx_msg->flags |= CEC_MSG_FL_REPLY_TO_FOLLOWERS;
            tx_msg->timeout = 100;
        }
    }
}

int Hdmi2xCecDevice::transmit(const cec_message_t *msg)
{
    struct cec_msg tx_msg;

    /* polling msg */
    if (msg->initiator == msg->destination && msg->length == 0) {
        if (isLogicalAddressActive(msg->destination)) {
            return HDMI_RESULT_NACK;
        }

        clearAddress();
        setAddress(msg->destination);

        if (isLogicalAddressActive(msg->destination)) {
            return HDMI_RESULT_NACK;
        }

        /* polling next address */
        return HDMI_RESULT_SUCCESS;
    }

    memset(&tx_msg, 0, sizeof(struct cec_msg));

    tx_msg.msg[0] = (msg->initiator << 4) + (msg->destination & 0x0f);
    memcpy(&tx_msg.msg[1], msg->body, msg->length);
    tx_msg.len = msg->length + 1;

    handleReplyMessage(&tx_msg, true);

    if (ioctl(_devfd.get(), CEC_TRANSMIT, &tx_msg))
        ALOGE("ioctl 'CEC_TRANSMIT' failed: %s", strerror(errno));

    if (tx_msg.tx_status & CEC_TX_STATUS_OK) {
        return HDMI_RESULT_SUCCESS;
    } else if (tx_msg.tx_status & CEC_TX_STATUS_NACK) {
        return HDMI_RESULT_NACK;
    } else {
        return HDMI_RESULT_FAIL;
    }
}

int Hdmi2xCecDevice::receive(cec_message_t *msg)
{
    struct cec_msg rx_msg;

    memset(&rx_msg, 0, sizeof(struct cec_msg));

    if (ioctl(_devfd.get(), CEC_RECEIVE, &rx_msg)) {
        ALOGE("ioctl 'CEC_RECEIVE' failed: %s", strerror(errno));
        return -1;
    }

    if (rx_msg.len < 2) {
        ALOGE("receive invalid cec message!");
        if (rx_msg.len == 1) {
            ALOGE("receive poll message [%02x], skip!", rx_msg.msg[0]);
        }
        return -1;
    }

    memset(msg, 0, sizeof(cec_message_t));
    msg->initiator = static_cast<cec_logical_address_t>((rx_msg.msg[0] >> 4) & 0x0f);
    msg->destination = static_cast<cec_logical_address_t>(rx_msg.msg[0] & 0x0f);
    msg->length = rx_msg.len - 1;
    memcpy(&(msg->body[0]), &(rx_msg.msg[1]), msg->length);
    return 0;
}

int Hdmi2xCecDevice::getPollingFd()
{
    return dup(_devfd.get());
}

std::unique_ptr<ICecDevice> createHdmiCecDevice()
{
    std::unique_ptr<ICecDevice> device = std::make_unique<Hdmi2xCecDevice>();
    return device;
}

} // namespace sunxi
#endif

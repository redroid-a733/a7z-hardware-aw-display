/*
 * Copyright (C) 2023  Allwinnertech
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

#ifndef _display_hal_ipc_
#define _display_hal_ipc_

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace sunxi {

struct payload {
    uint32_t size;
    uint8_t data[256];
};

using IpcDataCallback = std::function<int(uint32_t, uint32_t, payload*)>;

class Ipc {
public:
    static std::unique_ptr<Ipc> server();
    static std::unique_ptr<Ipc> client();

    Ipc() = default;
   ~Ipc();
    void registerDataCallback(IpcDataCallback cb);
    int call(uint32_t cmd, uint32_t params, uint32_t *ack, payload *userdat);

    struct request {
        pid_t pid;
        uint32_t seqnum;
        uint32_t cmd;
        uint32_t params;
    };

    struct response {
        uint32_t seqnum;
        int ret;
        uint32_t ack;
        payload userdat;
    };

private:
    int init();
    int initAsClient();
    void threadLoop();
    void onDataReceived();
    void responseToClient(pid_t pid, struct response& r);

    const char *SERVER_FIFO = "/data/local/tmp/displog";
    const char *CLIENT_TEMPLATE = "/data/local/tmp/displog_client.%ld";

    std::thread mThread;
    mutable std::mutex mLock;
    mutable std::condition_variable mCondition;

    uint32_t mSeqNumber = 0;

    int mServerFd = -1;
    int mClientFd = -1;
    std::string mClientFifo;
    IpcDataCallback mIpcDataProcessPfn = nullptr;
};

} // namespace sunxi
#endif

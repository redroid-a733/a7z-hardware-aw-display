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

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "ipc.h"

const int POLL_TIMEOUT = 100;

namespace sunxi {

#define DLOGE(fmt, args...) fprintf(stderr, fmt "\n", ##args)

/* static */
std::unique_ptr<Ipc> Ipc::server()
{
    std::unique_ptr<Ipc> ipc(new Ipc());
    if (ipc->init() != 0) {
        ipc.reset(nullptr);
    }
    return ipc;
}

/* static */
std::unique_ptr<Ipc> Ipc::client()
{
    std::unique_ptr<Ipc> ipc(new Ipc());
    if (ipc->initAsClient() != 0) {
        ipc.reset(nullptr);
    }
    return ipc;
}

void Ipc::registerDataCallback(IpcDataCallback cb)
{
    mIpcDataProcessPfn = cb;
}

int Ipc::init()
{
    umask(0);
    if (mkfifo(SERVER_FIFO, S_IRUSR | S_IWUSR | S_IWGRP) == -1 && errno != EEXIST) {
        DLOGE("error mkfifo: %s", SERVER_FIFO);
        return -1;
    }

    mServerFd = open(SERVER_FIFO, O_RDONLY | O_NONBLOCK);
    if (mServerFd == -1) {
        DLOGE("error open: %s", SERVER_FIFO);
        return -1;
    }

    mThread = std::thread(&Ipc::threadLoop, this);
#ifndef __APPLE__
    pthread_setname_np(mThread.native_handle(), "ipc-thread");
#endif

    return 0;
}

int Ipc::initAsClient()
{
    umask(0);
    char *clientFifo;
    asprintf(&clientFifo, CLIENT_TEMPLATE, (long)getpid());
    mClientFifo = std::string(clientFifo);

    if (mkfifo(clientFifo, S_IRUSR | S_IWUSR | S_IWGRP) == -1 && errno != EEXIST) {
        DLOGE("error mkfifo %s", clientFifo);
        return -1;
    }

    free(clientFifo);

    return 0;
}

void Ipc::threadLoop()
{
    while (true) {
        struct pollfd pollFds[1];
        pollFds[0].fd = mServerFd;
        pollFds[0].events = POLLIN;

        int ret = poll(pollFds, 1, POLL_TIMEOUT);
        if (ret == 1) {
            if (pollFds[0].revents & POLLIN)
                onDataReceived();
        } else if (ret == 0) {
            /* poll timeout, continue */
            continue;
        } else {
            DLOGE("error poll: %d", ret);
        }
    }
}

void Ipc::onDataReceived()
{
    struct request req;

    if (read(mServerFd, &req, sizeof(struct request)) != sizeof(struct request)) {
        DLOGE("error reading request; discarding");
        return;
    }

    payload out;
    if (mIpcDataProcessPfn) {
        mIpcDataProcessPfn(req.cmd, req.params, &out);
    }

    struct response r;
    r.seqnum = req.seqnum;
    r.ret = 0;
    r.ack = 0;
    r.userdat.size = out.size;
    memcpy(r.userdat.data, out.data, out.size);
    responseToClient(req.pid, r);
}

void Ipc::responseToClient(pid_t pid, struct response& r)
{
    char* clientFifo;
    asprintf(&clientFifo, CLIENT_TEMPLATE, (long)pid);

    int clientFd = open(clientFifo, O_WRONLY);
    if (clientFd == -1) {
        DLOGE("error open '%s'", clientFifo);
        free(clientFifo);
        return;
    }

    /* Send response and close FIFO */
    if (write(clientFd, &r, sizeof(struct response)) != sizeof(struct response)) {
        DLOGE("Error writing to FIFO %s\n", clientFifo);
    }

    free(clientFifo);
    close(clientFd);
}

int Ipc::call(uint32_t cmd, uint32_t params, uint32_t *ack, payload* userdat)
{
    struct request req;
    req.pid = getpid();
    req.seqnum = mSeqNumber++;
    req.cmd = cmd;
    req.params = params;

    int serverFd = open(SERVER_FIFO, O_WRONLY);
    if (serverFd == -1) {
        DLOGE("open %s", SERVER_FIFO);
        return -1;
    }

    if (write(serverFd, &req, sizeof(struct request)) != sizeof(struct request)) {
        DLOGE("Can't write to server");
        return -1;
    }

    mClientFd = open(mClientFifo.c_str(), O_RDONLY);
    if (mClientFd == -1) {
        DLOGE("open %s", mClientFifo.c_str());
        return -1;
    }

    struct response resp;
    if (read(mClientFd, &resp, sizeof(struct response)) != sizeof(struct response)) {
        DLOGE("Can't read response from server");
        return -1;
    }

    *ack = resp.ack;
    userdat->size = resp.userdat.size;
    memcpy(userdat->data, resp.userdat.data, userdat->size);

    return 0;
}

Ipc::~Ipc()
{
    if (!mClientFifo.empty())
        unlink(mClientFifo.c_str());
    if (mClientFd > 0)
        close(mClientFd);
}

} // namespace sunxi

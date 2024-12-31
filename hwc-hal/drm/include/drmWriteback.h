/*
 * Copyright (C) 2024  Allwinnertech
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

#ifndef _SUNXI_DRM_WRITEBACK_H_
#define _SUNXI_DRM_WRITEBACK_H_

#include <future>
#include <memory>
#include <set>

#include <cutils/native_handle.h>
#include "drmConnector.h"

namespace sunxi {

class DrmBuffer;
class DrmClient;
class DrmDisplay;

class DrmWriteback {
public:
    DrmWriteback(DrmClient& client, std::unique_ptr<DrmConnector>& connector);
   ~DrmWriteback();

    int writeback(DrmDisplay* target, buffer_handle_t outbuf, int* fence);

    // writeback request data
    struct Request {
        Request() : wbcon(nullptr), outbuf(nullptr), fence(-1) {}
        DrmConnector* wbcon;
        DrmProp* fb_prop;
        DrmProp* fence_prop;
        std::shared_ptr<DrmBuffer> outbuf;
        int fence;
        std::promise<int> result;
    };

    std::unique_ptr<Request> createRequest(buffer_handle_t outbuf);
    std::unique_ptr<Request> disable();

private:
    void loadProperties();

private:
    DrmClient& mDrmClient;
    std::unique_ptr<DrmConnector> mConnector;

    // writeback specific properties
    DrmProp mWritebackFramebuffer;
    DrmProp mFormats;
    DrmProp mOutFence;

    // available writeback formats
    std::set<uint32_t> mSupportedFormats;
};

} // namespace sunxi

#endif // !_SUNXI_DRM_WRITEBACK_H_


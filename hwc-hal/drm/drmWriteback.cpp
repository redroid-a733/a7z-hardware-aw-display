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

#include "Debug.h"

#include "drmBuffer.h"
#include "drmClient.h"
#include "drmDisplay.h"
#include "drmHelper.h"
#include "drmPipeline.h"
#include "drmWriteback.h"

namespace sunxi {

DrmWriteback::DrmWriteback(DrmClient& client, std::unique_ptr<DrmConnector>& connector)
    : mDrmClient(client), mConnector(std::move(connector))
{
    loadProperties();
}

void DrmWriteback::loadProperties()
{
    DrmPropertyMap propMap = {
        {"WRITEBACK_FB_ID", &mWritebackFramebuffer},
        {"WRITEBACK_PIXEL_FORMATS", &mFormats},
        {"WRITEBACK_OUT_FENCE_PTR", &mOutFence}
    };

    ::android::base::borrowed_fd fd = mDrmClient.fd();

    // callback to parse supported writeback formats
    PropertyCallback callback = [&](const char* name, uint64_t value) {
        if (std::string("WRITEBACK_PIXEL_FORMATS").compare(name) == 0) {
            drmModePropertyBlobPtr blob;
            blob = drmModeGetPropertyBlob(fd.get(), value);
            if (!blob) {
                DLOGE("drmModeGetPropertyBlob %s failed!", name);
                return;
            }
            uint32_t* pfmt = (uint32_t*)blob->data;
            for (int i = 0; i < blob->length; i += 4) {
                uint32_t fmt = *pfmt;
                if (fmt && !mSupportedFormats.count(fmt)) {
                    mSupportedFormats.insert(fmt);
                    DLOGD_IF(kTagDRMKMS, "  writeback supported format: %s",
                            fourccToString(fmt).c_str());
                }
                pfmt++;
            }
            drmModeFreePropertyBlob(blob);
        }
    };

    if (!loadDrmProperties(
                fd.get(), mConnector->getId(), DRM_MODE_OBJECT_CONNECTOR, propMap, callback)) {
        DLOGW("Failed to load writeback connector properties.");
    }
}

std::unique_ptr<DrmWriteback::Request> DrmWriteback::createRequest(buffer_handle_t outbuf)
{
    std::unique_ptr<Request> request = std::make_unique<Request>();

    auto [createError, drmBuffer] = mDrmClient.createDrmFramebuffer(outbuf);
    if (createError == 0) {
        if (!mSupportedFormats.count(drmBuffer->mDrmFormat)) {
            DLOGE("DrmWriteback not support format: %s",
                    fourccToString(drmBuffer->mDrmFormat).c_str());
            return nullptr;
        }
        request->outbuf = drmBuffer;
    } else {
        DLOGE("DrmWriteback createDrmFramebuffer failure: %d, handle: %p", createError, outbuf);
        return nullptr;
    }

    request->wbcon = mConnector.get();
    request->fb_prop = &mWritebackFramebuffer;
    request->fence_prop = &mOutFence;

    return request;
}

std::unique_ptr<DrmWriteback::Request> DrmWriteback::disable()
{
    std::unique_ptr<Request> request = std::make_unique<Request>();
    request->wbcon = mConnector.get();
    request->fb_prop = &mWritebackFramebuffer;
    request->fence_prop = &mOutFence;
    return request;
}

int DrmWriteback::writeback(DrmDisplay* target, buffer_handle_t outbuf, int* fence)
{
    *fence = -1;

    std::unique_ptr<Request> request = createRequest(outbuf);

    if (request) {
        std::future<int> result = request->result.get_future();
        target->setWritebackReq(request.get());

        if (result.get() == 0) {
            *fence = request->fence;
            return 0;
        }
    }

    return -EINVAL;
}

DrmWriteback::~DrmWriteback() {}

} // namespace sunxi

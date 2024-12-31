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

#ifndef _SUNXI_DRM_CLIENT_H_
#define _SUNXI_DRM_CLIENT_H_

#include <xf86drm.h>
#include <xf86drmMode.h>

#include <android-base/unique_fd.h>
#include <cutils/native_handle.h>
#include <map>
#include <tuple>
#include <unordered_map>

#include "OutputBuffer.h"
#include "drmAtomicRequest.h"
#include "drmPipeline.h"

namespace sunxi {

class DrmBuffer;
class DrmWriteback;
using GemHandle = uint32_t;
constexpr int MinimalCleanupSize = 128;

class DrmClient {
public:
    ~DrmClient();

    static std::unique_ptr<DrmClient> create(const char* module);
    int init(const char* module);
    int waitVBlank(drmVBlank* vblank);
    std::vector<DrmPipeline::Info> getAvailablePipelines() const;
    std::vector<std::shared_ptr<DrmPipeline>> getPipelines() const;
    DrmPipeline* getDisplayPipelineByCrtcId(uint32_t crtcId);
    DrmWriteback* getWriteback() { return mWriteback.get(); }

    /* update display pipeline after hotplug changed */
    void updatePipelines();

    std::tuple<int, std::shared_ptr<DrmBuffer>> createDrmFramebuffer(const native_handle_t* handle);
    std::tuple<int, std::shared_ptr<DrmBuffer>> createDrmFramebuffer(const OutputBuffer_t* buf);
    int destroyDrmFramebuffer(DrmBuffer* buffer);

    int commit(DrmAtomicRequest* const req);

    /* export the dri file handle to other drm compoment */
    ::android::base::borrowed_fd fd() { return ::android::base::borrowed_fd(mFd); }

    using ConnectorVisitor = std::function<void(DrmConnector*)>;
    void traverseConnectors(const ConnectorVisitor& vistor);

    /* update pipeline mapping after hotplug */
    struct PipelineMapping {
        int displayId;
        DrmCrtc* crtc;
        DrmConnector* connector;
    };
    int remapPipelines(std::vector<PipelineMapping>& mapping);

    std::shared_ptr<DrmPipeline> getOrCreatePipeline(DrmCrtc* crtc, DrmConnector* connector);

    void dump(std::string& out);

private:
    DrmClient();
    int bindDrmPipelines();

    void addCachedElement(GemHandle key, std::shared_ptr<DrmBuffer>& value);
    std::shared_ptr<DrmBuffer> getCachedElement(GemHandle key);
    void cleanupEmptyCachedElements();
    DrmConnector* pickBestConnector(
            const DrmCrtc* crtc, std::vector<std::unique_ptr<DrmConnector>>& connectors);

    android::base::unique_fd mFd;

    std::vector<std::unique_ptr<DrmCrtc>> mCrtcs;
    std::vector<std::unique_ptr<DrmConnector>> mConnectors;
    /*
     * CRTC id to DrmPipeline maps
     */
    std::unordered_map<uint32_t, std::shared_ptr<DrmPipeline>> mPipelines;
    std::unique_ptr<DrmWriteback> mWriteback;

    /*
     * Cached drm framebuffer for performance.
     */
    std::map<GemHandle, std::weak_ptr<DrmBuffer>> mCachedHandles;
};

template <typename T>  
using DrmUniquePtr = std::unique_ptr<T, std::function<void(T *)>>;

} // namespace sunxi

#endif

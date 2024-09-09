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

#include <android-base/stringprintf.h>
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <string>
#include <vector>

#include "Debug.h"
#include "drmBuffer.h"
#include "drmClient.h"
#include "drmConnector.h"
#include "drmCrtc.h"
#include "drmHelper.h"
#include "drmPlane.h"
#include "private_handle.h"
#include "OutputBuffer.h"

using unique_fd = android::base::unique_fd;

namespace sunxi {

DrmClient::DrmClient()
{

}

DrmClient::~DrmClient()
{
    /* destroy drm vsync drm vsync thread */
    drmVsyncThread::destroy();
    DLOGI("DrmClient destroy ...");
}

std::unique_ptr<DrmClient> DrmClient::create(const char* module)
{
    auto device = std::unique_ptr<DrmClient>(new DrmClient());

    if (device->init(module) != 0)
        return {};

    return device;
}


int DrmClient::init(const char* module)
{
    mFd = unique_fd(drmOpen(module, nullptr));
    if (mFd < 0) {
        DLOGE("Open drm module '%s' failed, %s", module, strerror(errno));
        return -ENODEV;
    }

    int ret = drmSetClientCap(mFd.get(), DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
    if (ret != 0) {
        DLOGE("Failed to set universal plane cap %d", ret);
        return ret;
    }

    ret = drmSetClientCap(mFd.get(), DRM_CLIENT_CAP_ATOMIC, 1);
    if (ret != 0) {
        DLOGE("Failed to set atomic cap %d", ret);
        return ret;
    }

#ifdef DRM_CLIENT_CAP_WRITEBACK_CONNECTORS
    ret = drmSetClientCap(mFd.get(), DRM_CLIENT_CAP_WRITEBACK_CONNECTORS, 1);
    if (ret != 0) {
        DLOGI("Failed to set writeback cap %d", ret);
    }
#endif

    uint64_t cap_value = 0;
    if (drmGetCap(mFd.get(), DRM_CAP_ADDFB2_MODIFIERS, &cap_value) != 0) {
        DLOGW("drmGetCap failed. Fallback to no modifier support.");
    }

    drmSetMaster(mFd.get());
    if (drmIsMaster(mFd.get()) == 0) {
        DLOGE("DRM/KMS master access required");
        return -EPERM;
    }

    ret = bindDrmPipelines();
    if (ret != 0) {
        DLOGE("DRM/KMS failed to create display pipeline");
        return ret;
    }

    return 0;
}

std::unique_ptr<DrmConnector> DrmClient::pickBestConnector(
        const DrmCrtc* crtc, std::vector<std::unique_ptr<DrmConnector>>& connectors)
{
    std::unique_ptr<DrmConnector> result = nullptr;

    for (auto it = connectors.begin(); it != connectors.end(); ++it) {
        // ignore writeback connector
        if ((*it)->type() == DRM_MODE_CONNECTOR_WRITEBACK)
            continue;

        // check if we should bind the crtc with this connector!
        if ((*it)->compatible(crtc)) {
            // okey, we got the best connector now!
            result = std::move(*it);
            connectors.erase(it);
            break;
        }
    }

    return result;
}

int DrmClient::bindDrmPipelines()
{
    std::vector<std::unique_ptr<DrmPlane>> planes;

    auto drmPlaneResources = DrmUniquePtr<drmModePlaneRes>(
        drmModeGetPlaneResources(mFd.get()),
        [](drmModePlaneRes* it) { drmModeFreePlaneResources(it); });

    if (!drmPlaneResources) {
        DLOGE("Failed to get DRM plane resources");
        return -ENODEV;
    }

    /* init all planes */
    for (uint32_t i = 0; i < drmPlaneResources->count_planes; ++i) {
        const uint32_t planeId = drmPlaneResources->planes[i];

        auto plane = DrmPlane::create(mFd, planeId);
        if (!plane) {
            DLOGE("%s: Failed to create DRM Plane.", __FUNCTION__);
            return -ENODEV;
        }
        planes.emplace_back(std::move(plane));
    }

    auto res = DrmUniquePtr<drmModeRes>(drmModeGetResources(mFd.get()),
                                        [](drmModeRes* it) { drmModeFreeResources(it); });
    if (!res) {
        DLOGE("Failed to get DrmClient resources");
        return -ENODEV;
    }

    std::vector<std::unique_ptr<DrmCrtc>> crtcs;
    std::vector<std::unique_ptr<DrmEncoder>> encoders;
    std::vector<std::unique_ptr<DrmConnector>> connectors;

    /*
     * 1. create all CRTCs
     */
    for (uint32_t crtcIndex = 0; crtcIndex < res->count_crtcs; crtcIndex++) {
        const uint32_t crtcId = res->crtcs[crtcIndex];

        auto crtc = DrmCrtc::create(mFd, crtcId, crtcIndex);
        if (!crtc) {
            DLOGE("%s: Failed to create DRM CRTC.", __FUNCTION__);
            return -ENODEV;
        }
        crtcs.emplace_back(std::move(crtc));
    }

    /*
     * 2. create all Encoders
     */
    for (uint32_t i = 0; i < res->count_encoders; i++) {
        drmModeEncoderPtr e = drmModeGetEncoder(mFd.get(), res->encoders[i]);
        if (!e) {
            DLOGE("Failed to get encoder %d", res->encoders[i]);
            return -ENODEV;
        }

        /*
         * try to find which crtc bind to this encoder.
         */
        DrmCrtc* current = NULL;
        for (const auto& crtc : crtcs) {
            if (crtc->getId() == e->crtc_id) {
                current = crtc.get();
                break;
            }
        }

        std::unique_ptr<DrmEncoder> encoder =
                DrmEncoder::create(e->encoder_id, e->encoder_type, current, e->possible_crtcs);
        encoders.push_back(std::move(encoder));

        DLOGI("Encoder: %d type %-8s CRTC %p possible_crtcs %08x", e->encoder_id,
              drmEncoderName(e->encoder_type), current, e->possible_crtcs);
        drmModeFreeEncoder(e);
    }

    /*
     * 2. create all Connectors
     */
    for (uint32_t i = 0; i < res->count_connectors; ++i) {
        const uint32_t connectorId = res->connectors[i];

        auto connector = DrmConnector::create(mFd, connectorId);
        if (!connector) {
            DLOGE("%s: Failed to create DRM Connector.", __FUNCTION__);
            return -ENODEV;
        }
        connector->setEncoder(encoders);

        if (mWriteback == nullptr && connector->type() == DRM_MODE_CONNECTOR_WRITEBACK) {
            mWriteback = std::make_unique<DrmWriteback>(*this, connector);
            continue;
        }
        connectors.emplace_back(std::move(connector));
    }

    DLOGI("%zu CRTCs, %zu CONNECTORs, %zu PLANEs", crtcs.size(), connectors.size(), planes.size());

    uint32_t internalId = 0;
    for (auto itr = crtcs.begin(); itr != crtcs.end();) {
        std::unique_ptr<DrmCrtc> crtc = std::move(*itr);
        std::unique_ptr<DrmConnector> connector = pickBestConnector(crtc.get(), connectors);
        if (!connector) {
            DLOGW("%s: not suitable connector for CRTC.%d, ignore this crtc!", __FUNCTION__,
                  crtc->getId());
            ++itr;
            continue;
        }

        /* filter out all compatible planes */
        std::vector<std::unique_ptr<DrmPlane>> compatiblePlanes;
        for (auto planeIt = planes.begin(); planeIt != planes.end();) {
            if ((*planeIt)->isCompatibleWith(*crtc)) {
                compatiblePlanes.push_back(std::move(*planeIt));
                planeIt = planes.erase(planeIt);
            } else
                ++planeIt;
        }

        if (compatiblePlanes.empty()) {
            DLOGE("%s: Failed to find plane for CRTC.%d", __FUNCTION__, crtc->getId());
            return -EINVAL;
        }

        uint32_t crtcId = crtc->getId();
        auto pipeline = DrmPipeline::create(*this, internalId, std::move(crtc),
                                            std::move(connector), compatiblePlanes);
        if (!pipeline) {
            DLOGE("%s: Failed to find plane for CRTC.%d", __FUNCTION__, crtcId);
            continue;
            ++itr;
        }

        mPipelines.emplace(crtcId, std::move(pipeline));
        itr = crtcs.erase(itr);
        internalId++;
    }

    LOG_ALWAYS_FATAL_IF(internalId == 0, "not any available drm pipeline !");

    return 0;
}

int DrmClient::waitVBlank(drmVBlank* vblank) {
    return drmWaitVBlank(mFd.get(), vblank);
}

std::vector<DrmPipeline::Info> DrmClient::getAvailablePipelines() const
{
    std::vector<DrmPipeline::Info> ret;

    for (const auto& it: mPipelines) {
        auto info = it.second->getPipelineInfo();
        ret.push_back(info);
    }
    return ret;
}

std::vector<DrmPipeline*> DrmClient::getPipelines() const
{
    std::vector<DrmPipeline*> ret;
    for (const auto& it : mPipelines) ret.push_back(it.second.get());
    return ret;
}

DrmPipeline* DrmClient::getDisplayPipelineByCrtcId(uint32_t crtcId)
{
    if (mPipelines.count(crtcId))
        return mPipelines[crtcId].get();
    return nullptr;
}

void DrmClient::updatePipelines()
{
    for (const auto& it : mPipelines) {
        it.second->update();
    }
}

std::tuple<int, std::shared_ptr<DrmBuffer>> DrmClient::createDrmFramebuffer(
        const native_handle_t* handle)
{
    DTRACE_FUNC();

    const private_handle_t* phandle = from(handle);
    if (phandle == nullptr) {
        DLOGE("invalid native_handle_t");
        return std::make_tuple(-1, nullptr);
    }

    uint32_t primeHandle = 0;
    int ret = 0;
    {
        DTRACE_NAME("drmPrimeFDToHandle");
        ret = drmPrimeFDToHandle(mFd.get(), phandle->share_fd, &primeHandle);
        if (ret) {
            DLOGE("drmPrimeFDToHandle failed: %s (errno %d)", strerror(errno), errno);
            return std::make_tuple(-1, nullptr);
        }
    }

    std::shared_ptr<DrmBuffer> cachedBuffer = getCachedElement(primeHandle);
    if (cachedBuffer)
        return std::make_tuple(0, cachedBuffer);

    auto buffer = std::shared_ptr<DrmBuffer>(new DrmBuffer(*this));
    buffer->init(primeHandle, phandle);

    {
        DTRACE_NAME("drmModeAddFB2");
        uint32_t framebuffer = 0;
        if (DRM_BIT_MASK_EQ(buffer->mModifiers[0], DRM_FORMAT_MOD_ARM_AFBC(0)) ||
                DRM_BIT_MASK_EQ(buffer->mModifiers[0], DRM_FORMAT_MOD_PVR_FBCDC(0))) {
            ret = drmModeAddFB2WithModifiers(mFd.get(), buffer->mWidth, buffer->mHeight,
                                             buffer->mDrmFormat, buffer->mPlaneHandles,
                                             buffer->mPlanePitches, buffer->mPlaneOffsets,
                                             buffer->mModifiers, &framebuffer,
                                             DRM_MODE_FB_MODIFIERS);
        } else {
            ret = drmModeAddFB2(mFd.get(), buffer->mWidth, buffer->mHeight, buffer->mDrmFormat,
                                buffer->mPlaneHandles, buffer->mPlanePitches, buffer->mPlaneOffsets,
                                &framebuffer, 0);
        }
        if (ret) {
            const int* aligns = getAwByteAlign(phandle);
            DLOGE("drmModeAddFB2 failed: %s (errno %d)", strerror(errno), errno);
            DLOGE("drmModeAddFB2 failed: size=%dx%d format=%s modifier=0x%" PRIx64, buffer->mWidth, buffer->mHeight, fourccToString(buffer->mDrmFormat).c_str(), buffer->mModifiers[0]);
            DLOGE("drmModeAddFB2 failed: pitches: %d-%d-%d offsets: %d-%d-%d", buffer->mPlanePitches[0], buffer->mPlanePitches[1], buffer->mPlanePitches[2], buffer->mPlaneOffsets[0], buffer->mPlaneOffsets[1], buffer->mPlaneOffsets[2]);
            DLOGE("drmModeAddFB2 failed: aw byte align: %d-%d-%d", aligns[0], aligns[1], aligns[2]);
            return std::make_tuple(-1, nullptr);
        }
        buffer->mDrmFramebuffer = framebuffer;
    }

    // cache the new drm buffer
    addCachedElement(primeHandle, buffer);

    return std::make_tuple(0, std::shared_ptr<DrmBuffer>(buffer));
}

std::tuple<int, std::shared_ptr<DrmBuffer>> DrmClient::createDrmFramebuffer(
        const OutputBuffer_t* buf)
{
    DTRACE_FUNC();

    if (buf == nullptr || buf->buffer == nullptr) {
        DLOGE("invalid OutputBuffer_t");
        return std::make_tuple(-1, nullptr);
    }

    uint32_t primeHandle = 0;
    int ret = 0;
    {
        DTRACE_NAME("drmPrimeFDToHandle");
        ret = drmPrimeFDToHandle(mFd.get(), buf->buffer->handle, &primeHandle);
        if (ret) {
            DLOGE("drmPrimeFDToHandle failed: %s (errno %d)", strerror(errno), errno);
            return std::make_tuple(-1, nullptr);
        }
    }

    std::shared_ptr<DrmBuffer> cachedBuffer = getCachedElement(primeHandle);
    if (cachedBuffer)
        return std::make_tuple(0, cachedBuffer);

    auto buffer = std::shared_ptr<DrmBuffer>(new DrmBuffer(*this));
    buffer->init(primeHandle, buf);

    {
        DTRACE_NAME("drmModeAddFB2");
        uint32_t framebuffer = 0;
        if (buffer->mModifiers[0] & DRM_FORMAT_MOD_ARM_AFBC(0)) {
            ret = drmModeAddFB2WithModifiers(mFd.get(), buffer->mWidth, buffer->mHeight,
                                             buffer->mDrmFormat, buffer->mPlaneHandles,
                                             buffer->mPlanePitches, buffer->mPlaneOffsets,
                                             buffer->mModifiers, &framebuffer,
                                             DRM_MODE_FB_MODIFIERS);
        } else {
            ret = drmModeAddFB2(mFd.get(), buffer->mWidth, buffer->mHeight, buffer->mDrmFormat,
                                buffer->mPlaneHandles, buffer->mPlanePitches, buffer->mPlaneOffsets,
                                &framebuffer, 0);
        }
        if (ret) {
            DLOGE("drmModeAddFB2 failed: %s (errno %d)", strerror(errno), errno);
            DLOGE("drmModeAddFB2 failed: size=%dx%d format=%s", buffer->mWidth, buffer->mHeight, fourccToString(buffer->mDrmFormat).c_str());
            return std::make_tuple(-1, nullptr);
        }
        buffer->mDrmFramebuffer = framebuffer;
    }

    // cache the new drm buffer
    addCachedElement(primeHandle, buffer);

    return std::make_tuple(0, std::shared_ptr<DrmBuffer>(buffer));
}

int DrmClient::destroyDrmFramebuffer(DrmBuffer* buffer)
{
    if (buffer->mDrmFramebuffer) {
        uint32_t framebuffer = *buffer->mDrmFramebuffer;
        if (drmModeRmFB(mFd.get(), framebuffer)) {
            DLOGE("drmModeRmFB failed: %s (errno %d)", strerror(errno), errno);
            return -1;
        }
        buffer->mDrmFramebuffer.reset();
    }

    if (buffer->mPlaneHandles[0]) {
        struct drm_gem_close gem_close = {};
        gem_close.handle = buffer->mPlaneHandles[0];
        if (drmIoctl(mFd.get(), DRM_IOCTL_GEM_CLOSE, &gem_close)) {
            DLOGE("DRM_IOCTL_GEM_CLOSE failed: %s (errno %d)", strerror(errno), errno);
            return -1;
        }
    }

    return 0;
}

int DrmClient::commit(DrmAtomicRequest* const req)
{
    DTRACE_NAME("DrmClient::commit");

    if (!req)
        return -EINVAL;

    bool success = req->commit(mFd);
    if (!success) {
        DLOGE("DrmClient::commit failed!");
        return -1;
    }
    return 0;
}

void DrmClient::addCachedElement(GemHandle key, std::shared_ptr<DrmBuffer>& value)
{
    if (value) {
        mCachedHandles[key] = value;
        cleanupEmptyCachedElements();
    }
}

std::shared_ptr<DrmBuffer> DrmClient::getCachedElement(GemHandle key)
{
    auto iter = mCachedHandles.find(key);

    if (iter != mCachedHandles.end()) {
        if (auto drmbuf = iter->second.lock()) {
            return drmbuf;
        }
        mCachedHandles.erase(iter);
    }

    return nullptr;
}

void DrmClient::cleanupEmptyCachedElements()
{
    for (auto it = mCachedHandles.begin(); it != mCachedHandles.end();) {
        if (it->second.expired()) {
            it = mCachedHandles.erase(it);
        } else {
            ++it;
        }
    }
}

using android::base::StringPrintf;

void DrmClient::dump(std::string& out)
{
    int index = 0;

    out += StringPrintf("\nPipeline(s):\n");
    for (const auto& it : mPipelines) {
        out += StringPrintf("\t[%d] -----------------------------------\n", index++);
        out += it.second->toString();
    }
}

} // namespace sunxi

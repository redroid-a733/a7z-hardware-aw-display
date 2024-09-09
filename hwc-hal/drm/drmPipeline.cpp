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
#include <xf86drmMode.h>
#include <set>

#include "Debug.h"
#include "Layer.h"
#include "Rect.h"
#include "sunxi_drm.h"

#include "drmBuffer.h"
#include "drmClient.h"
#include "drmHelper.h"
#include "drmPipeline.h"
#include "syncfence.h"

using android::base::StringPrintf;

namespace sunxi {

std::unique_ptr<DrmPipeline> DrmPipeline::create(DrmClient& client, uint32_t id,
        std::unique_ptr<DrmCrtc> crtc, std::unique_ptr<DrmConnector> connector,
        std::vector<std::unique_ptr<DrmPlane>>& planes)
{
    DLOGI("create DrmPipeline id=%d plane count %d", id, planes.size());
    return std::unique_ptr<DrmPipeline>(
        new DrmPipeline(client, id, std::move(crtc), std::move(connector), planes));
}

int DrmPipeline::initBootstrpMode(const DrmMode* mode)
{
    std::lock_guard<std::mutex> lock(mConnectorLock);
    return mConnector->initBootstrpMode(mode);
}

DrmPipeline::Info DrmPipeline::getPipelineInfo() const
{
    std::vector<DrmPlane::FeatureInfo> planeFeatures;
    int maxSlot = 4;
    int gammaLutSize = 0;

    // correct all the plane feature
    std::for_each(mPlanes.cbegin(), mPlanes.cend(), [&](const std::unique_ptr<DrmPlane>& plane) {
        planeFeatures.push_back(plane->feature());
        maxSlot = std::min(maxSlot, plane->getOverlayCount() + 1);
    });

    // sunxi display hw have two version gamma lut: 8bit or 10bit
    gammaLutSize = mCrtc->getGammaLutSizeProperty().getValue();
    if (gammaLutSize != 256 && gammaLutSize != 1024) {
        gammaLutSize = 0;
    }

    std::lock_guard<std::mutex> lock(mConnectorLock);

    Info info = {
        mCrtc->getId(),
        mConnector->mType,
        mConnector->mStatus,
        mConnector->priority(),
        mConnector->getActiveModeId(),
        mConnector->width(),
        mConnector->height(),
        mConnector->getRefreshRate(),
        maxSlot,
        gammaLutSize,
        std::move(planeFeatures)
    };

    return info;
}

template <typename T>
uint64_t addressToUint(T* pointer)
{
    return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(pointer));
}

static inline void cleanOverlayProps(DrmAtomicRequest* request, DrmPlane* plane)
{
    for (int i = 0; i < plane->getOverlayCount(); ++i) {
        const OverlayProps* props = plane->getOverlayProps(i);
        if (props) {
            request->set(plane->getId(), props->framebuffer, 0);
        }
    }
}

int DrmPipeline::commit(AtomicCommitArgs& args)
{
    DTRACE_NAME("DrmPipeline::commit");

    int fenceFd = -1;
    auto request = DrmAtomicRequest::create();

    if (!request) {
        DLOGE("failed to create atomic request.");
        return -ENOMEM;
    }

    if (args.active) {
        int pipelineState = *args.active ? 1 : 0;

        if (setupPipeline(request.get(), pipelineState) != true) {
            DLOGE("failed to setup pipeline active state.");
            return -EINVAL;
        }
        request->enableSyncMode();
    } else {
        request->set(mCrtc->getId(), mCrtc->getOutFenceProperty(), addressToUint(&fenceFd));

        std::set<uint32_t> usedPlaneIds;
        for (size_t i = 0; i < args.composition.size(); i++) {
            if (setupPlaneState(request.get(), &args.composition[i]) == true) {
                usedPlaneIds.insert(args.composition[i].planeId);
            }
        }

        // disable unuse planes
        std::for_each(
                mPlanes.cbegin(), mPlanes.cend(), [&](const std::unique_ptr<DrmPlane>& plane) {
                    if (usedPlaneIds.count(plane->getId()) == 0) {
                        request->set(plane->getId(), plane->getCrtcProperty(), 0);
                        request->set(plane->getId(), plane->getFbProperty(), 0);
                        cleanOverlayProps(request.get(), plane.get());
                    }
                });

        // other configs for crtc or connector
        setupMode(request.get(), args.metadata);
        setupColorEnhance(request.get(), args.metadata);
        setupEnhanceDemo(request.get(), args.metadata);
        setupGammaLut(request.get(), args.metadata);
        setupWriteback(request.get(), args.metadata);
        setupColorMatrix(request.get(), args.metadata);
    }

    if (mDrmClient.commit(request.get()) != 0) {
        DLOGE("CRTC.%3d failed to atomic commit pipeline !", mCrtc->getId());
        mCommitErrorCount++;
        DTRACE_INT(mDebugTag.c_str(), mCommitErrorCount & 0x1);
        return -EINVAL;
    }

    /* update the active mode and etc */
    updatePipeline(args.metadata);
    finishWriteback(args.metadata);

    args.outFence = ::android::base::unique_fd(fenceFd);
    return 0;
}

static uint64_t getBlendEnumValue(HWC2::BlendMode mode, const DrmProp& prop)
{
    uint64_t blend = UINT64_MAX;
    int err = 0;

    switch (mode) {
        case HWC2::BlendMode::Premultiplied:
            std::tie(blend, err) = prop.getEnumValue("Pre-multiplied");
            break;
        case HWC2::BlendMode::Coverage:
            std::tie(blend, err) = prop.getEnumValue("Coverage");
            break;
        case HWC2::BlendMode::None:
        default:
            std::tie(blend, err) = prop.getEnumValue("None");
            break;
    }

    if (err != 0)
        DLOGE("DrmProp::getEnumValue() failed !");

    return blend;
}

int DrmPipeline::createFrameBuffer(OutputImage* image, Metadata* metadata)
{
    if (image->layer->transform() != HWC2::Transform::None && image->rotBuffer) {
        // rotated layer buffer
        DTRACE_SCOPED("rotBuffer");
        auto [createError, drmBuffer] = mDrmClient.createDrmFramebuffer(image->rotBuffer->buffer);
        if (createError == 0) {
            image->framebuffer = drmBuffer;
            metadata->crop = Rect(image->rotBuffer->crop);
            metadata->acquireFence = image->rotBuffer->fence.get();
        } else {
            DLOGE("failed to createDrmFramebuffer for rotated buffer: %d", createError);
            return -1;
        }
    } else if (image->ppBuffer) {
        // postprocess buffer
        DTRACE_SCOPED("ppBuffer");
        auto [createError, drmBuffer] = mDrmClient.createDrmFramebuffer(image->ppBuffer->buffer);
        if (createError == 0) {
            image->framebuffer = drmBuffer;
            metadata->crop = Rect(image->ppBuffer->width, image->ppBuffer->height);
            metadata->acquireFence = image->ppBuffer->fence.get();
        } else {
            DLOGE("failed to createDrmFramebuffer for postprocess buffer: %d", createError);
            return -1;
        }
    } else {
        // layer buffer & soild layer
        DTRACE_SCOPED("sfBuffer");
        buffer_handle_t bufhandle = image->layer->bufferHandle();
        if (!bufhandle && isSoildLayer(image->layer)) {
            /*
             * setup dummy framebuffer for solid color layer,
             * to make DRM/KMS driver framework happy !
             */
            bufhandle = DrmBufferHelper::getInstance().getDummyDrmBuffer();
        }

        auto [createError, drmBuffer] = mDrmClient.createDrmFramebuffer(bufhandle);
        if (createError == 0) {
            image->framebuffer = drmBuffer;

            if (isSoildLayer(image->layer)) {
                metadata->crop = DrmBufferHelper::getInstance().getDummyBufferBounds();
                metadata->acquireFence = -1;
            } else {
                metadata->crop = Rect(image->layer->sourceCrop());
                metadata->acquireFence = image->layer->acquireFence();
            }
        } else {
            DLOGE("failed to createDrmFramebuffer: %d, handle: %d zpos: %d", createError,
                    image->layer->bufferHandle(), image->layer->zOrder());
            return -1;
        }
    }

    return 0;
}

android::base::unique_fd DrmPipeline::mergeFenceFd(const std::vector<Metadata>& in)
{
    android::base::unique_fd fd(-1);
    for (int i = 0; i < in.size(); ++i) {
        fd.reset(fence_merge("hwcacquire", fd.get(), in[i].acquireFence));
    }
    return fd;
}

bool DrmPipeline::setupPlaneState(DrmAtomicRequest* request, LayerData* in)
{
    DTRACE_FUNC();

    /*
     * input layer should not be nullptr !!!
     */
    if (CC_UNLIKELY(in->images[0] == nullptr)) {
        return false;
    }

    // find the target plane
    auto planeIt = std::find_if(mPlanes.begin(), mPlanes.end(),
                                [&](const std::unique_ptr<DrmPlane>& plane) {
                                    return plane->getId() == in->planeId;
                                });

    if (planeIt == std::end(mPlanes)) {
        DLOGE("Cant find drm plane!, mId=%d", in->planeId);
        return false;
    }

    std::unique_ptr<DrmPlane>& plane = *planeIt;

    // create all drm framebuffer
    std::vector<Metadata> metadata;
    metadata.reserve(in->images.size());
    for (auto& img : in->images) {
        Metadata m;
        if (createFrameBuffer(img.get(), &m) != 0) {
            return false;
        }
        metadata.push_back(std::move(m));
    }

    OutputImage* image = in->images[0].get();
    Rect displayFrame(image->layer->displayFrame());
    displayFrame = mScreenTransform->transform(displayFrame);
    Rect crop(metadata[0].crop);
    uint16_t alpha = std::lround(image->layer->alpha() * UINT16_MAX);
    HWC2::BlendMode blend =
            isSoildLayer(image->layer) ? HWC2::BlendMode::Coverage : image->layer->blending();

    bool okay = true;
    okay &= request->set(plane->getId(), plane->getCrtcProperty(), mCrtc->getId());
    okay &= request->set(plane->getId(), plane->getZorderProperty(), in->zorder);
    okay &= request->set(plane->getId(), plane->getCrtcXProperty(), displayFrame.left);
    okay &= request->set(plane->getId(), plane->getCrtcYProperty(), displayFrame.top );
    okay &= request->set(plane->getId(), plane->getCrtcWProperty(), displayFrame.width() );
    okay &= request->set(plane->getId(), plane->getCrtcHProperty(), displayFrame.height());
    okay &= request->set(plane->getId(), plane->getSrcXProperty(), crop.left << 16);     /* in 16.16 fixed point. */
    okay &= request->set(plane->getId(), plane->getSrcYProperty(), crop.top  << 16);     /* in 16.16 fixed point. */
    okay &= request->set(plane->getId(), plane->getSrcWProperty(), crop.width()  << 16); /* in 16.16 fixed point. */
    okay &= request->set(plane->getId(), plane->getSrcHProperty(), crop.height() << 16); /* in 16.16 fixed point. */
    okay &= request->set(plane->getId(), plane->getAlphaProperty(), alpha);
    okay &= request->set(plane->getId(), plane->getBlendModeProperty(), getBlendEnumValue(blend, plane->getBlendModeProperty()));

    in->fence = mergeFenceFd(metadata);
    const DrmBuffer* buffer = image->framebuffer.get();
    okay &= request->set(plane->getId(), plane->getFbProperty(), *buffer->mDrmFramebuffer);
    okay &= request->set(plane->getId(), plane->getInFenceProperty(), in->fence.get());

    if (isSoildLayer(image->layer)) {
        hwc_color_t color = image->layer->solidColor();
        uint32_t argb = (color.a << 24) | (color.r << 16) | (color.g << 8) | color.b;
        okay &= request->set(plane->getId(), plane->getSolidColorProperty(), argb);
    } else {
        okay &= request->set(plane->getId(), plane->getSolidColorProperty(), 0);
    }

    /* handle vendor overlay layer */
    setupOverlayProperties(request, plane.get(), in, metadata);

    DLOGD_IF(kTagDRMKMS, "setup drm plane [%d] zorder=%d", plane->getId(), in->zorder);
    return okay;
}

bool DrmPipeline::setupOverlayProperties(
        DrmAtomicRequest* request, DrmPlane* plane, LayerData* in, std::vector<Metadata>& metadatas)
{
    int usedOverlay = 0;
    bool okay = true;

    // overlay layer begin form images[1]
    for (int i = 1; i < in->images.size(); ++i) {
        const OverlayProps* props = plane->getOverlayProps(i - 1);
        if (!props) {
            DLOGE("plane not support overlay.%d", i);
            return false;
        }

        OutputImage* image = in->images[i].get();
        Rect displayFrame(image->layer->displayFrame());
        displayFrame = mScreenTransform->transform(displayFrame);
        Rect crop(metadatas[i].crop);
        uint16_t alpha = std::lround(image->layer->alpha() * UINT16_MAX);
        HWC2::BlendMode blend = image->layer->blending();
        const DrmBuffer* buffer = image->framebuffer.get();

        okay &= request->set(plane->getId(), props->window[0], displayFrame.left);
        okay &= request->set(plane->getId(), props->window[1], displayFrame.top);
        okay &= request->set(plane->getId(), props->window[2], displayFrame.width());
        okay &= request->set(plane->getId(), props->window[3], displayFrame.height());
        okay &= request->set(plane->getId(), props->crop[0],     crop.left << 16); /* in 16.16 fixed point. */
        okay &= request->set(plane->getId(), props->crop[1],      crop.top << 16); /* in 16.16 fixed point. */
        okay &= request->set(plane->getId(), props->crop[2],  crop.width() << 16); /* in 16.16 fixed point. */
        okay &= request->set(plane->getId(), props->crop[3], crop.height() << 16); /* in 16.16 fixed point. */
        okay &= request->set(plane->getId(), props->alpha, alpha);
        okay &= request->set(plane->getId(), props->blendMode, getBlendEnumValue(blend, plane->getBlendModeProperty()));
        okay &= request->set(plane->getId(), props->framebuffer, *buffer->mDrmFramebuffer);

        usedOverlay++;
    }

    // clean the unuse overlay
    for (int i = usedOverlay; i < plane->getOverlayCount(); ++i) {
        const OverlayProps* props = plane->getOverlayProps(i);
        if (props) {
            okay &= request->set(plane->getId(), props->framebuffer, 0);
        }
    }

    return true;
}

bool DrmPipeline::setupColorEnhance(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true;

    if (metadata.enhance) {
        okay &= request->set(mCrtc->getId(), mCrtc->getBrightnessProperty(), metadata.enhance->brightness);
        okay &= request->set(mCrtc->getId(), mCrtc->getContrastProperty(), metadata.enhance->contrast);
        okay &= request->set(mCrtc->getId(), mCrtc->getSaturationProperty(), metadata.enhance->saturation);
        okay &= request->set(mCrtc->getId(), mCrtc->getHueProperty(), metadata.enhance->hue);
    }

    return okay;
}

bool DrmPipeline::setupEnhanceDemo(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true, enable;
    unsigned backendBlob = 0;
    unsigned frontendBlob = 0;
    struct de_backend_data backend;
    struct de_frontend_data frontend;
    int w, h, ret = 0;

    if (metadata.demo_mode) {
        DLOGI("update demo");
        memset(&backend, 0, sizeof(backend));
        memset(&frontend, 0, sizeof(frontend));
        enable = metadata.demo_mode->enable;
        w = metadata.demo_mode->demo_vsplit ? 50 : 100;
        h = metadata.demo_mode->demo_vsplit ? 100 : 50;

#define SET_PQ_MODULE_DEMO_MODE(type, module)           \
    do {                                                \
        type.module##_para.dirty = COMMIT_DIRTY_MASK;   \
        type.module##_para.commit.dirty = PQ_DEMO_DIRTY;\
        type.module##_para.commit.demo_en = enable;     \
        type.module##_para.commit.demo_w = w;           \
        type.module##_para.commit.demo_h = h;           \
    } while (0)

        SET_PQ_MODULE_DEMO_MODE(backend, deband);
        SET_PQ_MODULE_DEMO_MODE(backend, gamma);
        SET_PQ_MODULE_DEMO_MODE(frontend, snr);
        SET_PQ_MODULE_DEMO_MODE(frontend, dci);
        SET_PQ_MODULE_DEMO_MODE(frontend, fcm);
        SET_PQ_MODULE_DEMO_MODE(frontend, sharp);

        ret |= drmModeCreatePropertyBlob(mDrmClient.fd().get(), &backend,
                    sizeof(backend), &backendBlob);
        ret |= drmModeCreatePropertyBlob(mDrmClient.fd().get(), &frontend,
                    sizeof(frontend), &frontendBlob);
        if (ret) {
            DLOGW("drmModeCreatePropertyBlob error, demo mode update failed !");
            return false;
        }

        okay &= request->set(mCrtc->getId(), mCrtc->getBackendDataProperty(), backendBlob);

        std::for_each(mPlanes.cbegin(), mPlanes.cend(), [&](const std::unique_ptr<DrmPlane>& plane) {
                okay &= request->set(plane->getId(), plane->getFrontendDataProperty(), frontendBlob);
            });
        }
    return okay;
}

bool DrmPipeline::setupGammaLut(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true;

    if (metadata.gamma_lut_size > 0 && metadata.gamma_lut) {
        unsigned blob = 0;
        drmModeCreatePropertyBlob(mDrmClient.fd().get(), metadata.gamma_lut.get(),
                sizeof(drm_color_lut) * metadata.gamma_lut_size, &blob);
        if (!blob) {
            DLOGW("drmModeCreatePropertyBlob error, gamma lut update failed !");
            return false;
        }

        okay &= request->set(mCrtc->getId(), mCrtc->getGammaLutProperty(), blob);
    }

    return okay;
}

bool DrmPipeline::setupColorMatrix(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true;
    long long kMatrix[12];

    if (metadata.matrix) {
        unsigned blob = 0;

        /* 1. transpose
         * 2. * 0x1000000000000 for driver
         */
        kMatrix[0] = metadata.matrix->Matrix[0]   * 0x1000000000000;
        kMatrix[1] = metadata.matrix->Matrix[4]   * 0x1000000000000;
        kMatrix[2] = metadata.matrix->Matrix[8]   * 0x1000000000000;
        kMatrix[3] = metadata.matrix->Matrix[12]  * 0x1000000000000;
        kMatrix[4] = metadata.matrix->Matrix[1]   * 0x1000000000000;
        kMatrix[5] = metadata.matrix->Matrix[5]   * 0x1000000000000;
        kMatrix[6] = metadata.matrix->Matrix[9]   * 0x1000000000000;
        kMatrix[7] = metadata.matrix->Matrix[13]  * 0x1000000000000;
        kMatrix[8] = metadata.matrix->Matrix[2]   * 0x1000000000000;
        kMatrix[9] = metadata.matrix->Matrix[6]   * 0x1000000000000;
        kMatrix[10] = metadata.matrix->Matrix[10] * 0x1000000000000;
        kMatrix[11] = metadata.matrix->Matrix[14] * 0x1000000000000;

        drmModeCreatePropertyBlob(mDrmClient.fd().get(), &kMatrix[0],
                sizeof(kMatrix), &blob);
        if (!blob) {
            DLOGW("drmModeCreatePropertyBlob error, colorMatrix update failed !");
            return false;
        }

        okay &= request->set(mCrtc->getId(), mCrtc->getColorMatrixProperty(), blob);
    }

    return okay;
}

bool DrmPipeline::setupWriteback(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true;

    if (metadata.writeback) {
        DrmWriteback::Request* wbreq = *metadata.writeback;
        request->set(wbreq->wbcon->getId(), wbreq->wbcon->getCrtcProperty(), mCrtc->getId());
        request->set(wbreq->wbcon->getId(), *wbreq->fb_prop, *wbreq->outbuf->mDrmFramebuffer);
        request->set(wbreq->wbcon->getId(), *wbreq->fence_prop, addressToUint(&wbreq->fence));
    }
    return okay;
}

void DrmPipeline::finishWriteback(PipelineMetadata& metadata)
{
    if (metadata.writeback) {
        DrmWriteback::Request* wbreq = *metadata.writeback;
        metadata.writeback = std::nullopt;
        wbreq->result.set_value(0);
    }
}

bool DrmPipeline::setupPipeline(DrmAtomicRequest* request, int active)
{
    DTRACE_NAME(__FUNCTION__);
    std::lock_guard<std::mutex> lock(mConnectorLock);

    bool okay = true;
    okay &= request->set(mCrtc->getId(), mCrtc->getActiveProperty(), active);
    if (active) {
        okay &= request->set(mConnector->getId(), mConnector->getCrtcProperty(), mCrtc->getId());
        okay &= request->set(mCrtc->getId(), mCrtc->getModeProperty(),
                             mConnector->getDefaultMode()->getBlobId());
    }

    return okay;
}

bool DrmPipeline::setupMode(DrmAtomicRequest* request, PipelineMetadata& metadata)
{
    bool okay = true;
    if (metadata.mode) {
        okay &= request->set(mCrtc->getId(), mCrtc->getModeProperty(), *metadata.mode);
    }
    return okay;
}

void DrmPipeline::updatePipeline(PipelineMetadata& metadata)
{
    std::lock_guard<std::mutex> lock(mConnectorLock);

    if (metadata.mode) {
        mConnector->setActiveMode(*metadata.mode);
        metadata.mode = std::nullopt;
    }
}

void DrmPipeline::update()
{
    std::lock_guard<std::mutex> lock(mConnectorLock);
    mConnector->syncFromHardware(mDrmClient.fd());
}

std::shared_ptr<drmVsyncThread>& DrmPipeline::createVsyncThread()
{
    return drmVsyncThread::get(mDrmClient);
}

std::string DrmPipeline::toString() const
{
    std::string out;
    std::lock_guard<std::mutex> lock(mConnectorLock);

    out += StringPrintf("\t\t     crtc : [%4d]\n", mCrtc->getId());
    out += StringPrintf("\t\tconnector : [%4d] %s %dx%d@%.2fHz connection : %s\n",
                        mConnector->getId(), drmConnectorName(mConnector->mType),
                        mConnector->width(), mConnector->height(), mConnector->getRefreshRate(),
                        drmConnectionName(mConnector->mStatus));
    out += StringPrintf("\t\t            encoder %s\n", mConnector->encoderInfoString().c_str());

    out += StringPrintf("\t\t   planes :\n");
    int index = 0;
    std::for_each(mPlanes.cbegin(), mPlanes.cend(), [&](const std::unique_ptr<DrmPlane>& plane) {
        DrmPlane::FeatureInfo feature = plane->feature();
        out += StringPrintf("\t\t    [%2d] ID %4d  mask 0x%08x\n", index++, feature.planeId,
                            feature.mask);
    });

    return out;
}

} // namespace sunxi


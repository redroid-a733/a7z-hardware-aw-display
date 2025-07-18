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

#ifndef _SUNXI_DRM_PIPELINE_
#define _SUNXI_DRM_PIPELINE_

#include <android-base/unique_fd.h>
#include <hardware/hwcomposer_defs.h>
#include <utils/Mutex.h>
#include <memory>
#include <optional>

#include "Rect.h"
#include "ScreenTransform.h"
#include "drmConnector.h"
#include "drmCrtc.h"
#include "drmPlane.h"
#include "drmVsyncThread.h"
#include "drmWriteback.h"
#include "sunxi_hwc_types.h"

namespace sunxi {

class Layer;
class DrmClient;
class DrmBuffer;
class DrmAtomicRequest;
class drmVsyncThread;

struct OutputBuffer;
struct RotatedBuffer {
    const struct OutputBuffer* buffer;
    android::base::unique_fd fence;
    hwc_rect_t crop;
};

struct PostProcessBuffer {
    buffer_handle_t buffer;
    int width;
    int height;
    android::base::unique_fd fence;
};

struct OutputImage {
    std::shared_ptr<Layer> layer; // source layer form SurfaceFlinger
    std::shared_ptr<DrmBuffer> framebuffer; // drm framebuffer object import from layer buffer_handle_t
    std::optional<RotatedBuffer> rotBuffer; // rotated buffer of layer
    std::optional<PostProcessBuffer> ppBuffer; // video postprocess output buffer
    OutputImage(std::shared_ptr<Layer>& rhs) : layer(rhs) {}
};

// config params per plane
struct LayerData {
    std::vector<std::unique_ptr<OutputImage>> images;
    uint32_t planeId;
    uint32_t zorder;
    ImageSplitMode split;
    android::base::unique_fd fence;
};

struct PipelineMetadata {
    std::optional<ColorEnhance> enhance;
    int gamma_lut_size;
    std::unique_ptr<drm_color_lut> gamma_lut;
    std::optional<DrmWriteback::Request*> writeback;
    std::optional<uint32_t> mode;
    bool seamless; // seamless mode switching require if true
    std::optional<ColorMatrix> matrix;
    std::optional<EnhanceDemo> demo_mode;
    std::optional<uint32_t> pixelFormat;
    std::optional<uint32_t> dynamicRange;
    std::optional<uint32_t> safebufFlag;

    // smart backlight control: 1 - enable, 0 - disable
    std::optional<uint32_t> smartbacklight;
    std::optional<EnhanceDemo> smartbacklight_mode;
};

class DrmPipeline {
public:
    static std::shared_ptr<DrmPipeline> create(
            DrmClient& client, uint32_t id, DrmCrtc* crtc, DrmConnector* connector);

    uint32_t getId() const { return mId; }

    /* pipeline info, should be update on hotplug change or after modeset */
    struct Info {
        uint32_t crtcId;
        uint32_t connectorType;
        uint32_t connectorId;
        uint32_t hwId;
        drmModeConnection status;
        int priority;

        /* connector active mode blob id */
        uint32_t modeId;

        /* CRTC size, same as screensize */
        uint32_t width;
        uint32_t height;

        uint32_t physicalWidth;
        uint32_t physicalHeight;
        /* refresh rate of active mode */
        float refreshRate;

        int MaxSlotPerChannel;

        int GammaLutSize;

        bool shareScaler;

        /* Feature mask of every plane */
        std::vector<DrmPlane::FeatureInfo> planeFeatures;
    };

    /* update connection status and output modes */
    void update();

    const DrmConnector* connector() const { return mConnector; }
    int initBootstrpMode(const DrmMode* mode = nullptr);
    Info getPipelineInfo() const;
    drmModeConnection getConnection();
    std::string toString() const;

    struct AtomicCommitArgs {
        std::optional<bool> active;
        std::vector<LayerData> composition;
        android::base::unique_fd outFence;
        PipelineMetadata metadata;
    };

    int commit(AtomicCommitArgs& args);
    std::shared_ptr<drmVsyncThread>& createVsyncThread();
    void setScreenTransform(const ScreenTransform* transform) { mScreenTransform = transform; }

    /* removing pipeline from current display */
    void removing();
    bool varyFrom(const DrmCrtc* crtc, const DrmConnector* connector) const;

    ~DrmPipeline();

private:
    DrmPipeline(DrmClient& client, uint32_t id, DrmCrtc* crtc, DrmConnector* connector)
        : mDebugTag(std::string("pipeline-crtc.") + std::to_string(crtc->getId())),
          mDrmClient(client),
          mId(id),
          mCrtc(crtc),
          mConnector(connector)
    {
        mCrtc->attach();
        mConnector->attach();
    }

    // Metadata from createDrmFramebuffer */
    struct Metadata {
        Rect crop;
        int acquireFence; // be careful, we not take the ownership of the source fd
    };

    android::base::unique_fd mergeFenceFd(const std::vector<Metadata>& in);
    int createFrameBuffer(OutputImage* image, Metadata* metadata);
    bool setupPlaneState(DrmAtomicRequest* request, LayerData* in);
    bool setupPipeline(DrmAtomicRequest* request, int active);
    bool resetPipeline(DrmAtomicRequest* request);
    bool setupPipelineDependency(DrmAtomicRequest* request, std::vector<LayerData>& composition);
    bool setupOverlayProperties(DrmAtomicRequest* request, DrmPlane* plane, LayerData* in,
            std::vector<Metadata>& metadatas);
    bool setupMode(DrmAtomicRequest* request, PipelineMetadata& metadata);
    void setupPlane(DrmAtomicRequest* request, std::vector<LayerData>& composition, bool clearPlane = true);
    bool setupPixelFormat(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupDynamicRange(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupEnhanceDemo(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupColorEnhance(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupSmartBacklight(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupGammaLut(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupColorMatrix(DrmAtomicRequest* request, PipelineMetadata& metadata);
    bool setupDataspace(DrmAtomicRequest* request, DrmPlane* plane, std::shared_ptr<Layer>& layer);
    bool setupWriteback(DrmAtomicRequest* request, PipelineMetadata& metadata);
    void finishWriteback(PipelineMetadata& metadata);
    void updatePipeline(PipelineMetadata& metadata);
    bool isSecureFrameBuffer(OutputImage* image);

    /* unique debug name for systrace */
    std::string mDebugTag;
    int mCommitErrorCount{0};

    mutable std::mutex mConnectorLock;

    DrmClient& mDrmClient;
    /* HWC internal index id, NOT CRTC ID !!! */
    const uint32_t mId;
    DrmCrtc* mCrtc;
    DrmConnector* mConnector /* GUARDED_BY(mConnectorLock) */;

    /* transform from ui space to screen space */
    const ScreenTransform* mScreenTransform;

    /* record the enable status of the writeback connector */
    bool mWbActive = false;
};

} // namespace sunxi

#endif // _SUNXI_DRM_PIPELINE_


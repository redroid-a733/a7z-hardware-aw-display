
#ifndef MOCK_LAYER_H_
#define MOCK_LAYER_H_

#ifndef __BIONIC_CAST
#define __BIONIC_CAST(_k, _t, _v) (_k<_t>(_v))
#endif

#include <hardware/hwcomposer2.h>
#include "../types.h"

namespace sunxi {

enum {
    HAL_PIXEL_FORMAT_YV12,
    HAL_PIXEL_FORMAT_NV21,
    HAL_PIXEL_FORMAT_RGBA8888,
};

class Layer {
public:
    FeatureMask mRequest;
    bool mSkip{false};

    Layer(FeatureMask r) : mRequest(r) {}
    int zOrder() const { return mZpos; }
    hwc2_layer_t id() const { return mId; }
    float alpha() const { return mAlpha; }
    hwc_rect_t sourceCrop() const { return mSourceCrop; }
    hwc_rect_t displayFrame() const { return mDisplayFrame; }
    buffer_handle_t bufferHandle() const { return mHandle; }
    hwc_transform_t transform() const { return mTransform; }
    HWC2::BlendMode blending() const { return mBlending; }
    android_dataspace_t dataspace() const { return HAL_DATASPACE_UNKNOWN; }
    hwc_color_t solidColor() const { return hwc_color_t{0, 0, 0, 0}; }

    void setValidatedType(HWC2::Composition type) { mValidatedType = type; }
    HWC2::Composition compositionFromSurfaceFlinger() const { return mRequestType; }
    HWC2::Composition compositionFromValidated() const { return mValidatedType; }
    void acceptCompositionChanged() { mRequestType = mValidatedType; }
    bool compositionChanged() const { return mRequestType != mValidatedType; }
    bool isColorTransformEnable() const { return false; }
    FeatureMask featureMask() const { return mRequest; }
    static void updateFeatureMask(const std::shared_ptr<Layer>& layer, FeatureBits fixed = 0) {}

    Layer(hwc2_layer_t id, int zpos, FeatureBits r = 0)
    {
        initFeatureMask(mRequest);
        mRequest.mask = r;
        mZpos = zpos;
        mId = id;
        mDisplayFrame = hwc_rect_t{0, 0, 1280, 720};
        mSourceCrop = hwc_rect_t{0, 0, 1280, 720};
        mHandle = (buffer_handle_t)this;
        mTransform = (hwc_transform_t)0;
        mBlending = HWC2::BlendMode::Premultiplied;
        mRequestType = HWC2::Composition::Device;
        mPixelFormat = HAL_PIXEL_FORMAT_RGBA8888;
    }

    float mAlpha{1.0f};
    int mZpos{0};
    hwc2_layer_t mId;
    hwc_rect_t mDisplayFrame;
    hwc_rect_t mSourceCrop;
    buffer_handle_t mHandle;
    hwc_transform_t mTransform;
    HWC2::BlendMode mBlending;

    HWC2::Composition mRequestType;
    HWC2::Composition mValidatedType;

    int mPixelFormat{HAL_PIXEL_FORMAT_YV12};
};

static inline bool isYuvFormat(const std::shared_ptr<Layer>& layer)
{
    return (layer->mPixelFormat == HAL_PIXEL_FORMAT_NV21 || layer->mPixelFormat == HAL_PIXEL_FORMAT_YV12);
}

static inline FeatureMask queryLayerRequestFeature(const std::shared_ptr<Layer>& layer)
{
    return layer->mRequest;
}

static inline bool isSkipLayer(const std::shared_ptr<Layer>& layer)
{
    return layer->mRequestType == HWC2::Composition::Client;
}

static inline bool isAfbcBuffer(const std::shared_ptr<Layer>& layer)
{
    return (layer->mRequest.mask & ePlaneFeatureAFBD) != 0;
}

static inline bool isSoildLayer(const std::shared_ptr<Layer>& layer)
{
    return false;
}

static inline size_t computeLayerMemoryFootprint(const std::shared_ptr<Layer>& layer)
{
    return 300;
}

static inline int getLayerPixelFormat(const std::shared_ptr<Layer>& layer)
{
    return layer->mPixelFormat;
}

} // namespace sunxi

#endif

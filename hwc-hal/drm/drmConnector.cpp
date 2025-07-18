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

#include <sstream>
#include <string>
#include "drmConnector.h"
#include "Debug.h"
#include "drmClient.h"
#include "drmProp.h"

namespace sunxi {

std::unique_ptr<DrmEncoder> DrmEncoder::create(uint32_t id, uint32_t type, DrmCrtc* current,
                                               uint32_t possibleCrtc)
{
    std::unique_ptr<DrmEncoder> encoder(new DrmEncoder(id, type, current, possibleCrtc));
    return encoder;
}

std::unique_ptr<DrmConnector> DrmConnector::create(
        ::android::base::borrowed_fd drmFd, uint32_t connectorId)
{
    std::unique_ptr<DrmConnector> connector(new DrmConnector(drmFd, connectorId));
    DrmPropertyMap propMap = {
        {"CRTC_ID", &connector->mCrtc},
        {"EDID", &connector->mEdidProp},
        {"pixelformat_support", &connector->mPixelFormatCapProp},
        {"pixelformat", &connector->mPixelFormatProp},
        {"dynamicrange_support", &connector->mDynamicRangeCapProp},
        {"dynamicrange", &connector->mDynamicRangeProp},
        {"hw_id", &connector->mHWIdProp},
        {"priority", &connector->mPriorityProp},
        {"best_crtc", &connector->mBestCrtcProp},
        {"node_path", &connector->mNodePathProp},
    };

    DLOGD_IF(kTagDRMKMS, "Loading properties for connector: %" PRIu32, connectorId);
    if (!loadDrmProperties(drmFd, connectorId, DRM_MODE_OBJECT_CONNECTOR, propMap)) {
        DLOGE("Failed to load connector properties.");
        return nullptr;
    }
    DLOGI("CONNECTOR [%d] attached CRTC: %d", connectorId, connector->mCrtc.getValue());

    if (connector->syncFromHardware(drmFd) != 0)
        return nullptr;

    return connector;
}

int DrmConnector::setEncoder(std::vector<std::unique_ptr<DrmEncoder>>& encoders)
{
    if (mSupportedEncoders.size() != 1) {
        DLOGE("Each connector shoule has only one encoder !");
    }

    for (size_t i = 0; i < mSupportedEncoders.size() && mEncoder == nullptr; i++) {
        uint32_t e = mSupportedEncoders[i];
        for (auto it = encoders.begin(); it != encoders.end();) {
            if ((*it)->mId == e) {
                mEncoder = std::move(*it);
                encoders.erase(it);
                break;
            } else {
                ++it;
            }
        }
    }

    return 0;
}

int DrmConnector::syncFromHardware(::android::base::borrowed_fd drmFd)
{
    std::lock_guard<std::mutex> lock(mLock);

    // load supported modes
    auto drmConnector =
            DrmUniquePtr<drmModeConnector>(drmModeGetConnector(drmFd.get(), mId),
                                           [](drmModeConnector* it) { drmModeFreeConnector(it); });
    if (!drmConnector) {
        DLOGE("Failed to load connector.");
        return -ENODEV;
    }

    mType = drmConnector->connector_type;
    mStatus = drmConnector->connection;
    mPhysicalWidth = drmConnector->mmWidth;
    mPhysicalHeight = drmConnector->mmHeight;
    mSupportedEncoders.assign(drmConnector->encoders,
                              drmConnector->encoders + drmConnector->count_encoders);

    // update all modes and sync from driver !
    DLOGI("DrmConnector type=%d", mType);
    std::vector<std::unique_ptr<DrmMode>> newmodes;

    for (uint32_t i = 0; i < drmConnector->count_modes; i++) {
        bool found = false;
        for (auto iter = mModes.begin(); iter != mModes.end();) {
            if ((*iter)->equal(drmConnector->modes[i])) {
                DLOGI("  mode[%02d]: %s", (*iter)->getBlobId(), (*iter)->toString().c_str());
                newmodes.push_back(std::move(*iter));
                iter = mModes.erase(iter);
                found = true;
                break;
            } else {
                ++iter;
            }
        }

        if (!found) {
            auto mode = DrmMode::create(drmFd, drmConnector->modes[i]);
            if (!mode) {
                DLOGE("Failed to create mode for connector.");
                return -ENOMEM;
            }
            DLOGI("  mode[%02d]: %s", mode->getBlobId(), mode->toString().c_str());
            newmodes.push_back(std::move(mode));
        }
    }

    mModes.swap(newmodes);

    return 0;
}

void DrmConnector::retrieveConnectionFromDriver(::android::base::borrowed_fd drmFd)
{
    std::lock_guard<std::mutex> lock(mLock);

    // load supported modes
    auto drmConnector = DrmUniquePtr<drmModeConnector>(drmModeGetConnector(drmFd.get(), mId),
            [](drmModeConnector* it) { drmModeFreeConnector(it); });
    if (!drmConnector) {
        DLOGE("Failed to load connector.");
        return;
    }

    mStatus = drmConnector->connection;
    return;
}

int DrmConnector::setActiveMode(uint32_t modeBlobId)
{
    auto it = std::find_if(mModes.begin(), mModes.end(),
            [&](const std::unique_ptr<DrmMode>& m) { return m->getBlobId() == modeBlobId; });

    if (it != mModes.end()) {
        std::unique_ptr<DrmMode>& mode = *it;
        mActiveMode = std::make_unique<DrmMode>(*mode.get());
        DLOGI("active mode change: [%02d] %s", mActiveMode->getBlobId(), mActiveMode->toString().c_str());
        return 0;
    }

    DLOGE("setActiveMode failure: modeBlobId=%d not found", modeBlobId);
    return -1;
}

int DrmConnector::initBootstrpMode(const DrmMode* mode)
{
    if (mModes.empty())
        return -EINVAL;

    if (mode == nullptr) {
        /* update the active mode as default mode */
        setActiveMode(getDefaultMode()->getBlobId());
    } else {
        auto it = std::find_if(mModes.begin(), mModes.end(),
                [&](const std::unique_ptr<DrmMode>& m) { return m->equal(*mode); });
        if (it != mModes.end()) {
            std::unique_ptr<DrmMode>& lmode = *it;
            setActiveMode(lmode->getBlobId());
        } else {
            DLOGE("initBootstrpMode failure: modeBlobId=%d %s", mode->getBlobId(), mode->toString().c_str());
            setActiveMode(getDefaultMode()->getBlobId());
        }
    }

    return 0;
}

uint32_t DrmConnector::getActiveModeId() const
{
    return mActiveMode ? mActiveMode->getBlobId() : 0;
}

uint32_t DrmConnector::width() const
{
    return mActiveMode ? mActiveMode->getModeInfo().hdisplay : 0;
}

uint32_t DrmConnector::height() const
{
    return mActiveMode ? mActiveMode->getModeInfo().vdisplay : 0;
}

float DrmConnector::getRefreshRate() const
{
    return mActiveMode ? DrmMode::refreshRate(mActiveMode.get()) : 60.0f;
}

std::vector<DrmMode> DrmConnector::getSupportedModes() const
{
    std::vector<DrmMode> out;
    std::lock_guard<std::mutex> lock(mLock);

    out.reserve(mModes.size());
    for (auto& mptr : mModes) out.push_back(*mptr.get());

    return out;
}

int DrmConnector::getPixelFormatBitMasks(std::map<std::string, uint64_t>& bitmask) const
{
    const std::vector<DrmProp::PropertyEnum>& pixelFormatEnums = mPixelFormatCapProp.getEnums();
    for (auto& e : pixelFormatEnums) {
        bitmask[e.name] = e.value;
    }
    return 0;
}

int DrmConnector::getSupportedPixelFormats() const
{
    uint64_t pixelFormatSupportValue = 0;
    getDrmPropertyValue(drmFd.get(), mId, DRM_MODE_OBJECT_CONNECTOR,
                        "pixelformat_support", &pixelFormatSupportValue);
    return (int)pixelFormatSupportValue;
}

const DrmMode* DrmConnector::getDefaultMode() const
{
    drmModeModeInfo modeInfo;
    /* if PREFERRED mode found, use it */
    for (auto iter = mModes.begin(); iter != mModes.end(); iter++) {
        modeInfo = (*iter)->getModeInfo();
        if (modeInfo.type & DRM_MODE_TYPE_PREFERRED) {
            DLOGI("Fetch Preferred mode(%s@%f) as default mode", modeInfo.name, modeInfo.vrefresh,
                    1000.0f * modeInfo.clock / ((float)modeInfo.vtotal * (float)modeInfo.htotal));
            return (*iter).get();
        }
    }

    /* if no preferred mode exit, use first one */
    return mModes[0].get();
}

int DrmConnector::getPixelFormat() const
{
    uint64_t pixelFormat;
    getDrmPropertyValue(drmFd.get(), mId, DRM_MODE_OBJECT_CONNECTOR,
                        "pixelformat", &pixelFormat);
    return (int)pixelFormat;
}

int DrmConnector::getDynamicRangeBitMasks(std::map<std::string, uint64_t>& bitmask) const
{
    const std::vector<DrmProp::PropertyEnum>& dynamicRangeEnums = mDynamicRangeCapProp.getEnums();
    for (auto& e : dynamicRangeEnums) {
        bitmask[e.name] = e.value;
    }
    return 0;
}

int DrmConnector::getSupportedDynamicRange() const
{
    uint64_t dynamicRangeSupported = 0;
    getDrmPropertyValue(drmFd.get(), mId, DRM_MODE_OBJECT_CONNECTOR,
                        "dynamicrange_support", &dynamicRangeSupported);
    return (int)dynamicRangeSupported;
}

int DrmConnector::getDynamicRange() const
{
    uint64_t dynamicRange;
    getDrmPropertyValue(drmFd.get(), mId, DRM_MODE_OBJECT_CONNECTOR,
                        "dynamicrange", &dynamicRange);
    return (int)dynamicRange;
}

bool DrmConnector::internal() const
{
    return mType == DRM_MODE_CONNECTOR_LVDS || mType == DRM_MODE_CONNECTOR_eDP ||
           mType == DRM_MODE_CONNECTOR_DSI || mType == DRM_MODE_CONNECTOR_VIRTUAL ||
           mType == DRM_MODE_CONNECTOR_DPI;
}

bool DrmConnector::lcd() const
{
    return mType == DRM_MODE_CONNECTOR_LVDS || mType == DRM_MODE_CONNECTOR_DPI ||
           mType == DRM_MODE_CONNECTOR_DSI || mType == DRM_MODE_CONNECTOR_VIRTUAL;
}

bool DrmConnector::compatible(const DrmCrtc* crtc)
{
    if (mEncoder) {
        DLOGI("mPossibleCrtcs: 0x%08x CrtcIndex: %d", mEncoder->mPossibleCrtcsMask,
              crtc->getIndexInResourcesArray());
        return mEncoder->mPossibleCrtcsMask & (1 << crtc->getIndexInResourcesArray());
    }
    DLOGW("encoder not available !");
    return false;
}

std::string DrmConnector::encoderInfoString() const
{
    std::stringstream stream;

    stream << "current - " << (mEncoder ? mEncoder->mId : -1) << " available:";
    for (auto& id : mSupportedEncoders) {
        stream << " " << id;
    }

    return stream.str();
}

int DrmConnector::priority() const
{
    if (mPriority < 0) {
        if ((int)mPriorityProp.getValue() < 0) {
            switch (mType) {
                case DRM_MODE_CONNECTOR_DSI        : return 9;
                case DRM_MODE_CONNECTOR_DPI        : return 8;
                case DRM_MODE_CONNECTOR_LVDS       : return 7;
                case DRM_MODE_CONNECTOR_eDP        : return 6;
                case DRM_MODE_CONNECTOR_HDMIA      : return 5;
                case DRM_MODE_CONNECTOR_HDMIB      : return 5;
                case DRM_MODE_CONNECTOR_DisplayPort: return 4;
                case DRM_MODE_CONNECTOR_Composite  : return 3;
                case DRM_MODE_CONNECTOR_VGA        : return 2;
                case DRM_MODE_CONNECTOR_WRITEBACK  : return 1;
                default: DLOGW("connectorType %d not support priority!"); return 0;
            }
        } else {
            return mPriorityProp.getValue();
        }
    }
    return mPriority;
}

int DrmConnector::bestCrtc() const
{
    if (mBestCrtc < 0) {
        if ((int)mBestCrtcProp.getValue() < 0)
            return 0;
        else
            return mBestCrtcProp.getValue();
    }
    return mBestCrtc;
}

int DrmConnector::node_path(std::string* str) const
{
	drmModePropertyBlobPtr blob;
	if(mNodePathProp.getValue() != -1){
		blob = drmModeGetPropertyBlob(drmFd.get(), mNodePathProp.getValue());
		if (!blob) {
			DLOGE("drmModeGetPropertyBlob failed!");
		} else {
			memset((void *)this->mDtsNodePath, 0, sizeof(this->mDtsNodePath));
			memcpy((void *)this->mDtsNodePath, blob->data, blob->length);
			drmModeFreePropertyBlob(blob);
			str->assign(this->mDtsNodePath);
			return 0;
		}
	}
	return -1;
}

} // namespace sunxi

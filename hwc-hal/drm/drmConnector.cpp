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
    std::unique_ptr<DrmConnector> connector(new DrmConnector(connectorId));

    DrmPropertyMap propMap = {
        {"CRTC_ID", &connector->mCrtc},
        {"EDID", &connector->mEdidProp},
    };

    DLOGD_IF(kTagDRMKMS, "Loading properties for connector: %" PRIu32, connectorId);
    if (!loadDrmProperties(drmFd, connectorId, DRM_MODE_OBJECT_CONNECTOR, propMap)) {
        DLOGE("Failed to load connector properties.");
        return nullptr;
    }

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
    mSupportedEncoders.assign(drmConnector->encoders,
                              drmConnector->encoders + drmConnector->count_encoders);

    // reset all modes and sync from driver !
    mModes.clear();
    DLOGI("DrmConnector type=%d", mType);
    for (uint32_t i = 0; i < drmConnector->count_modes; i++) {
        auto mode = DrmMode::create(drmFd, drmConnector->modes[i]);
        if (!mode) {
            DLOGE("Failed to create mode for connector.");
            return -ENOMEM;
        }

        DLOGI("  mode[%02d]: %dx%d@%fHz", i, mode->hdisplay, mode->vdisplay,
              1000.0f * mode->clock / ((float)mode->vtotal * (float)mode->htotal));

        mModes.push_back(std::move(mode));
    }

    return 0;
}

void DrmConnector::setActiveMode(uint32_t modeBlobId)
{
    auto it = std::find_if(mModes.begin(), mModes.end(),
            [&](const std::unique_ptr<DrmMode>& m) { return m->getBlobId() == modeBlobId; });

    if (it != mModes.end()) {
        std::unique_ptr<DrmMode>& mode = *it;
        mActiveMode = std::make_unique<DrmMode>(*mode.get());
        DLOGI("active mode change: [%02d] %dx%d@%fHz", mActiveMode->getBlobId(),
                mActiveMode->hdisplay, mActiveMode->vdisplay,
                1000.0f * mActiveMode->clock /
                        ((float)mActiveMode->vtotal * (float)mActiveMode->htotal));
    } else {
        DLOGE("setActiveMode failure: modeBlobId=%d not found", modeBlobId);
    }
}

int DrmConnector::initBootstrpMode(const DrmMode* mode)
{
    if (mModes.empty())
        return -EINVAL;

    if (mode == nullptr) {
        /* update the active mode as default mode */
        mActiveMode = std::make_unique<DrmMode>(*getDefaultMode());
    } else {
        setActiveMode(mode->getBlobId());
    }

    return 0;
}

uint32_t DrmConnector::getActiveModeId() const
{
    return mActiveMode ? mActiveMode->getBlobId() : 0;
}

uint32_t DrmConnector::width() const
{
    return mActiveMode ? mActiveMode->hdisplay : 0;
}

uint32_t DrmConnector::height() const
{
    return mActiveMode ? mActiveMode->vdisplay : 0;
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

bool DrmConnector::internal() const
{
    return mType == DRM_MODE_CONNECTOR_LVDS || mType == DRM_MODE_CONNECTOR_eDP ||
           mType == DRM_MODE_CONNECTOR_DSI || mType == DRM_MODE_CONNECTOR_VIRTUAL ||
           mType == DRM_MODE_CONNECTOR_DPI;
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
    switch (mType) {
        case DRM_MODE_CONNECTOR_DSI        : return 102;
        case DRM_MODE_CONNECTOR_LVDS       : return 101;
        case DRM_MODE_CONNECTOR_eDP        : return 100;
        case DRM_MODE_CONNECTOR_HDMIA      : return 4;
        case DRM_MODE_CONNECTOR_HDMIB      : return 4;
        case DRM_MODE_CONNECTOR_DisplayPort: return 3;
        case DRM_MODE_CONNECTOR_Composite  : return 2;
        case DRM_MODE_CONNECTOR_VGA        : return 1;
        case DRM_MODE_CONNECTOR_WRITEBACK  : return 0;
        default: return 0;
    }
}

} // namespace sunxi

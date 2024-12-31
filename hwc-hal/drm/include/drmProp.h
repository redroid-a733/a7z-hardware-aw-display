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

#ifndef _SUNXI_DRM_PROP_H_
#define _SUNXI_DRM_PROP_H_

#include <android-base/unique_fd.h>

#include <xf86drm.h>
#include <xf86drmMode.h>

#include <functional>
#include <unordered_map>
#include <vector>
#include "Debug.h"

namespace sunxi {

class DrmProp {
public:
    DrmProp() = default;
    DrmProp(uint32_t id, uint64_t value, std::string name)
        : mId(id), mValue(value), mName(name)
    { }

    ~DrmProp() = default;

    struct PropertyEnum {
        uint64_t value;
        std::string name;
    };

    bool isValid() const { return mId != 0; }
    uint32_t getId() const { return mId; }
    uint64_t getValue() const { return mValue; }
    const std::string& getName() const { return mName; }
    const std::vector<PropertyEnum>& getEnums() const { return mEnums; };

    void initEnums(int count_enums, struct drm_mode_property_enum *enums) {
        for (int i = 0; i < count_enums; i++)
            mEnums.push_back({enums[i].value, enums[i].name});
    }

    std::tuple<uint64_t, int> getEnumValue(const std::string& name) const {
        for (auto& e : mEnums) {
            if (e.name.compare(name) == 0) {
                return std::make_tuple(e.value, 0);
            }
        }
        return std::make_tuple(UINT64_MAX, -EINVAL);
    }

private:
    uint32_t mId = 0;
    uint32_t mValue = -1;
    std::string mName;

    std::vector<PropertyEnum> mEnums;
};

// sunxi display engine overlay properties
struct OverlayProps {
    DrmProp framebuffer;
    DrmProp alpha;
    DrmProp blendMode;
    DrmProp crop[4];
    DrmProp window[4];
};

using DrmPropertyMap = std::unordered_map<std::string, DrmProp*>;

/*
 * PropertyCallback: callback handle for special drm property
 */
using PropertyCallback = std::function<void(const char*, uint64_t)>;

static bool loadDrmProperties(::android::base::borrowed_fd drmFd, uint32_t objectId,
                              uint32_t objectType, const DrmPropertyMap& objectPropertyMap,
                              PropertyCallback cb = nullptr)
{
    auto drmProperties = drmModeObjectGetProperties(drmFd.get(), objectId, objectType);
    if (!drmProperties) {
        DLOGE("%s: Failed to get properties: %s", __FUNCTION__, strerror(errno));
        return false;
    }

    for (uint32_t i = 0; i < drmProperties->count_props; ++i) {
        const auto propertyId = drmProperties->props[i];

        auto drmProperty = drmModeGetProperty(drmFd.get(), propertyId);
        if (!drmProperty) {
            DLOGE("%s: Failed to get property: %s", __FUNCTION__, strerror(errno));
            continue;
        }

        const auto propertyName = drmProperty->name;
        const auto propertyValue = drmProperties->prop_values[i];

        auto it = objectPropertyMap.find(propertyName);
        if (it != objectPropertyMap.end()) {
            DLOGD_IF(kTagDRMKMS, "Loaded property:%" PRIu32 " (%s) val:%" PRIu64, propertyId,
                  propertyName, propertyValue);

            auto& prop = it->second;
            *prop = DrmProp(propertyId, propertyValue, propertyName);

            // init property enums vaule
            if ((drmProperty->flags & DRM_MODE_PROP_ENUM) ||
                    (drmProperty->flags & DRM_MODE_PROP_BITMASK)) {
                prop->initEnums(drmProperty->count_enums, drmProperty->enums);
            }

            if (cb)
                cb(propertyName, propertyValue);
        }

        drmModeFreeProperty(drmProperty);
    }

    drmModeFreeObjectProperties(drmProperties);

    return true;
}

static bool getDrmPropertyValue(::android::base::borrowed_fd drmFd, uint32_t objectId,
                                uint32_t objectType, const std::string name, uint64_t *value)
{
    auto drmProperties = drmModeObjectGetProperties(drmFd.get(), objectId, objectType);
    if (!drmProperties) {
        DLOGE("%s: Failed to get properties: %s", __FUNCTION__, strerror(errno));
        return false;
    }

    for (uint32_t i = 0; i < drmProperties->count_props; ++i) {
        const auto propertyId = drmProperties->props[i];

        auto drmProperty = drmModeGetProperty(drmFd.get(), propertyId);
        if (!drmProperty) {
            DLOGE("%s: Failed to get property: %s", __FUNCTION__, strerror(errno));
            continue;
        }

        const auto propertyName = drmProperty->name;
        if (propertyName == name) {
            *value = drmProperties->prop_values[i];

            DLOGD_IF(kTagDRMKMS, "%s property:%" PRIu32 " (%s) val:%" PRIu64,
                     __func__, propertyId, name.c_str(), *value);

            drmModeFreeProperty(drmProperty);
            drmModeFreeObjectProperties(drmProperties);
            return true;
        }

        drmModeFreeProperty(drmProperty);
    }

    drmModeFreeObjectProperties(drmProperties);

    return false;
}

static bool loadSunxiOverlayProperties(::android::base::borrowed_fd drmFd, uint32_t objectId,
        uint32_t objectType, std::vector<OverlayProps>& out)
{
    auto drmProperties = drmModeObjectGetProperties(drmFd.get(), objectId, objectType);
    if (!drmProperties) {
        DLOGE("%s: Failed to get properties: %s", __FUNCTION__, strerror(errno));
        return false;
    }

    // get all available properties
    std::vector<std::pair<uint32_t, drmModePropertyPtr>> props;
    props.reserve(drmProperties->count_props);

    for (uint32_t i = 0; i < drmProperties->count_props; ++i) {
        const auto propertyId = drmProperties->props[i];
        auto drmProperty = drmModeGetProperty(drmFd.get(), propertyId);
        if (!drmProperty) {
            DLOGE("%s: Failed to get property: %s", __FUNCTION__, strerror(errno));
            continue;
        }
        props.push_back({i, drmProperty});
    }

    OverlayProps overlay;

#define FIND_OVERLAY_PROP(prop_, name_, i_, error_)                                             \
    do {                                                                                        \
        char name[32];                                                                          \
        snprintf(name, 32, name_ "%d", i_);                                                     \
                                                                                                \
        bool found = false;                                                                     \
        for (auto& p : props) {                                                                 \
            auto index = p.first;                                                               \
            auto drmProperty = p.second;                                                        \
            if (strcmp(drmProperty->name, name) == 0) {                                         \
                found = true;                                                                   \
                overlay.prop_ = std::move(DrmProp(                                              \
                        drmProperties->props[index], drmProperties->prop_values[index], name)); \
                break;                                                                          \
            }                                                                                   \
        }                                                                                       \
        if (!found)                                                                             \
            ++error_;                                                                           \
    } while (0)

    for (int i = 1; i < 4; i++) {
        int error = 0;
        OverlayProps overlay;
        FIND_OVERLAY_PROP(framebuffer, "FB_ID", i, error);
        FIND_OVERLAY_PROP(alpha, "alpha", i, error);
        FIND_OVERLAY_PROP(blendMode, "pixel blend mode", i, error);
        FIND_OVERLAY_PROP(crop[0], "SRC_X", i, error);
        FIND_OVERLAY_PROP(crop[1], "SRC_Y", i, error);
        FIND_OVERLAY_PROP(crop[2], "SRC_W", i, error);
        FIND_OVERLAY_PROP(crop[3], "SRC_H", i, error);
        FIND_OVERLAY_PROP(window[0], "CRTC_X", i, error);
        FIND_OVERLAY_PROP(window[1], "CRTC_Y", i, error);
        FIND_OVERLAY_PROP(window[2], "CRTC_W", i, error);
        FIND_OVERLAY_PROP(window[3], "CRTC_H", i, error);

        if (error > 0) {
            break;
        }
        out.push_back(overlay);
    }
    DLOGI("support %zu overlay over each plane", out.size());

    // free all props
    for (auto& p : props) {
        auto drmProperty = p.second;
        drmModeFreeProperty(drmProperty);
    }
    drmModeFreeObjectProperties(drmProperties);
    return true;
}

} // namespace sunxi

#endif

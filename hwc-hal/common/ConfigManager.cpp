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

#include "ConfigManager.h"
#include <android-base/properties.h>
#include <log/log.h>

namespace sunxi {

static const char* sConfigPropertyPrefix = "persist.vendor.display.config.";

std::unique_ptr<ConfigManager> ConfigManager::mInstance;
std::once_flag ConfigManager::mOnce;

const ConfigManager& ConfigManager::getInstance()
{
    return getMutableInstance();
}

ConfigManager& ConfigManager::getMutableInstance()
{
    std::call_once(mOnce, [&] {
        LOG_ALWAYS_FATAL_IF(mInstance, "Instance already created");
        mInstance = std::make_unique<ConfigManager>();
    });

    return *mInstance;
}

std::optional<Rect> get_framebuffer_config(const char* name)
{
    // e.g. persist.vendor.display.config.HDMI-A.fb
    std::string key = std::string(sConfigPropertyPrefix) + std::string(name) + std::string(".fb");
    std::string val = android::base::GetProperty(key, "");

    int x = 0, y = 0;
    if (sscanf(val.c_str(), "%dx%d", &x, &y) != 2) {
        return std::nullopt;
    }

    return Rect(x, y);
}

Rect ConfigManager::getFramebufferSize(const char* name, int xres, int yres) const
{
    std::optional<Rect> r = get_framebuffer_config(name);

    if (r) {
        return *r;
    }

    // force 1920x1080 for default
    if (strcmp(name, "HDMI-A") == 0) {
        return Rect(1920, 1080);
    } else if (strcmp(name, "DP") == 0) {
        return Rect(1920, 1080);
    }

    return Rect(xres, yres);
}

int ConfigManager::getPostProcessType() const
{
    std::string key = std::string(sConfigPropertyPrefix) + std::string("postprocess");
    std::string val = android::base::GetProperty(key, "-1");

    return std::stoi(val);
}

} // namespace sunxi

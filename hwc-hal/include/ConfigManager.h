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

#include <mutex>
#include "Rect.h"

namespace sunxi {

class ConfigManager {
public:
    static const ConfigManager& getInstance();
    static ConfigManager& getMutableInstance();

    ConfigManager() = default;

    /**
     * @brief Get connector framebuffer size by name
     *
     * @param name drm connector's name
     * @param xres x resolution from drm mode info
     * @param yres y resolution from drm mode info
     * @return framebuffer size
     */
    Rect getFramebufferSize(const char* name, int xres, int yres) const;

    /**
     * @brief Get get PostProcess type
     *
     * @return 0(dummy) 1(gray scale) 2(AISR) 3(mem copy)
     */
    int getPostProcessType() const;

private:
    ConfigManager(const ConfigManager&) = delete;

    static std::unique_ptr<ConfigManager> mInstance;
    static std::once_flag mOnce;
};

} // namespace sunxi

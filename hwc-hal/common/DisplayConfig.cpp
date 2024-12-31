/*
 * Copyright (C) 2024  Allwinnertech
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

#include "DisplayConfig.h"
#include <unordered_map>

namespace sunxi {

std::string DisplayConfig::toString() const
{
    std::string output;
    output += " id: " + std::to_string(mId);
    output += " w:" + std::to_string(mWidth);
    output += " h:" + std::to_string(mHeight);
    output += " dpi-x:" + std::to_string(mDpiX);
    output += " dpi-y:" + std::to_string(mDpiY);
    output += " vsync(ns):" + std::to_string(1e9 / mVsyncPeriodNanos);
    output += " config-group:" + std::to_string(mConfigGroup);
    return output;
}

template <class T>
inline void hashCombine(size_t& hash, const T& value)
{
    std::hash<T> hasher;
    hash ^= hasher(value) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
}

void DisplayConfig::addConfigGroups(std::vector<DisplayConfig>* configs)
{

    // From /hardware/interfaces/graphics/composer/2.4/IComposerClient.hal:
    // "Configurations which share the same config group are similar in all attributes except for
    // the vsync period."
    struct ConfigForGroupHash {
        size_t operator()(const DisplayConfig& config) const
        {
            size_t hash = 0;
            hashCombine(hash, config.mWidth);
            hashCombine(hash, config.mHeight);
            hashCombine(hash, config.mDpiX);
            hashCombine(hash, config.mDpiY);
            return hash;
        }
    };

    struct ConfigForGroupEq {
        size_t operator()(const DisplayConfig& a, const DisplayConfig& b) const
        {
            if (a.mWidth != b.mWidth) {
                return a.mWidth < b.mWidth;
            }
            if (a.mHeight != b.mHeight) {
                return a.mHeight < b.mHeight;
            }
            if (a.mDpiX != b.mDpiX) {
                return a.mDpiX < b.mDpiX;
            }
            return a.mDpiY == b.mDpiY;
        }
    };

    std::unordered_map<DisplayConfig, int32_t, ConfigForGroupHash, ConfigForGroupEq>
            configToConfigGroup;

    for (auto& config : *configs) {
        auto [it, inserted] = configToConfigGroup.try_emplace(config, configToConfigGroup.size());
        config.mConfigGroup = it->second;
    }
}

void DisplayConfig::setMinFrameIntervalNs(int period)
{
    struct VrrConfig vrr {
        .minFrameIntervalNs = period
    };

    mVrrConfig = vrr;
}

} /* namespace sunxi */

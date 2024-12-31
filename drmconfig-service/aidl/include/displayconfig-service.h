/*
 * Copyright (C) 2023  Allwinnertech
 * Author: SWC-GTD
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

#ifndef _DISPLAY_CONFIG_SERVICE_H_
#define _DISPLAY_CONFIG_SERVICE_H_

#include <utils/Errors.h>
#include <utils/RefBase.h>
#include <memory>

namespace aidl {
namespace vendor {
namespace display {
namespace config {

class DrmDisplayConfig;

} // namespace config
} // namespace display
} // namespace vendor
} // namespace aidl

using ::aidl::vendor::display::config::DrmDisplayConfig;

namespace sunxi {

class DrmHwcProxy;
class DrmConfigService : public android::RefBase {
public:
    ~DrmConfigService();
    android::status_t setComposer(DrmHwcProxy* client);
    android::status_t publish();

    static DrmConfigService* getService();

private:
    std::shared_ptr<DrmDisplayConfig> mDrmDisplayConfig;
};

} // namespace sunxi

#endif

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

#include <android/binder_manager.h>

#include "include/displayconfig-service.h"
#include "displayconfig-aidl.h"
#include "log/log_main.h"

namespace sunxi {

/* static */
DrmConfigService* DrmConfigService::getService()
{
    static DrmConfigService _instance;
    return &_instance;
}

android::status_t DrmConfigService::setComposer(DrmHwcProxy* client)
{
    mDrmDisplayConfig = ndk::SharedRefBase::make<DrmDisplayConfig>();
    mDrmDisplayConfig->setComposer(client);
    return android::OK;
}

android::status_t DrmConfigService::publish()
{
    const std::string instance = std::string() + DrmDisplayConfig::descriptor + "/default";
    binder_status_t status =
            AServiceManager_addService(mDrmDisplayConfig->asBinder().get(), instance.c_str());
    if (status != STATUS_OK) {
        ALOGE("Failed to register '%s', status=%d binder=%p", instance.c_str(), status,
                mDrmDisplayConfig->asBinder().get());
        return android::UNKNOWN_ERROR;
    }
    return android::OK;
}

DrmConfigService::~DrmConfigService()
{
    mDrmDisplayConfig = nullptr;
}

} // namespace sunxi

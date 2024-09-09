/*
 * Copyright (C) 2019 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "DisplayConfig.h"
#include "DisplayConfigImpl.h"
#include "DisplayConfigService.h"
#include "IHWCPrivateService.h"

#include "GeneralDisplayConfig.h"

namespace sunxi {

using ::vendor::display::config::V1_0::implementation::DisplayConfig;

class DisplayConfigServiceImpl: public DisplayConfigService {
public:
    ~DisplayConfigServiceImpl();
    android::status_t init(IHWCPrivateService* client) override;
    android::status_t publish() override;

private:
    // HIDL service instance of IDisplayConfig
    android::sp<DisplayConfig> mDisplayConfig;

    // The mDisplayConfigImpl below run in the composer pocess
    // and wherever necessary do a direct call to HWC to get/set data.
    android::sp<DisplayConfigImpl> mDisplayConfigImpl;
};


DisplayConfigImpl* createDisplayConfigImplByPlatform(IHWCPrivateService& client)
{
    return new GeneralDisplayConfig(client);
}

DisplayConfigServiceImpl::~DisplayConfigServiceImpl()
{
    mDisplayConfig = nullptr;
    mDisplayConfigImpl = nullptr;
}

android::status_t DisplayConfigServiceImpl::init(IHWCPrivateService* client)
{
    mDisplayConfigImpl = createDisplayConfigImplByPlatform(*client);
    mDisplayConfig = new DisplayConfig(mDisplayConfigImpl);
    return android::OK;
}

android::status_t DisplayConfigServiceImpl::publish()
{
    return mDisplayConfig->registerAsService();
}

DisplayConfigService* createDisplayConfigService()
{
    return new DisplayConfigServiceImpl();
}

} // namespace sunxi

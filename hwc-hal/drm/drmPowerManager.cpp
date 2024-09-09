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

#include <hardware/hwcomposer2.h>
#include <mutex>

#include "Debug.h"
#include "DevicePowerManager.h"

namespace sunxi {

class DrmPowerManager : public DevicePowerManagerBase
{
public:
    int setRuntimeState(int state)
    {
        // TODO
        DLOGI("request RuntimeState: %d", state);
        return 0;
    }

    int setRuntimeStateIdle()
    {
        // TODO
        DLOGI("request RuntimeState Idle");
        return 0;
    }

private:
    std::mutex mLock;
    int mDriverUsage = 0;
};

std::unique_ptr<DevicePowerManagerBase> createDevicePowerManager()
{
    return std::make_unique<DrmPowerManager>();
}

} // namespace sunxi

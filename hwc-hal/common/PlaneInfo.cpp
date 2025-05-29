/*
 * Copyright (C) 2025  Allwinnertech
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

#include "PlaneInfo.h"

namespace sunxi {

PlaneInfo::PlaneInfo(PlaneIdx id, const FeatureMask& f)
{
    this->id = id;
    this->features = f;
}

PlaneInfo::PlaneInfo(PlaneIdx id, FeatureBits mask)
{
    initFeatureMask(this->features);
    this->id = id;
    this->features.mask = mask;
}

PlaneInfo::PlaneInfo(PlaneIdx id, FeatureBits mask, HardwareLimits limits)
{
    initFeatureMask(this->features);
    this->id = id;
    this->features.mask = mask;
    this->features.limit = limits;
}

} // namespace sunxi

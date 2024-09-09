/*
 * Copyright (C) 2023  Allwinnertech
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

#ifndef _sunxi_hwc_ref_count_h_
#define _sunxi_hwc_ref_count_h_

#include <atomic>
#include <utils/Log.h>

namespace sunxi {

class RefCount {
public:
    void incrementRefCount() {
        mRefCount++;
        ALOG_ASSERT(mRefCount != 0);
    }

    void decrementRefCount() {
        ALOG_ASSERT(mRefCount > 0);
        mRefCount--;
    }

    bool isUnreferenced() const {
        return (mRefCount == 0);
    }

private:
    std::atomic<int> mRefCount{0};
};

}; //namespace sunxi
#endif

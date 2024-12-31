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

#ifndef _HWC_DEBUG_DEFS_H_
#define _HWC_DEBUG_DEFS_H_

enum HwcDebugCmd {
    HWCDEBUG_LOG_TAG = 0x0000DEAD,
    HWCDEBUG_DUMP_BUF = 0x0010DEAD,
    HWCDEBUG_VENDOR = 0x0020DEAD,
    HWCDEBUG_PERF = 0x0030DEAD,
};

/* subcmd for HWCDEBUG_VENDOR */
enum HwcDebugVendorCmd {
    FREEZE_OUTPUT = 0,
    AUTOSWITCH_COMPOSITION = 1,
    SET_COMPOSITION_STRATEGY = 2,
    HOTPLUG_EVENT_INJECT = 3,
};

#endif

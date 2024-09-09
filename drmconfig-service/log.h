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

#pragma once

#ifdef LOG_NDEBUG
#undef LOG_NDEBUG
#endif

/* uncomment the next line to enable VERBOSE messages! */
#define LOG_NDEBUG 0

#ifndef LOG_TAG
#define LOG_TAG "DRMDisplayConfig"
#endif

#include <log/log.h>

#ifdef __cplusplus
#include <android-base/logging.h>

#define DRM_CONFIG_LOG(level) LOG(level)
#endif

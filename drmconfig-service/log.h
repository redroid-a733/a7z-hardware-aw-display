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

#ifdef LOG_TAG
#undef LOG_TAG
#define LOG_TAG "DRMDisplayConfig"
#else
#define LOG_TAG "DRMDisplayConfig"
#endif

#include <log/log.h>

#ifdef __cplusplus
#include <android-base/logging.h>
#include <utils/Log.h>

#define DRM_CONFIG_LOG(level) LOG(level)

#define dd_info(x, ...)  ALOGI(x, ##__VA_ARGS__)
#define dd_warn(x, ...)  ALOGW(x, ##__VA_ARGS__)
#define dd_error(x, ...) ALOGE("[%s:%d] " x, __func__, __LINE__, ##__VA_ARGS__)

#endif

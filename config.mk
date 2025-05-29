# Copyright (C) 2023  Allwinnertech
# Author: SWC-GTD
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

SUNXI_DRM_HWC_ENABLED ?= false
CONFIG_AW_DISPLAY_HDR ?= false
CONFIG_AW_DISPLAY_DRAM_DFS_SERVICE ?= false
CONFIG_AW_DISPLAY_HWC_AIDL_V3 ?= false
CONFIG_AW_DISPLAY_SKIA_MILESTONE_120 ?= false
CONFIG_AW_DISPLAY_VRR ?= false
CONFIG_AW_DISPLAY_PARAM ?= false
# flags to enable 4k-ui(split layer) feature in disp2 backend
CONFIG_AW_DISPLAY_SPLIT_LAYER ?= false

ifeq ($(shell expr $(PLATFORM_SDK_VERSION) ">=" 35), 1)
CONFIG_AW_DISPLAY_SKIA_MILESTONE_120=true
else
  ifeq ($(PLATFORM_SDK_VERSION) $(PLATFORM_PREVIEW_SDK_VERSION), 34 1)
    # on Android15 preview sdk, the PLATFORM_SDK_VERSION is not update to 35 yet!
    CONFIG_AW_DISPLAY_SKIA_MILESTONE_120=true
  endif
endif

# Setup configuration in Soong namespace
SOONG_CONFIG_NAMESPACES += aw_display
SOONG_CONFIG_aw_display := \
	hwc_use_drmkms \
	hwc_enable_hdr \
	hwc_enable_dramdfs_service \
	hwc_enable_power_client \
	hwc_enable_vrr \
	hwc_enable_displayparam \
	hwc_enable_split_layer \
	hwc_aidl_v3 \
	libskia_v120 \
	displayconfig_aidl

SOONG_CONFIG_aw_display_hwc_use_drmkms := $(SUNXI_DRM_HWC_ENABLED)
SOONG_CONFIG_aw_display_hwc_enable_hdr := $(CONFIG_AW_DISPLAY_HDR)
SOONG_CONFIG_aw_display_hwc_enable_dramdfs_service := $(CONFIG_AW_DISPLAY_DRAM_DFS_SERVICE)
SOONG_CONFIG_aw_display_hwc_enable_power_client := $(CONFIG_AW_DISPLAY_POWER_CLIENT_SERVICE)
SOONG_CONFIG_aw_display_hwc_aidl_v3 := $(CONFIG_AW_DISPLAY_HWC_AIDL_V3)
SOONG_CONFIG_aw_display_libskia_v120 := $(CONFIG_AW_DISPLAY_SKIA_MILESTONE_120)
SOONG_CONFIG_aw_display_hwc_enable_vrr := $(CONFIG_AW_DISPLAY_VRR)
SOONG_CONFIG_aw_display_displayconfig_aidl := $(SUNXI_DRM_HWC_ENABLED)
SOONG_CONFIG_aw_display_hwc_enable_displayparam := $(CONFIG_AW_DISPLAY_PARAM)
SOONG_CONFIG_aw_display_hwc_enable_split_layer := $(CONFIG_AW_DISPLAY_SPLIT_LAYER)

PRODUCT_PACKAGES += \
	dispconfig \
	hwcdebug \
	parsedispconfig \
	Gpuinfo \
	displog \
	refresh-test \
	hdcptool

VENDOR_DISPLAY_DIR := hardware/aw/display

ifeq ($(PRODUCT_SPECIAL_DISPLAYCONFIG),)
PRODUCT_COPY_FILES += $(call find-copy-subdir-files,*,$(VENDOR_DISPLAY_DIR)/configs/dispconfigs/,$(TARGET_COPY_OUT_VENDOR)/etc/dispconfigs)
endif

ifeq ($(CONFIG_AW_DISPLAY_TEST_TOOLS),true)
PRODUCT_PACKAGES += \
	DEBenchmark \
	glscale \
	g2d-stress-test

PRODUCT_COPY_FILES += $(call find-copy-subdir-files,*,$(VENDOR_DISPLAY_DIR)/librender/tests/glscale-test-data/,$(TARGET_COPY_OUT_VENDOR)/etc/display/glscale-test-data)
PRODUCT_COPY_FILES += $(call find-copy-subdir-files,*,$(VENDOR_DISPLAY_DIR)/cmds/g2d-stress-test/data/,$(TARGET_COPY_OUT_VENDOR)/etc/display/g2d_stress_test/data)
PRODUCT_COPY_FILES += $(call find-copy-subdir-files,*,$(VENDOR_DISPLAY_DIR)/cmds/g2d-stress-test/golden_data/,$(TARGET_COPY_OUT_VENDOR)/etc/display/g2d_stress_test/golden_data)
endif

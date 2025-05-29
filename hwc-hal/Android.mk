# 
# Copyright (C) 2018 The Android Open Source Project
# 
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
# 
#      http://www.apache.org/licenses/LICENSE-2.0
# 
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

ifneq ($(TARGET_BOARD_PLATFORM), epic)
LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE               := hwcomposer.$(TARGET_BOARD_PLATFORM)
LOCAL_PROPRIETARY_MODULE   := true
LOCAL_MODULE_RELATIVE_PATH := hw

LOCAL_C_INCLUDES += \
		hardware/aw/display \
		hardware/aw/display/include  \
		hardware/libhardware/include \
		hardware/aw/display/interfaces/config/1.0/src

LOCAL_CFLAGS += -Wno-unused-parameter \
		-D_board_$(TARGET_BOARD_PLATFORM)_ \
		-DLOG_TAG=\"sunxihwc\" \
		-DHWC2_USE_CPP11 -DHWC2_INCLUDE_STRINGIFICATION

SUNXI_DRM_HWC_ENABLED ?= false

ifeq ($(SUNXI_DRM_HWC_ENABLED), true)
LOCAL_STATIC_LIBRARIES := libhwc-common-static sunxi-drmhwc-static vendor.display.config-V1-service
LOCAL_STATIC_LIBRARIES += sunxi-drmhwc-strategy-static layer_trace_proto
LOCAL_STATIC_LIBRARIES += libhwc_dramdfs_static
ifeq ($(CONFIG_AW_DISPLAY_PARAM), true)
LOCAL_STATIC_LIBRARIES += libdisplayparameter
endif
LOCAL_SHARED_LIBRARIES += libhwc-postprocess
LOCAL_SHARED_LIBRARIES += vendor.display.config-V1-ndk
LOCAL_SHARED_LIBRARIES += libdrm libhidlbase libhidltransport libprotobuf-cpp-lite
else
LOCAL_STATIC_LIBRARIES := libhwc3-static libhwc_dramdfs_static
LOCAL_SHARED_LIBRARIES += libhwc_config vendor.display.config@1.0
LOCAL_SHARED_LIBRARIES += libdisplayconfig vendor.display.config@1.0-impl
LOCAL_SHARED_LIBRARIES += libhwc-postprocess
endif

LOCAL_SRC_FILES := \
		HWComposer.cpp

ifeq ($(shell expr $(PLATFORM_SDK_VERSION) \>= 33), 1)
LOCAL_CFLAGS += -DDMABUFHEAP_AVAILABLE
LOCAL_SHARED_LIBRARIES += libdmabufheap
endif

LOCAL_STATIC_LIBRARIES += libawhdr10p
LOCAL_STATIC_LIBRARIES += libawhdrvivid
LOCAL_STATIC_LIBRARIES += libhwc-planeinfo-static

ifeq ($(CONFIG_AW_DISPLAY_DRAM_DFS_SERVICE), true)
LOCAL_SHARED_LIBRARIES += \
		com.softwinner.dramdfs-V1-ndk \
		libbinder_ndk
endif

ifeq ($(CONFIG_AW_DISPLAY_POWER_CLIENT_SERVICE), true)
LOCAL_SHARED_LIBRARIES += libpower_aidl_client_ndk
endif

LOCAL_SHARED_LIBRARIES += \
		libbase     \
		libcutils   \
		libutils    \
		libui       \
		libion      \
		libsysutils \
		libsync     \
		libprocessgroup \
		liblog \
		libbinder_ndk

# install IDisplayConfig vintf_fragments
ifeq ($(SUNXI_DRM_HWC_ENABLED), true)
LOCAL_REQUIRED_MODULES := displayconfig-aidl-vintf
else
LOCAL_REQUIRED_MODULES := displayconfig-vintf
endif

include $(BUILD_SHARED_LIBRARY)

include $(LOCAL_PATH)/aidl/Android.mk
endif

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
LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := android.hardware.graphics.composer-service.sunxi
LOCAL_VENDOR_MODULE := true

# uncomment the following line to enable Address Sanitizer
# LOCAL_SANITIZE := address

LOCAL_PROPRIETARY_MODULE   := true
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_C_INCLUDES += \
		hardware/aw/display \
		hardware/aw/display/include  \
		hardware/libhardware/include \
		hardware/aw/display/hwc-hal/include \
		hardware/aw/display/hwc-hal/aidl/include

LOCAL_SRC_FILES := \
		ComposerClient.cpp \
		main.cpp \
		ComposerResources.cpp \
		Composer.cpp

LOCAL_CFLAGS += -DHWC2_USE_CPP11 \
		-DHWC2_INCLUDE_STRINGIFICATION \
		-DLOG_TAG=\"sunxihwc\"

ifeq ($(SUNXI_DRM_HWC_ENABLED),true)
	LOCAL_CFLAGS += -DSUNXI_DRM_HWC_ENABLED
endif

LOCAL_STATIC_LIBRARIES := libaidlcommonsupport

LOCAL_SHARED_LIBRARIES += \
		hwcomposer.$(TARGET_BOARD_PLATFORM) \
		libbase     \
		libutils    \
		libui       \
		libion      \
		libsysutils \
		libsync     \
		liblog \
		libbinder \
		libbinder_ndk \
		libEGL \
		libcutils \
		libgralloctypes \
		libhardware \
		libhidlbase \
		libprocessgroup \
		liblog

ifeq ($(CONFIG_AW_DISPLAY_HWC_AIDL_V3),true)
$(info hwc-aidl-hal: using android.hardware.graphics.composer3-V3-ndk for sunxihwc)
LOCAL_VINTF_FRAGMENTS := hwc_aidl_v3.xml
LOCAL_CFLAGS += -DHWC_AIDL_V3
LOCAL_SHARED_LIBRARIES += \
	android.hardware.graphics.composer3-V3-ndk \
	android.hardware.graphics.composer@2.1-resources \
	android.hardware.graphics.composer@2.2-resources \
	android.hardware.graphics.mapper@2.0 \
	android.hardware.graphics.mapper@4.0
else ifeq ($(CONFIG_AW_DISPLAY_HWC_AIDL_V2),true)
$(info hwc-aidl-hal: using android.hardware.graphics.composer3-V2-ndk for sunxihwc)
LOCAL_VINTF_FRAGMENTS := hwc_aidl_v2.xml
LOCAL_CFLAGS += -DHWC_AIDL_V2
LOCAL_SHARED_LIBRARIES += \
	android.hardware.graphics.composer3-V2-ndk \
	composer-resources-2.1 \
	composer-resources-2.2
else
$(info hwc-aidl-hal: using android.hardware.graphics.composer3-V1-ndk for sunxihwc)
LOCAL_VINTF_FRAGMENTS := hwc_aidl_v1.xml
LOCAL_SHARED_LIBRARIES += \
	android.hardware.graphics.composer3-V1-ndk \
	android.hardware.graphics.composer@2.1-resources \
	android.hardware.graphics.composer@2.2-resources \
	android.hardware.graphics.mapper@2.0 \
	android.hardware.graphics.mapper@4.0
endif

LOCAL_INIT_RC := hwc.rc

include $(BUILD_EXECUTABLE)

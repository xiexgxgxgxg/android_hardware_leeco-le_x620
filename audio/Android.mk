LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := audio.primary.mt6797
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_MULTILIB := 32
LOCAL_PROPRIETARY_MODULE := true
LOCAL_SRC_FILES := primary.cpp
LOCAL_HEADER_LIBRARIES := libhardware_headers libaudio_system_headers
LOCAL_SHARED_LIBRARIES := libdl liblog
LOCAL_CPPFLAGS := -std=c++17 -Wall -Werror
include $(BUILD_SHARED_LIBRARY)

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_SRC_FILES := ril_x620_shim.cpp

LOCAL_MODULE := libril_x620_shim
LOCAL_MODULE_TAGS := optional
LOCAL_PROPRIETARY_MODULE := true
LOCAL_MODULE_CLASS := SHARED_LIBRARIES
LOCAL_MULTILIB := 64

LOCAL_WHOLE_STATIC_LIBRARIES := libmtk_ril_compat_static
LOCAL_SHARED_LIBRARIES := liblog libcutils libdl
LOCAL_C_INCLUDES := hardware/ril/include

LOCAL_CFLAGS := -Wall -Wextra -Werror
LOCAL_LDFLAGS := -Wl,-z,global

include $(BUILD_SHARED_LIBRARY)

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libmtk_gralloc_compat
LOCAL_SRC_FILES := android_memset16.c
LOCAL_MULTILIB := both
include $(BUILD_SHARED_LIBRARY)

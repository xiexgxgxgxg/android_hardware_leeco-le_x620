LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libmtk_region_compat
LOCAL_SRC_FILES := Region.cpp
LOCAL_MULTILIB := both
LOCAL_SHARED_LIBRARIES := libui libutils
include $(BUILD_SHARED_LIBRARY)

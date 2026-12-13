LOCAL_PATH := $(call my-dir)
include $(CLEAR_VARS)
LOCAL_MODULE := android.hardware.drm@1.0-impl.x620
LOCAL_PROPRIETARY_MODULE := true
LOCAL_MODULE_RELATIVE_PATH := hw
LOCAL_32_BIT_ONLY := true
x620_drm_default := ../../interfaces/drm/1.0/default
LOCAL_SRC_FILES := \
    $(x620_drm_default)/DrmFactory.cpp \
    $(x620_drm_default)/DrmPlugin.cpp \
    $(x620_drm_default)/CryptoFactory.cpp \
    CryptoPlugin.cpp \
    $(x620_drm_default)/TypeConvert.cpp \
    LegacyPluginPath.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)/include hardware/interfaces/drm/1.0/default \
    frameworks/native/include frameworks/av/include
LOCAL_SHARED_LIBRARIES := android.hardware.drm@1.0 android.hidl.memory@1.0 \
    libcutils libhidlbase libhidlmemory liblog libstagefright_foundation libutils
LOCAL_STATIC_LIBRARIES := android.hardware.drm@1.0-helper
include $(BUILD_SHARED_LIBRARY)

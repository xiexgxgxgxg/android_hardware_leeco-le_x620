LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := libmtk_ril_compat_static
LOCAL_SRC_FILES := mtk_ril_compat.c
LOCAL_SHARED_LIBRARIES := libcutils
LOCAL_MULTILIB := both
include $(BUILD_STATIC_LIBRARY)

include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
    mtk_xlog.cpp \
    mtk_gui.cpp \
    MediatekHacks.cpp \
    mtkaudio.cpp  \
    mtk_ui.cpp \
    mtk_omx.cpp \
    mtk_logwrap.cpp \
    icu55.c \
    crypto.c \
    ssl.c

# only for 32bit libraries
LOCAL_SRC_FILES_32 := mtk_string.cpp
LOCAL_SRC_FILES_32 += mtk_wvm32.cpp
# only for 64bit libraries
LOCAL_SRC_FILES_64 := mtk_parcel.cpp
LOCAL_SRC_FILES_64 += mtk_wvm64.cpp

LOCAL_WHOLE_STATIC_LIBRARIES := libmtk_ril_compat_static

LOCAL_SHARED_LIBRARIES := libbinder libutils liblog libgui libssl libui \
                          libandroidicu libcrypto libstagefright_foundation \
                          liblogwrap libcutils libnetutils libutilscallstack
LOCAL_C_INCLUDES += frameworks/av/media/mtp/ system/core/include/ frameworks/rs/server/ frameworks/av/include/ hardware/libhardware/include/
LOCAL_MODULE := libmtk_symbols
LOCAL_MODULE_TAGS := optional

LOCAL_CLANG := true
LOCAL_CPPFLAGS := -std=c++17
# LOCAL_SANITIZE := integer
LOCAL_CPPFLAGS += -Wno-exit-time-destructors
LOCAL_CPPFLAGS += -Wno-global-constructors
LOCAL_CPPFLAGS += -Wno-c++98-compat-pedantic
LOCAL_CPPFLAGS += -Wno-four-char-constants
LOCAL_CPPFLAGS += -Wno-padded

include $(BUILD_SHARED_LIBRARY)

# Keep the legacy logging bridge available to graphics blobs without libgui.
include $(CLEAR_VARS)
LOCAL_MODULE := libmtk_xlog
LOCAL_SRC_FILES := mtk_xlog.cpp
LOCAL_SHARED_LIBRARIES := liblog
LOCAL_MULTILIB := both
include $(BUILD_SHARED_LIBRARY)

# The legacy MTK logger uses four liblog functions private to static clients.
include $(CLEAR_VARS)
LOCAL_MODULE := libx620_logprint
LOCAL_MULTILIB := 32
LOCAL_WHOLE_STATIC_LIBRARIES := liblog
LOCAL_LDFLAGS := -Wl,--version-script,$(LOCAL_PATH)/logprint.map
LOCAL_ADDITIONAL_DEPENDENCIES := $(LOCAL_PATH)/logprint.map
include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := libx620_display_compat
LOCAL_MULTILIB := 64
LOCAL_SRC_FILES := display_compat.cpp
LOCAL_SHARED_LIBRARIES := libgui libbinder libutils
include $(BUILD_SHARED_LIBRARY)

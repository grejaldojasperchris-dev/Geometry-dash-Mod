LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := dobby
LOCAL_SRC_FILES := prebuilt/$(TARGET_ARCH_ABI)/libdobby.a
include $(PREBUILT_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := gdstandalone
LOCAL_SRC_FILES := mod_main.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH)
LOCAL_CPPFLAGS += -std=c++17
LOCAL_STATIC_LIBRARIES := dobby
LOCAL_LDLIBS := -llog -ldl
include $(BUILD_SHARED_LIBRARY)

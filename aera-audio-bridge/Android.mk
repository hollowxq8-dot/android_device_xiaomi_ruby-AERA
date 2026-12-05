LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := aera-audio-bridge
LOCAL_MODULE_CLASS := RECOVERY_EXECUTABLES
LOCAL_MODULE_TAGS := optional
LOCAL_MODULE_PATH := $(TARGET_RECOVERY_ROOT_OUT)/system/bin

LOCAL_SRC_FILES := aera-audio-bridge.c

LOCAL_CFLAGS := \
    -std=c11 \
    -O2 \
    -Wall \
    -Wextra \
    -Werror

LOCAL_C_INCLUDES := \
    bionic/libc/kernel/uapi

include $(BUILD_EXECUTABLE)

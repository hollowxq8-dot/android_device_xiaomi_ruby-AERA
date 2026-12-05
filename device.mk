LOCAL_PATH := device/xiaomi/ruby

# Soong namespaces
PRODUCT_SOONG_NAMESPACES += $(DEVICE_PATH) 

# Dynamic
PRODUCT_USE_DYNAMIC_PARTITIONS := true

# API
PRODUCT_SHIPPING_API_LEVEL := 32
PRODUCT_TARGET_VNDK_VERSION := 31

# A/B
AB_OTA_UPDATER := true
ENABLE_VIRTUAL_AB := true
TARGET_ENFORCE_AB_OTA_PARTITION_LIST := true
AB_OTA_PARTITIONS += \
    audio_dsp \
    boot \
    dpm \
    dtbo \
    gz \
    lk \
    logo \
    mcupm \
    md1img \
    mi_ext \
    odm \
    odm_dlkm \
    pi_img \
    preloader_raw \
    product \
    scp \
    spmfw \
    sspm \
    system \
    system_ext \
    tee \
    vbmeta \
    vbmeta_system \
    vbmeta_vendor \
    vendor \
    vendor_boot \
    vendor_dlkm \

# A/B
AB_OTA_POSTINSTALL_CONFIG += \
    RUN_POSTINSTALL_system=true \
    POSTINSTALL_PATH_system=system/bin/mtk_plpath_utils \
    FILESYSTEM_TYPE_system=ext4 \
    POSTINSTALL_OPTIONAL_system=true

# Boot control HAL
PRODUCT_PACKAGES += \
    android.hardware.boot@1.2-mtkimpl \
    android.hardware.boot@1.0-impl-1.2-mtkimpl \
    android.hardware.boot@1.2-mtkimpl.recovery \
    bootctrl.mt6877

PRODUCT_PACKAGES += \
    android.hardware.boot@1.2-impl \
    android.hardware.boot@1.2-impl.recovery \
    android.hardware.boot@1.2-service

# Fastbootd
PRODUCT_PACKAGES += \
    android.hardware.fastboot@1.0-impl-mock \
    fastbootd

PRODUCT_PACKAGES += \
    otapreopt_script \
    cppreopts.sh \
    update_engine \
    update_verifier \
    update_engine_sideload \
    checkpoint_gc

# Health
PRODUCT_PACKAGES += \
    android.hardware.health@2.1-impl \
    android.hardware.health@2.1-service \
    android.hardware.health@2.1-impl.recovery \
    android.hardware.health@2.1-service.rc

# Additional binaries & libraries needed for recovery
TARGET_RECOVERY_DEVICE_MODULES += \
    libkeymaster4 \
    libkeymaster41 \
    libkeymaster4_1support \
    libkeymaster_messages \
    libpuresoftkeymasterdevice \
    libtinyalsa

# Wi-Fi & Audio packages
PRODUCT_PACKAGES += \
    wpa_supplicant \
    wpa_cli \
    wpa_supplicant.conf \
    tinyalsa \
    tinymix \
    tinyplay \
    tinycap \
    libtinyalsa

# Audio HAL for recovery
PRODUCT_PACKAGES += \
    audio.primary.mt6877 \
    libaudioprimarymt6877 \
    libaudioclient \
    libaudiomixer

# Recovery product copy files
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/recovery/root/system/etc/wifi/wpa_supplicant.conf:recovery/root/system/etc/wifi/wpa_supplicant.conf \
    $(LOCAL_PATH)/recovery/root/system/bin/wifi-service.sh:recovery/root/system/bin/wifi-service.sh \
    $(LOCAL_PATH)/recovery/root/system/bin/aera-audio-bridge:recovery/root/system/bin/aera-audio-bridge

RECOVERY_LIBRARY_SOURCE_FILES += \
    $(TARGET_OUT_SHARED_LIBRARIES)/libkeymaster4.so \
    $(TARGET_OUT_SHARED_LIBRARIES)/libkeymaster41.so \
    $(TARGET_OUT_SHARED_LIBRARIES)/libkeymaster4_1support.so \
    $(TARGET_OUT_SHARED_LIBRARIES)/libkeymaster_messages.so \
    $(TARGET_OUT_SHARED_LIBRARIES)/libpuresoftkeymasterdevice.so \
    $(TARGET_OUT_SHARED_LIBRARIES)/libtinyalsa.so

# Include variant detector and modified libresetprop (libresetprop_ruby)
PRODUCT_PACKAGES += \
    libresetprop_ruby \
    ruby-detect-variant

# Graphics HAL packages for GPU support
PRODUCT_PACKAGES += \
    vendor.gles_vendor \
    vendor.mali.vendor

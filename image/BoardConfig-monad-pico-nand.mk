#!/bin/bash

# MONAD-PICO minimal SPI NAND Buildroot config for Luckfox Pico Mini B (RV1103).
# Derived from project/cfg/BoardConfig_IPC/BoardConfig-SPI_NAND-Buildroot-RV1103_Luckfox_Pico_Mini-IPC.mk
# in LuckfoxTECH/luckfox-pico at commit 824b817f889c2cbff1d48fcdb18ab494a68f69d1.

export LF_ORIGIN_BOARD_CONFIG=BoardConfig-SPI_NAND-Buildroot-RV1103_Luckfox_Pico_Mini-IPC.mk
export RK_CHIP=rv1106
export RK_ARCH=arm
export RK_TOOLCHAIN_CROSS=arm-rockchip830-linux-uclibcgnueabihf

# Reclaim 23 MB of RAM from the stock 24M camera CMA pool.
export RK_BOOTARGS_CMA_SIZE="1M"

# Target 128 MB SPI NAND with the stock UBIFS partition layout for safe RKDevTool flashing.
export RK_BOOT_MEDIUM=spi_nand
export RK_UBOOT_DEFCONFIG=luckfox_rv1106_uboot_defconfig
# Contains rk-sfc.config, because the SDK takes only one fragment.
export RK_UBOOT_DEFCONFIG_FRAGMENT=monad-pico-uboot.config
export RK_PARTITION_CMD_IN_ENV="256K(env),256K@256K(idblock),512K(uboot),4M(boot),30M(oem),6M(userdata),85M(rootfs)"
export RK_PARTITION_FS_TYPE_CFG=rootfs@IGNORE@ubifs,oem@/oem@ubifs,userdata@/userdata@ubifs
export RK_MISC=wipe_all-misc.img

# Keep empty oem.img partition packaging so update.img matches the SPI NAND partition table.
export RK_BUILD_APP_TO_OEM_PARTITION=y

# Kernel defconfig + MONAD-PICO fragment (PREEMPT, performance governor, UAC2, HID/HIDRAW, IKCONFIG).
export RK_KERNEL_DEFCONFIG=luckfox_rv1106_linux_defconfig
export RK_KERNEL_DEFCONFIG_FRAGMENT=monad-pico.config
export RK_KERNEL_DTS=rv1103g-luckfox-pico-mini.dts

# Minimal Buildroot rootfs (image/build_image.sh installs image/monad_pico_defconfig here).
export LF_TARGET_ROOTFS=buildroot
export RK_BUILDROOT_DEFCONFIG=luckfox_pico_defconfig

# Keep luckfox-config (runtime host/peripheral toggle) and root shadow, plus our minimal overlay.
# Drops webbee, Wi-Fi firmware, Samba, Python, and camera/rkipc init scripts.
export RK_POST_OVERLAY="overlay-luckfox-config overlay-luckfox-buildroot-shadow overlay-monad-pico"

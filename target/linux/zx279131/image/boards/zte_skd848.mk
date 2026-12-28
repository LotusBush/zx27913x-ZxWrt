# SPDX-License-Identifier: GPL-2.0-only
#
# SKD848 (ZX279131, 512 MiB DDR3, 256 MiB SPI-NAND, 4x GbE,
# dual PCIe MT7915 Wi-Fi 6, USB 3.0 + USB 2.0, GN28L95 BOSA)
#
# ZTE 131 vendor header 0x1e0 (header CRC @0x118) + FIT in the kernel1 slot
# (0x2200000, 32 MiB); rootfs/overlay live in the concatenated 202 MiB shared
# UBI (ubi-concat).  Kernel-slot sysupgrade only (no factory image).

define Device/zte_skd848
  $(Device/zx279131-onu)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := SKD848
  DEVICE_DTS := zx279131-zte-skd848
  SUPPORTED_DEVICES += zte,skd848
  DEVICE_DTS_CONFIG := conf@00080002
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  KERNEL = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb | skd848-kernel-slot
  KERNEL_INITRAMFS = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb
  KERNEL_SIZE := 31744k
  IMAGES := sysupgrade.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  DEVICE_PACKAGES += kmod-mt7915e kmod-mt7915-firmware wpad-openssl zte-mtwifi-support \
                     zte-pon-calibrate \
                     luci-theme-carbon luci-app-iptv luci-app-passwall \
                     luci-app-zx279131-hw luci-i18n-iptv-zh-cn \
                     luci-i18n-zx279131-hw-zh-cn luci-i18n-passwall-zh-cn \
                     xray-core sing-box haproxy v2ray-plugin simple-obfs-client \
                     iw ethtool i2c-tools usbutils pciutils htop
endef
TARGET_DEVICES += zte_skd848

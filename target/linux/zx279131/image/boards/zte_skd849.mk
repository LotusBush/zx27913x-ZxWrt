# SPDX-License-Identifier: GPL-2.0-only
#
# SKD849 (ZX279131, 512 MiB DDR3, 256 MiB parallel NAND Toshiba TC58NVG1S3H,
# 4x GbE, PCIe MT7916 Wi-Fi 6E, USB 3.0 + USB 2.0, GN28L95 BOSA)
#
# ZTE 131 vendor header 0x1e0 (header CRC @0x118) + FIT in the kernel1 slot
# (0x2200000, 32 MiB); rootfs/overlay live in the concatenated 202 MiB shared
# UBI (ubi-concat). Kernel-slot sysupgrade only (no factory image).

define Device/zte_skd849
  $(Device/zx279131-onu)
  DEVICE_VENDOR := ZTE
  DEVICE_MODEL := SKD849
  DEVICE_DTS := zx279131-zte-skd849
  SUPPORTED_DEVICES += zte,skd849
  DEVICE_DTS_CONFIG := conf@00080002
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  KERNEL = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb | skd849-kernel-slot
  KERNEL_INITRAMFS = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb
  KERNEL_SIZE := 31744k
  IMAGES := sysupgrade.bin
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
  DEVICE_PACKAGES += kmod-mt7915e kmod-mt7915-firmware kmod-mt7916-firmware \
                     wpad-openssl zte-mtwifi-support \
                     zte-pon-calibrate \
                     luci-theme-carbon luci-app-iptv luci-app-passwall \
                     luci-app-zx279131-hw luci-i18n-iptv-zh-cn \
                     luci-i18n-zx279131-hw-zh-cn luci-i18n-passwall-zh-cn \
                     iw ethtool i2c-tools usbutils pciutils htop iperf3
endef
TARGET_DEVICES += zte_skd849

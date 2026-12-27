# SPDX-License-Identifier: GPL-2.0-only
# KernelPackage for the ZX279131 standalone XPON driver used by the
# ZX279131_ONU_COMMON_PACKAGES (T60G / SKD848) flow: calibrate first,
# then insmod zx279131-pon.ko from /etc/init.d/zx279131-pon.

define KernelPackage/zx279131-pon
  SUBMENU:=Network Devices
  TITLE:=ZTE ZX279131 standalone XPON support
  DEPENDS:=@TARGET_zx279131 +kmod-i2c-core
  FILES:=$(LINUX_DIR)/drivers/net/ethernet/zte/zx279131-pon.ko
  KCONFIG:=CONFIG_ZTE_ZX279131_PON
endef

define KernelPackage/zx279131-pon/description
  Standalone XPON driver for ZTE ZX279131 SoCs (XMAC XG-PON / PLOAM,
  board DT BOSA GPIO and I2C wiring).
endef

$(eval $(call KernelPackage,zx279131-pon))

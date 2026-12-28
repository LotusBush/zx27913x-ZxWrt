include $(TOPDIR)/rules.mk

PKG_NAME:=zte-pon-calibrate
PKG_VERSION:=1.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only

include $(INCLUDE_DIR)/package.mk

PKG_FILE_DEPENDS := \
	$(TOPDIR)/package/zte/zte-core/src \
	$(TOPDIR)/package/zte/zte-pon-tools/src \
	$(CURDIR)/src

define Package/zte-pon-calibrate
  SECTION:=net
  CATEGORY:=Network
  SUBMENU:=ZTE ZX279131
  TITLE:=ZWRT native BOSA optical calibration (GN28L95/GN28L96/GN28L97/UX3360/UX3361)
  DEPENDS:=@TARGET_zx279131 +kmod-i2c-gpio
endef

define Package/zte-pon-calibrate/description
  ZWRT native zte-core/src/pon_calibrate.c + zte_core_common.c compiled
  standalone for ZX279131: full OEM partition discovery, BOB chip auto
  detection, BOSA calibration and /var/run/zte-pon-calib.state reporting.
endef

ZTE_CORE_SRC:=$(TOPDIR)/package/zte/zte-core/src
ZTE_POND_SRC:=$(TOPDIR)/package/zte/zte-pon-tools/src

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) $(ZTE_CORE_SRC)/zte_core.h $(ZTE_CORE_SRC)/pon_calibrate.c \
		$(ZTE_CORE_SRC)/zte_core_common.c $(PKG_BUILD_DIR)/
	$(CP) $(ZTE_POND_SRC)/zte_pond.h $(ZTE_POND_SRC)/uci_cfg.c $(ZTE_POND_SRC)/ponctl.c $(PKG_BUILD_DIR)/
	$(CP) ./src/main.c $(PKG_BUILD_DIR)/
	mkdir -p $(PKG_BUILD_DIR)/linux
	$(CP) ./src/zte_pon.h $(PKG_BUILD_DIR)/linux/zte_pon.h
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) -DZTE_CORE_ENABLE_PON=1 -Dloff_t=off_t -o $(PKG_BUILD_DIR)/zte-pon-calibrate \
		$(PKG_BUILD_DIR)/pon_calibrate.c $(PKG_BUILD_DIR)/zte_core_common.c \
		$(PKG_BUILD_DIR)/uci_cfg.c $(PKG_BUILD_DIR)/main.c -I$(PKG_BUILD_DIR)
endef

define Package/zte-pon-calibrate/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/zte-pon-calibrate $(1)/usr/sbin/zte-pon-calibrate
endef

$(eval $(call BuildPackage,zte-pon-calibrate))

include $(TOPDIR)/rules.mk

PKG_NAME:=zx279131-pon-calibrate
PKG_VERSION:=1.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only

include $(INCLUDE_DIR)/package.mk

define Package/zx279131-pon-calibrate
  SECTION:=net
  CATEGORY:=Network
  SUBMENU:=ZTE ZX279131
  TITLE:=SKD848 GN28L95 BOSA calibration from retained wlan JFFS2
  DEPENDS:=@TARGET_zx279131
endef

define Package/zx279131-pon-calibrate/description
  Skd848-specific GN28L95 BOSA optical calibration derived from ZWRT's
  native zte-core/src/pon_calibrate.c program_gn28l95_ascii(): reads the
  five OEM ASCII tables from the retained wlan JFFS2 partition and writes
  them to the BOSA on i2c-0 addr 0x51 before the PON driver probes.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) -o $(PKG_BUILD_DIR)/zx279131-pon-calibrate \
		$(PKG_BUILD_DIR)/zx279131-pon-calibrate.c
endef

define Package/zx279131-pon-calibrate/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/zx279131-pon-calibrate $(1)/usr/sbin/zx279131-pon-calibrate
endef

$(eval $(call BuildPackage,zx279131-pon-calibrate))

# SPDX-License-Identifier: GPL-2.0-only

include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/image.mk

# Linux 7.3 bundled dtc removed the obsolete graph_child_address check.
DTC_FLAGS := $(filter-out -Wno-graph_child_address,$(DTC_FLAGS))

KERNEL_LOADADDR := 0x80200000
KERNEL_ENTRY := 0x80200000

# T60G stock U-Boot (2016.01-rc3) unconditionally reads FIT load/entry as
# 64-bit (2-cell) values regardless of #address-cells; emit 64-bit cells.
define Build/fit-64bit
	$(call Build/fit-its,$(1))
	$(SED) 's/#address-cells = <1>;/#address-cells = <2>;/' \
	       -e 's/load = <\([^>]*\)>;/load = <0x0 \1>;/' \
	       -e 's/entry = <\([^>]*\)>;/entry = <0x0 \1>;/' $@.its
	$(call Build/fit-image,$(1))
endef

# Pack a FIT image into the 480-byte ZTE ONU vendor header used by the
# stock T60G bootloader.  No separate rootfs is attached: the rootfs stays
# inside the initramfs FIT.
define Build/zte-onu-kernel-slot
	$(STAGING_DIR_HOST)/bin/python3 \
		$(TOPDIR)/target/linux/zte/mkfw/zte-onu-mkfw.py \
		"$@" "$@.new" \
		$(if $(1),--slot-size $(1)) \
		-v "$(VERSION_DIST) $(VERSION_NUMBER)" -p "$(DEVICE_VENDOR) $(DEVICE_MODEL)" && \
	mv "$@.new" "$@"
endef

# SKD848 (ZX279131) kernel1 slot: ZTE 131 vendor header 0x1e0 (header CRC at
# 0x118) + FIT (conf@00080002, 2-cell load/entry).  Written to kernel1
# @0x2200000 by the SKD848 loader.
define Build/skd848-kernel-slot
	$(STAGING_DIR_HOST)/bin/python3 \
		$(TOPDIR)/target/linux/zx279131/image/skd848/mk-slot.py \
		$(TOPDIR)/target/linux/zx279131/image/skd848/skd848_slot_hdr.bin \
		"$@" "$@.new"
	@mv "$@.new" "$@"
endef

# SKD849 (ZX279131) kernel1 slot: same ZTE 131 vendor header 0x1e0 as
# SKD848, with its own slot header template extracted from SKD849 stock
# mtd6-kernel1.bin (29 header bytes differ from SKD848).
define Build/skd849-kernel-slot
	$(STAGING_DIR_HOST)/bin/python3 \
		$(TOPDIR)/target/linux/zx279131/image/skd848/mk-slot.py \
		$(TOPDIR)/target/linux/zx279131/image/skd849/skd849_slot_hdr.bin \
		"$@" "$@.new"
	@mv "$@.new" "$@"
endef

define Device/Default
  PROFILES := Default
  FILESYSTEMS := squashfs
  KERNEL_NAME := Image
  KERNEL = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb
  KERNEL_INITRAMFS = kernel-bin | gzip | fit-64bit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb with-initrd
  KERNEL_SUFFIX := .itb
  KERNEL_INITRAMFS_SUFFIX := .itb
  DEVICE_DTS_DIR := $(DTS_DIR)/zte
  DEVICE_DTS_CONFIG := config-1
  IMAGES :=
endef

include zx279131-onu.mk
-include $(sort $(wildcard $(CURDIR)/boards/*.mk))

$(eval $(call BuildImage))

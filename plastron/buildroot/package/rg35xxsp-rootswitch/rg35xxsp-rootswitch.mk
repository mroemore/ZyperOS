################################################################################
#
# rg35xxsp-rootswitch: the RG35XX SP's initramfs program
#
################################################################################

# The Brick's program (package/brick-rootswitch/src), which mounts the root the
# boot script names and hands over to it, built for the SP's card: no partition
# names to find the root by (the SP's card is MBR, and MBR partitions have
# none), and no root update from a games partition (the SP's has none until
# its first boot's datapart makes one, and this delivery's updates are the
# slots themselves). The two flags are rootswitch.c's own; its header says why
# it is one file with two builds and not two files.
#
# It goes in the initramfs, not the root: board/rg35xxsp/post-image.sh packs it
# as /rdinit, with the boot files.
RG35XXSP_ROOTSWITCH_VERSION = local
RG35XXSP_ROOTSWITCH_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/brick-rootswitch/src
RG35XXSP_ROOTSWITCH_SITE_METHOD = local
RG35XXSP_ROOTSWITCH_LICENSE = GPL-3.0+
RG35XXSP_ROOTSWITCH_INSTALL_TARGET = NO
RG35XXSP_ROOTSWITCH_INSTALL_IMAGES = YES
# For board/rg35xxsp/post-image.sh, which compresses the kernel with host-lz4:
# Buildroot has no option for host-lz4 alone, and the build host's own lz4
# would put a tool from outside the build into what goes on the card
RG35XXSP_ROOTSWITCH_DEPENDENCIES = host-lz4

define RG35XXSP_ROOTSWITCH_BUILD_CMDS
	$(TARGET_CC) -static -O2 -Wall -Wextra \
		-DROOTSWITCH_NAMED_PARTS=0 -DROOTSWITCH_ROOT_UPDATE=0 \
		-o $(@D)/rdinit $(@D)/rootswitch.c
	$(TARGET_STRIP) $(@D)/rdinit
endef

define RG35XXSP_ROOTSWITCH_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0755 $(@D)/rdinit $(BINARIES_DIR)/rdinit
endef

$(eval $(generic-package))

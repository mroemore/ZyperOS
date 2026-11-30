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
	$(RG35XXSP_ROOTSWITCH_PROBE_BUILD)
endef

define RG35XXSP_ROOTSWITCH_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0755 $(@D)/rdinit $(BINARIES_DIR)/rdinit
	$(RG35XXSP_ROOTSWITCH_PROBE_INSTALL)
endef

# The one option that makes a card a probe card: board/rg35xxsp/probe's
# firstframe, built here and left in images/ for board/rg35xxsp/post-image.sh,
# which packs it as /rdinit and rootswitch as /rdinit-root when it is there.
# Nothing above this line reads it: with the option off the build half is
# empty and the install half takes a stale binary back out.
ifeq ($(BR2_PACKAGE_RG35XXSP_ROOTSWITCH_PROBE),y)
define RG35XXSP_ROOTSWITCH_PROBE_BUILD
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -static -O2 -Wall -Wextra \
		-o $(@D)/firstframe $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/probe/firstframe.c
	$(TARGET_STRIP) $(@D)/firstframe
endef
define RG35XXSP_ROOTSWITCH_PROBE_INSTALL
	$(INSTALL) -D -m 0755 $(@D)/firstframe $(BINARIES_DIR)/firstframe
endef
else
# images/ outlives a package, and post-image.sh packs whatever is in it: the
# binary a probe build left is taken back out here, so the card made after the
# option is turned off is a normal card and not one with a probe in its
# initramfs.
define RG35XXSP_ROOTSWITCH_PROBE_INSTALL
	$(RM) $(BINARIES_DIR)/firstframe
endef
endif

$(eval $(generic-package))

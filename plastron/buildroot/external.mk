# The handheld this system is for (Config.in's BR2_PLASTRON_DEVICE) and its
# build as ZyperOS states it, ZYDEV_*: its Diatom port, the helpers its
# payload carries (ZyperOS's config/device/<id>.mk, from
# src/device/<id>_build.c). Read once, here, before the packages that use it.
PLASTRON_DEVICE = $(call qstrip,$(BR2_PLASTRON_DEVICE))
-include /zyperos/config/device/$(PLASTRON_DEVICE).mk

include $(sort $(wildcard $(BR2_EXTERNAL_PX2_PATH)/package/*/*.mk))

# The Pixel 2 device tree comes from ROCKNIX (board/px2/dts), including its
# own rk3326.dtsi, which replaces mainline's the same way ROCKNIX's build does.
# Copied in before every kernel build, not once after the source is patched:
# as a post-patch hook an edit here never reached a rebuilt kernel (the LED
# polarity fix, 2026-10-08), only one built from a fresh source tree.
define PX2_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/* $(@D)/arch/arm64/boot/dts/rockchip/
	grep -q rk3326s-gkd-pixel2 $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		echo 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326s-gkd-pixel2.dtb' >> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
# Only for the Pixel 2's kernel: QEMU's builds none
ifneq ($(findstring pixel2,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += PX2_LINUX_ADD_DTS
endif

# The R36S's device trees (board/r36s/dts: ROCKNIX's and ZyperOS's over it),
# on the Pixel 2's rk3326.dtsi, as the Pixel 2's are added, and built with
# their symbols (-@), so the boot script can lay a panel's overlay on them
# (board/r36s/boot-prelude.cmd)
define R36S_LINUX_ADD_DTS
	cp $(BR2_EXTERNAL_PX2_PATH)/board/px2/dts/rk3326.dtsi $(BR2_EXTERNAL_PX2_PATH)/board/r36s/dts/* \
		$(@D)/arch/arm64/boot/dts/rockchip/
	grep -q rk3326-gameconsole-r36s-zyperos $(@D)/arch/arm64/boot/dts/rockchip/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_ROCKCHIP) += rk3326-gameconsole-r36s.dtb rk3326-gameconsole-r36s-zyperos.dtb' \
		'DTC_FLAGS_rk3326-gameconsole-r36s := -@' 'DTC_FLAGS_rk3326-gameconsole-r36s-zyperos := -@' \
		>> $(@D)/arch/arm64/boot/dts/rockchip/Makefile
endef
ifneq ($(findstring r36s,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
LINUX_PRE_BUILD_HOOKS += R36S_LINUX_ADD_DTS
endif

# The RG35XX SP's device trees (board/rg35xxsp/dts: ZyperOS's over ROCKNIX's
# H700 chain, which the patches bring in), copied into mainline's allwinner
# folder and given rules beside the trees there; and the firmware
# linux-rg35xxsp.config embeds (CONFIG_EXTRA_FIRMWARE_DIR). Of that firmware,
# only the two panel descriptors are in board/rg35xxsp/firmware: the RTL8821CS's
# Wi-Fi firmware and wireless-regdb are taken from the Buildroot packages the
# defconfig already selects (BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88,
# BR2_PACKAGE_WIRELESS_REGDB), so the kernel builds from the same files, at the
# same versions and hashes, that Buildroot installs in /lib/firmware with their
# licence texts. The kernel's configure step waits for those packages (an
# order-only prerequisite, as the kernel package's own dependencies are, so the
# step is not re-run every build), and the pre-build hook copies the files from
# their build trees. Buildroot builds the one tree the defconfig names, the
# unit's; the v2-panel tree gets its rule too, so a unit with that panel can be
# built by hand and checked (board/rg35xxsp/dts/README says which unit each is
# for), and only the unit's is written to the card.
define RG35XXSP_LINUX_ADD_FILES
	cp $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/dts/*.dts $(@D)/arch/arm64/boot/dts/allwinner/
	rm -rf $(@D)/external-firmware
	mkdir -p $(@D)/external-firmware/rtw88
	cp -a $(BR2_EXTERNAL_PX2_PATH)/board/rg35xxsp/firmware/. $(@D)/external-firmware/
	cp $(LINUX_FIRMWARE_DIR)/rtw88/rtw8821c_fw.bin $(@D)/external-firmware/rtw88/
	cp $(WIRELESS_REGDB_DIR)/regulatory.db $(WIRELESS_REGDB_DIR)/regulatory.db.p7s \
		$(@D)/external-firmware/
	grep -q sun50i-h700-anbernic-rg35xxsp-zyperos $(@D)/arch/arm64/boot/dts/allwinner/Makefile || \
		printf '%s\n' 'dtb-$$(CONFIG_ARCH_SUNXI) += sun50i-h700-anbernic-rg35xxsp-zyperos.dtb sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dtb' \
		>> $(@D)/arch/arm64/boot/dts/allwinner/Makefile
endef
ifneq ($(findstring rg35xxsp,$(BR2_LINUX_KERNEL_INTREE_DTS_NAME)),)
$(LINUX_DIR)/.stamp_configured: | linux-firmware wireless-regdb
LINUX_PRE_BUILD_HOOKS += RG35XXSP_LINUX_ADD_FILES
endif

# The Brick's SDL2 draws through Imagination's EGL on the framebuffer, with
# the video driver board/brick/patches/sdl2 adds (it is off unless asked for)
ifeq ($(BR2_PACKAGE_PVR_GE8300),y)
SDL2_CONF_OPTS += --enable-video-pvrfb
endif

# The squashfs root with the boot's files first, in the order it reads them
# (each board's squashfs-sort.txt), packed together at the image's front so
# they come off the card in a few large reads. Here, as Buildroot's squashfs
# options have no sort list (its compression options follow the compressor
# and can't be set), and this file is read after fs/*.mk. The Brick is told
# apart by its rootswitch, the GKD Pixel 2 by its usbrole
ifeq ($(BR2_PACKAGE_BRICK_ROOTSWITCH),y)
ROOTFS_SQUASHFS_ARGS += -sort $(BR2_EXTERNAL_PX2_PATH)/board/brick/squashfs-sort.txt
else ifeq ($(BR2_PACKAGE_USBROLE),y)
ROOTFS_SQUASHFS_ARGS += -sort $(BR2_EXTERNAL_PX2_PATH)/board/px2/squashfs-sort.txt
endif

# Desktop OpenGL in SDL2, on the display through EGL, for PortMaster's ports:
# Stardew Valley's MonoGame asks SDL for an OpenGL 2.1 context, which the port
# serves with its own gl4es (OpenGL over the GLES2 Panfrost already has),
# named in SDL_VIDEO_GL_DRIVER. Buildroot ties SDL2's OpenGL to X11, so it is
# asked for here. Its configure wants GL/gl.h, which Mesa installs once it
# builds desktop GL (mesa3d-px2's -Dopengl=true).
ifeq ($(BR2_PACKAGE_MESA3D_PX2),y)
SDL2_CONF_OPTS += --enable-video-opengl
endif

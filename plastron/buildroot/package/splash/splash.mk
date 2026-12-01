################################################################################
#
# splash: ZyperOS's boot animation, from the moment the panel lights
#
################################################################################

SPLASH_VERSION = 1.0
SPLASH_SITE = $(BR2_EXTERNAL_PX2_PATH)/package/splash/src
SPLASH_SITE_METHOD = local
SPLASH_LICENSE = GPL-3.0+
SPLASH_LICENSE_FILES = LICENSE
# What the handheld's panel takes, from its defconfig or its board's fragment
# (Config.in): how it draws, and which pictures here are its size. The TrimUI
# Brick's display is a framebuffer at 1024x768 (frames-brick.bin); the Smart
# Pro's is the Brick's display driver too, its framebuffer 1280x720, with its
# own frames and pictures in smartpro/ (scripts/make-splash-frames.py
# --smartpro, ZyperOS's tools/genclosed.py). The R36S scans 640x480
# landscape: its frames and first-start pictures, in r36s/, are the Pixel's
# turned back (scripts/make-splash-frames.py --r36s). The Pixel's stay
# 480x640, already turned.
SPLASH_FRAMES = $(call qstrip,$(BR2_PACKAGE_SPLASH_FRAMES))
SPLASH_FRAMES_LIGHT = $(call qstrip,$(BR2_PACKAGE_SPLASH_FRAMES_LIGHT))
SPLASH_PICTURES_DIR = $(call qstrip,$(BR2_PACKAGE_SPLASH_PICTURES))
# A slow start's lines (src/slowline.h), each language's, and the letters of
# the tester's view (glyphs.bin, ZyperOS's tools/genbootslow.py), at the
# panel's scale
SPLASH_SLOW = $(call qstrip,$(BR2_PACKAGE_SPLASH_SLOW))
ifeq ($(BR2_PACKAGE_SPLASH_FB),y)
SPLASH_DEPENDENCIES = zlib
SPLASH_SOURCE_C = splash-fb.c
SPLASH_PICTURES = $(if $(SPLASH_PICTURES_DIR),$(SPLASH_PKGDIR)/$(SPLASH_PICTURES_DIR),$(SPLASH_PKGDIR))
SPLASH_LIBS = -lz
# The picture for a card without the closed files (splash-fb.c's missing),
# one a language, and the letters of the start's line, from ZyperOS's
# tools/genclosed.py
# And Beard's frames, for a card whose Appearance asks for them
# (splash-fb.c, theme_light), where the panel has them: where it has none,
# splash-fb.c plays frames.bin whatever the choice
define SPLASH_INSTALL_FIRST_START
	$(INSTALL) -d $(TARGET_DIR)/usr/share/splash
	$(INSTALL) -m 0644 $(SPLASH_PICTURES)/closed-missing*.bin $(SPLASH_PKGDIR)/glyphs.bin \
		$(TARGET_DIR)/usr/share/splash/
	$(if $(SPLASH_FRAMES_LIGHT),$(INSTALL) -m 0644 $(SPLASH_PKGDIR)/$(SPLASH_FRAMES_LIGHT) \
		$(TARGET_DIR)/usr/share/splash/frames-light.bin)
endef
else
SPLASH_DEPENDENCIES = libdrm zlib host-pkgconf
SPLASH_SOURCE_C = splash.c
SPLASH_ART = $(if $(SPLASH_PICTURES_DIR),$(SPLASH_PICTURES_DIR)/,)
SPLASH_LIBS = $$($(PKG_CONFIG_HOST_BINARY) --cflags --libs libdrm) -lz -lm
# The first start's line and bar over the loop (splash.c, copy_start), in
# each of ZyperOS's languages (first-start-CODE.bin beside English's), and
# Beard's frames and line, for a card whose Appearance asks for them
# (splash.c, theme_light)
define SPLASH_INSTALL_FIRST_START
	$(INSTALL) -d $(TARGET_DIR)/usr/share/splash
	$(INSTALL) -m 0644 $(SPLASH_PKGDIR)/$(SPLASH_ART)first-start*.bin $(TARGET_DIR)/usr/share/splash/
	$(INSTALL) -D -m 0644 $(SPLASH_PKGDIR)/$(SPLASH_FRAMES_LIGHT) $(TARGET_DIR)/usr/share/splash/frames-light.bin
	$(INSTALL) -m 0644 $(SPLASH_PKGDIR)/glyphs.bin $(TARGET_DIR)/usr/share/splash/
endef
endif

define SPLASH_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall -Wextra \
		-o $(@D)/splash $(@D)/$(SPLASH_SOURCE_C) $(SPLASH_LIBS)
endef

# frames.bin (the Pixel's) and frames-brick.bin are ZyperOS's boot animation,
# encoded for each panel on the Mac by scripts/make-splash-frames.py; kept
# here so the build never decodes video. first-start.bin too (its
# --first-start), from ZyperOS's res/boot/first-start. And cardcheck.sh,
# which each device's datapart sources around the card's check, so the boot
# screen can show how far it is.
define SPLASH_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/splash $(TARGET_DIR)/usr/bin/splash
	$(INSTALL) -D -m 0644 $(SPLASH_PKGDIR)/$(SPLASH_FRAMES) $(TARGET_DIR)/usr/share/splash/frames.bin
	$(SPLASH_INSTALL_FIRST_START)
	$(INSTALL) -d $(TARGET_DIR)/usr/share/splash/slow
	$(INSTALL) -m 0644 $(SPLASH_PKGDIR)/slow/$(SPLASH_SLOW)/*.bin $(TARGET_DIR)/usr/share/splash/slow/
	$(INSTALL) -m 0644 $(SPLASH_PKGDIR)/cardcheck.sh $(TARGET_DIR)/usr/share/splash/cardcheck.sh
endef

# Both devices' inittabs start it through this, as their first line
define SPLASH_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(SPLASH_PKGDIR)/splash.init $(TARGET_DIR)/etc/init.d/splash
endef

$(eval $(generic-package))

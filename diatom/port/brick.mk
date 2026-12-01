# Diatom's TrimUI Brick port (port/brick.c), read by the Makefile for
# PORT=brick (the TrimUI Smart Pro runs it too: ZyperOS's
# src/device/smartpro_build.c). Built inside plastron's Buildroot, as the Pixel
# 2's is: it sets CC and puts a pkg-config on PATH that answers for the
# device system's own SDL2. The display is fbdev and the sound the codec's
# controls, which need no library.
PKG_CONFIG ?= pkg-config
# The level bar, ZyperOS's own drawing of it (port/osdbar.c), and the theme
# file the launcher writes for it to read (port/themefile.c), as on the Pixel 2;
# the Screen Colors' table math, which port/panelgamma_sunxi.h puts on the
# display (port/panelgamma.c); the FPS readout's drawing (port/hud.c), which
# the GPU path's shared drawing links. The GPU path draws with the
# PowerVR's EGL and GLES, whose headers and pkg-config files plastron's
# pvr-ge8300 package puts in the sysroot.
BRICK_PKGS := sdl2 egl glesv2
SRC += port/osdbar.c port/themefile.c port/panelgamma.c port/hud.c
CFLAGS  += $(shell $(PKG_CONFIG) --cflags $(BRICK_PKGS))
LDFLAGS += $(shell $(PKG_CONFIG) --libs $(BRICK_PKGS)) -lm -ldl -lpthread

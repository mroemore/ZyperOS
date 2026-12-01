# Diatom's GKD Pixel 2 port (port/pixel2.c), read by the Makefile for
# PORT=pixel2, and by port/r36s.mk: the R36S's port is the Pixel 2's with its
# keys (port/r36s.c). Built inside plastron's Buildroot, which sets CC and puts a
# pkg-config on PATH that answers for the device system's own
# libraries: its SDL2 (audio and the clock), and Mesa's EGL, GLES and GBM
# with libdrm for the display.
PKG_CONFIG ?= pkg-config
PIXEL2_PKGS := sdl2 egl glesv2 gbm libdrm
# The level bar, ZyperOS's own drawing of it (port/osdbar.c), and the theme
# file the launcher writes for it to read (port/themefile.c); the rumble
# motor, through the joypad's force feedback (port/rumble_evdev.c); the
# display's gamma table, emptied (port/panelgamma.c); the FPS readout,
# ZyperOS's own drawing of it too (port/hud.c)
SRC += port/osdbar.c port/themefile.c port/rumble_evdev.c port/panelgamma.c port/hud.c
CFLAGS  += $(shell $(PKG_CONFIG) --cflags $(PIXEL2_PKGS))
LDFLAGS += $(shell $(PKG_CONFIG) --libs $(PIXEL2_PKGS)) -lm -ldl -lpthread

# Diatom's desktop port (port/desktop.c), the development target: SDL2 on
# the computer. Read by the Makefile for PORT=desktop.
# sdl2-config ships with SDL2 itself; pkg-config is a separate install and is
# not always present. Prefer the one that comes with the dependency.
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs   2>/dev/null || pkg-config --libs   sdl2 2>/dev/null)
ifeq ($(strip $(SDL_LIBS)),)
  $(error SDL2 not found: install it, or put sdl2-config/pkg-config on PATH)
endif
CFLAGS  += $(SDL_CFLAGS)
LDFLAGS += $(SDL_LIBS)
# NES player 2's share at the path in DIATOM_P2_SHARE when it is set, so a
# test (test/player2.py) never meets a real one. Here only: a device build
# writes /tmp/zyperos-p2, where p2d looks, whatever its environment says.
CFLAGS  += -DDIATOM_P2_SHARE_ENV
# dlopen lives in libc on macOS and on modern glibc; -ldl is harmless where
# it exists and absent where it does not. libm is separate on Linux, and
# macOS links it anyway: the resampler's cos() failed to link in a Linux
# build on 2026-10-01 without it.
ifeq ($(shell uname -s),Linux)
  LDFLAGS += -ldl -lpthread -lm
  # The test clock's spend (port/desktop.c, DIATOM_TEST_CLOCK), which the
  # stub core finds by name, and that alone: every symbol exported would
  # let the program's names stand in for a core's own. A Mac's program
  # exports its names anyway, and a core's two-level namespace keeps them
  # apart.
  LDFLAGS += -Wl,--dynamic-list=port/desktop.dynlist
endif

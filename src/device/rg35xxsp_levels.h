/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_LEVELS_H
#define ZYPEROS_RG35XXSP_LEVELS_H

/* The Anbernic RG35XX SP's backlight rungs and its dim floor. Its
 * pwm-backlight is 0..2499 (plastron/buildroot/board/rg35xxsp/dts's
 * brightness-levels, interpolated to that top), so the twelve rungs are the
 * Pixel 2's geometric ladder (src/device/pixel2_levels.h) scaled to it: the
 * same ratios, the panel's top at 2499 and the floor at 88 (3.5% of it),
 * where this PWM's light is still plainly on.
 *
 * PANELGAMMA_FLOOR (17) is a rung of the Pixel 2's 0..255 backlight; used as
 * this device's dim floor it would be 0.7% of the panel, a black screen.
 * Read by src/device/rg35xxsp.c, Diatom's port for it
 * (diatom/port/rg35xxsp.c, which takes RK_BRIGHT_LADDER from here) and
 * tools/devices-check.c. No SDL. */

#define RG35XXSP_BRIGHT_LADDER { 88, 127, 167, 225, 304, 412, 559, 755, 1010, 1372, 1853, 2499 }
#define RG35XXSP_BRIGHT_FLOOR 88
#define RG35XXSP_BRIGHT_TOP   2499

#endif

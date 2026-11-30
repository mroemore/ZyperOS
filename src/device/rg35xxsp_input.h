/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_INPUT_H
#define ZYPEROS_RG35XXSP_INPUT_H

/* The Anbernic RG35XX SP's controls as the unit sends them
 * (plastron/buildroot/board/rg35xxsp/dts, the 17 children of its
 * rocknix-singleadc-joypad, copied from the unit's own decompiled tree):
 *
 * - the d-pad as BTN_DPAD_*, not KEY_*;
 * - the cap printed A on BTN_EAST and the one printed B on BTN_SOUTH. The
 *   unit's joypad labels the A cap's pad "GPIO BTN-A" and gives it BTN_B
 *   (BTN_EAST), and the B cap's "GPIO BTN-B" and BTN_A (BTN_SOUTH); the
 *   2024 tree the unit inherits says the same ("Action-Pad A" on PA0,
 *   BTN_EAST, and "Action-Pad B" on PA1, BTN_SOUTH). The code is what the
 *   launcher sees, so BTN_EAST is A here, as on the R36S
 *   (src/device/r36s_input.h);
 * - the cap printed X on BTN_WEST and the one printed Y on BTN_NORTH, which
 *   is the labels' order the other way round. The tree gives "GPIO BTN-X"
 *   ("Action-Pad X", PA3) BTN_NORTH (0x133) and "GPIO BTN-Y" ("Action Pad
 *   Y", PA2) BTN_WEST (0x134), but the cap printed X is the pad that sends
 *   0x134 and the one printed Y the 0x133 pad: following the labels, the
 *   tutorial's X lesson answered a press of the cap printed X as Y. The cap
 *   decides, as it does for A and B, so BTN_WEST is X here and BTN_NORTH is
 *   Y. The two rows are the codes this unit sends from under its caps; a
 *   unit whose X and Y caps sit on the labelled pads would take them the
 *   other way, and tools/inmodel-check.c holds these to the caps it was
 *   written on;
 * - L1, L2, R1 and R2 as BTN_TL, BTN_TL2, BTN_TR and BTN_TR2, plain keys:
 *   the SP has no battery lights for L2 and R2 to ask for;
 * - SELECT, START and MENU as BTN_SELECT, BTN_START and BTN_MODE (the
 *   tree's "GPIO BTN_F");
 * - the volume keys on their own gpio-keys device as KEY_VOLUMEUP and
 *   KEY_VOLUMEDOWN, two keys rather than a rocker axis, and POWER on the
 *   AXP717's axp20x-pek as KEY_POWER.
 *
 * The joypad also declares BTN_THUMBL and BTN_THUMBR (PE8 and PE9), but the
 * SP has no sticks and no caps for them: nothing is mapped there, and the
 * profile lists no L3 or R3. It has no stick of any kind and no ADC keyboard
 * (the joypad's amux-count is 0).
 *
 * Its profile and Diatom's RG35XX SP port read this table. */
#include "devinput.h"
#include "evcode.h"

static const dev_code RG35XXSP_KEYS[] = {
	{ EVC_BTN_DPAD_UP,    IN_UP },     { EVC_BTN_DPAD_DOWN,  IN_DOWN },
	{ EVC_BTN_DPAD_LEFT,  IN_LEFT },   { EVC_BTN_DPAD_RIGHT, IN_RIGHT },
	{ EVC_BTN_EAST,       IN_ACCEPT }, { EVC_BTN_SOUTH,      IN_BACK },
	{ EVC_BTN_WEST,       IN_X },      { EVC_BTN_NORTH,      IN_Y },
	{ EVC_BTN_TL,         IN_L1 },     { EVC_BTN_TR,         IN_R1 },
	{ EVC_BTN_TL2,        IN_L2 },     { EVC_BTN_TR2,        IN_R2 },
	{ EVC_BTN_SELECT,     IN_SELECT }, { EVC_BTN_START,      IN_START },
	{ EVC_BTN_MODE,       IN_MENU },
	{ EVC_KEY_VOLUMEUP,   IN_VOLUP },  { EVC_KEY_VOLUMEDOWN, IN_VOLDN },
	{ EVC_KEY_POWER,      IN_POWER },
};

#define RG35XXSP_INPUT { DEV_KEYS(RG35XXSP_KEYS), { DEV_NO_STICK, DEV_NO_STICK } }

#endif

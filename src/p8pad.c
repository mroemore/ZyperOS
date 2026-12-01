/* SPDX-License-Identifier: GPL-3.0-only */
/* Your PICO-8's buttons as SDL's mapping line: see p8pad.h. */
#include "p8pad.h"

#include <stdio.h>
#include <string.h>

/* Each of the handheld's buttons (RM_*) as SDL numbers it on its pad: the
 * order of the joypad's key codes, BTN_SOUTH (A) first, SELECT before
 * START; the d-pad's four after them, from where the pad says (its
 * dev_sdl_pad's dpad: b10 on the Pixel 2, b13 on the Brick) */
static const int SDL_BUTTON[RM_BUTTONS] = {
	[RM_A] = 0, [RM_B] = 1, [RM_X] = 2, [RM_Y] = 3, [RM_L1] = 4, [RM_R1] = 5,
	[RM_L2] = 6, [RM_R2] = 7, [RM_START] = 9, [RM_SELECT] = 8,
};

/* SDL's buttons, in the order the line names them, each with the target
 * (RT_*) that is on it and, for the d-pad's, the pad's own button, from its
 * up's */
static const struct { const char *name; int target, own; } OUT[] = {
	{ "a", RT_B, -1 },            { "b", RT_A, -1 },
	{ "x", RT_X, -1 },            { "y", RT_Y, -1 },
	{ "back", RT_SELECT, -1 },    { "start", RT_START, -1 },
	{ "leftshoulder", RT_L1, -1 }, { "rightshoulder", RT_R1, -1 },
	{ "dpup", RT_UP, 0 },         { "dpdown", RT_DOWN, 1 },
	{ "dpleft", RT_LEFT, 2 },     { "dpright", RT_RIGHT, 3 },
	{ "lefttrigger", RT_L2, -1 }, { "righttrigger", RT_R2, -1 },
};

/* The body for `t` after `guid` and `name`, its d-pad from SDL's button
 * `dpad`, then `tail`: SDL's own fields */
static bool line(const rm_table *t, const char *guid, const char *name, int dpad, const char *tail,
                 char *out, size_t n)
{
	size_t at, i;
	int b;

	if (!n) return false;
	at = (size_t)snprintf(out, n, "%s,%s,", guid, name);
	for (i = 0; i < sizeof OUT / sizeof OUT[0] && at < n; i++) {
		if (OUT[i].own >= 0)
			at += (size_t)snprintf(out + at, n - at, "%s:b%d,", OUT[i].name, dpad + OUT[i].own);
		for (b = 0; b < RM_BUTTONS && at < n; b++)
			if (t->b[b].to == OUT[i].target)
				at += (size_t)snprintf(out + at, n - at, "%s:b%d,", OUT[i].name, SDL_BUTTON[b]);
	}
	if (at < n) at += (size_t)snprintf(out + at, n - at, "%s", tail);
	if (at >= n) {
		out[0] = '\0';
		return false;
	}
	return true;
}

bool p8_pad_line(const rm_table *t, const dev_sdl_pad *pad, char *out, size_t n)
{
	char tail[48];

	if (n) out[0] = '\0';
	if (!pad || !pad->guid || !pad->name || !pad->crc) return false;
	/* SDL's own fields for the joypad: its name's checksum, and the system */
	snprintf(tail, sizeof tail, "crc:%s,platform:Linux,", pad->crc);
	return line(t, pad->guid, pad->name, pad->dpad, tail, out, n);
}

bool p8_vpad_line(const rm_table *t, char *out, size_t n)
{
	/* portkeys's pad: no checksum, which SDL matches with any (P8_VPAD_GUID),
	 * its d-pad from b10 as the Pixel 2's joypad's (tools/pkvpad.c) */
	return line(t, P8_VPAD_GUID, P8_VPAD_NAME, 10, "platform:Linux,", out, n);
}

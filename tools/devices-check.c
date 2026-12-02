/* SPDX-License-Identifier: GPL-3.0-only */
/* The device profiles (src/device/profile.h): every profile filled in, every
 * control it has printed with something, no control twice, and today's
 * answers for the GKD Pixel 2, the TrimUI Brick, the R36S and the host's `desktop`,
 * which the launcher's pixels depend on (docs/building.md,
 * Devices). The chip's temperature
 * from the zones a profile names, on a sysfs made in a scratch folder. Then
 * the choice of a profile by its id, as --device makes it on the host. Built
 * with all three profiles, as the host build is. No SDL. */
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../src/canvas.h"
#include "../src/device/profile.h"
#include "../src/device/evcode.h"
#include "../src/device/rg35xxsp_levels.h"
#include "../src/device/rg35xxsp_gpu.h"
#include "../src/device/rg35xxsp_usb.h"
#include "../src/sidelights.h"
#include "../src/ds/button.h"
#include "../src/thermal.h"
#include "device/build.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static bool near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

static bool zones_are(const char *const *z, const char *a, const char *b);

/* Whether the canvas is made for a panel of this shape as it is: CANVAS_H
 * times the aspect inside CANVAS_W_MIN..CANVAS_W_MAX (src/canvas.h), from a
 * 1:1 panel to a 2:1 one, 4:3, 16:9 and 3:2 among them */
static bool canvas_takes(int aw, int ah)
{
	return aw > 0 && ah > 0 && (long)CANVAS_H * aw >= (long)CANVAS_W_MIN * ah &&
	       (long)CANVAS_H * aw <= (long)CANVAS_W_MAX * ah;
}

static void whole(const device_profile *p)
{
	char what[128];
	int i, j;

	snprintf(what, sizeof what, "%s: named, its folders and its controls", p->id ? p->id : "?");
	ck(p->id && *p->id && p->name && *p->name && p->userdata && *p->userdata &&
	   p->boot_label && *p->boot_label && p->buttons && p->n_buttons > 0, what);
	snprintf(what, sizeof what, "%s: About thanks who made its kernel, and for which handheld", p->id);
	ck(p->kernel.by && *p->kernel.by && p->kernel.of && *p->kernel.of &&
	   strlen(p->kernel.of) < 24, what);
	/* The model as another handheld names it (the Link Cable's names):
	 * within src/link.h's LINK_MODEL_MAX (14) and printable, or the link
	 * names it ZyperOS */
	snprintf(what, sizeof what, "%s: a short name for the other handheld, 14 bytes at most", p->id);
	ck(p->short_name && *p->short_name && strlen(p->short_name) <= 14 && !strchr(p->short_name, '\t'), what);
	/* The canvas follows the panel's shape (src/canvas.h), so a shape is
	 * right when the canvas is made for it as it is, not held to its
	 * narrowest or widest */
	snprintf(what, sizeof what, "%s: a screen of a shape the canvas is made for (1:1 to 2:1)", p->id);
	ck(canvas_takes(p->screen.aspect_w, p->screen.aspect_h), what);
	snprintf(what, sizeof what, "%s: the panel's own pixels are its aspect", p->id);
	ck((p->screen.turn % 180 ? p->screen.panel_h * p->screen.aspect_h == p->screen.panel_w * p->screen.aspect_w
	                         : p->screen.panel_w * p->screen.aspect_h == p->screen.panel_h * p->screen.aspect_w),
	   what);
	snprintf(what, sizeof what, "%s: a panel and a turn of 0, 90, 180 or 270", p->id);
	ck(p->screen.panel_w > 0 && p->screen.panel_h > 0 && p->screen.turn % 90 == 0 &&
	   p->screen.turn >= 0 && p->screen.turn < 360, what);
	snprintf(what, sizeof what, "%s: the glass's size in millimetres", p->id);
	ck(p->screen.active_w_mm > 0 && p->screen.active_h_mm > 0, what);
	for (i = 0; i < p->n_buttons; i++) {
		const dev_button *b = &p->buttons[i];

		snprintf(what, sizeof what, "%s: button %d printed with something", p->id, i);
		ck(b->label && *b->label, what);
		snprintf(what, sizeof what, "%s: button %d a launcher button", p->id, i);
		ck(b->id >= 0 && b->id < IN_COUNT, what);
		for (j = i + 1; j < p->n_buttons; j++) {
			snprintf(what, sizeof what, "%s: button %d not listed twice", p->id, b->id);
			ck(p->buttons[j].id != b->id, what);
		}
	}
}

static bool label_is(const device_profile *p, in_button b, const char *label)
{
	const dev_button *k = dev_button_of(p, b);

	return k && !strcmp(k->label, label);
}

static void pixel2(void)
{
	const device_profile *p = &device_profile_pixel2;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "pixel2") && !strcmp(p->userdata, "pixel2") &&
	   !strcmp(p->boot_label, "PX2BOOT"), "pixel2: its id, folder and boot label");
	ck(p->screen.panel_w == 480 && p->screen.panel_h == 640 && p->screen.turn == 270,
	   "pixel2: a 480x640 panel, turned a quarter (pixel2.c's -90)");
	ck(near(p->screen.active_w_mm, 48.8f) && near(p->screen.active_h_mm, 36.6f),
	   "pixel2: 48.8 x 36.6 mm of glass");
	ck(p->screen.still, "pixel2: a still of the panel can be saved");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release &&
	   p->chords.lr2_taps && p->chords.home_chord && p->chords.battery_chord,
	   "pixel2: brightness on MENU+VOL, MENU on release, L2/R2 taps, Home, battery");
	ck(p->model == &td_model_pixel2 && !p->model_borrowed && !p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   p->speaker_mono && p->player2 && p->link_wifi && p->link_cable && p->usb_shared_port &&
	   p->wifi == DEV_WIFI_ADAPTER,
	   "pixel2: its own model, no Bluetooth, GPU shaders and frames, one speaker, Player 2, the Link Cable on "
	   "Wi-Fi and the USB cable, a shared port, adapter Wi-Fi");
	ck(!strcmp(p->short_name, "Pixel 2"), "pixel2: a Pixel 2 to the other handheld (\"Pixel 2 7F2A\")");
	ck(menu && !strcmp(menu->label, "MENU") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_DOTS,
	   "pixel2: MENU is the round key with three dots");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN),
	   "pixel2: no brightness keys of its own");
	ck(label_is(p, IN_ACCEPT, "A") && label_is(p, IN_VOLUP, "VOL+") && label_is(p, IN_L2, "L2"),
	   "pixel2: A, VOL+ and L2 as printed");
	ck(p->batt_empty_mv == 3450,
	   "pixel2: its battery empty under 3.45 V under load, 50 mV over its 3.40 V design minimum (src/battempty.h)");
	ck(p->side_lights == LIGHTS_ALL, "pixel2: its four side lights show every part of Side Lights");
}

static void brick(void)
{
	const device_profile *p = &device_profile_brick;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "brick") && !strcmp(p->userdata, "brick") &&
	   !strcmp(p->boot_label, "BRICKBOOT"), "brick: its id, folder and boot label");
	ck(p->screen.panel_w == 1024 && p->screen.panel_h == 768 && p->screen.turn == 0,
	   "brick: a 1024x768 panel, not turned");
	ck(near(p->screen.active_w_mm, 65.0f) && near(p->screen.active_h_mm, 48.8f),
	   "brick: 65.0 x 48.8 mm of glass");
	ck(p->chords.bright == DEV_BRIGHT_KEYS && !p->chords.menu_on_release &&
	   p->chords.lr2_taps && p->chords.home_chord && p->chords.battery_chord,
	   "brick: brightness on its own keys, Home, and L2+R2 the battery on its LEDs (plastron's gauge)");
	ck(p->model == &td_model_brick && !p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && p->player2 && p->link_wifi && !p->link_cable && !p->usb_shared_port &&
	   p->wifi == DEV_WIFI_BUILTIN,
	   "brick: its own model, Bluetooth, GPU shaders and frames (from 1.1.0), two speakers, Player 2 and "
	   "the Link Cable over Wi-Fi (1.1.1), not on the USB cable, built-in Wi-Fi");
	ck(!strcmp(p->short_name, "Brick"), "brick: a Brick to the other handheld (\"Brick 0C11\")");
	ck(p->screen_colors, "brick: Screen Colors, on its display's own gamma table");
	ck(p->mute_switch, "brick: its side mute switch");
	ck(p->side_lights == LIGHTS_ALL, "brick: its LEDs, as four lights, show every part of Side Lights");
	{
		/* Its core options: some, and the Pixel 2's rumble, as its motor
		 * runs (src/device/brick_coreopts.c): both N64 cores' Rumble Pak
		 * and PrBoom's rumble */
		const dev_default *d = p->coreopts;
		bool any = false;
		int rumble = 0;

		for (; d && d->key; d++) {
			any = true;
			if ((strstr(d->key, "pak1") && !strcmp(d->value, "rumble")) ||
			    (strstr(d->key, "prboom-rumble") && !strcmp(d->value, "enabled")))
				rumble++;
		}
		ck(any && rumble == 3, "brick: its own core options, the N64's Rumble Pak and Doom's rumble in them");
	}
	ck(p->rumble, "brick: a motor games run (PH3, felt by two testers)");
	ck(menu && !strcmp(menu->label, "MENU") && menu->icon == DEV_ICON_NONE,
	   "brick: MENU is the word (no vendor mark as an icon)");
	ck(label_is(p, IN_BRIGHTDN, "F1") && label_is(p, IN_BRIGHTUP, "F2"),
	   "brick: F1 and F2 are the brightness keys");
	ck(p->batt_empty_mv == 3400,
	   "brick: its battery empty under 3.40 V under load, a careful guess until its cutoff is measured");
}

/* The Smart Pro: the Brick's board with a 16:9 panel, brightness on
 * MENU+VOL, its own drawing */
static void smartpro(void)
{
	const device_profile *p = &device_profile_smartpro;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "smartpro") && !strcmp(p->userdata, "smartpro") &&
	   !strcmp(p->boot_label, "SMARTBOOT") && strlen(p->boot_label) <= 11,
	   "smartpro: its id, folder and boot label (a FAT label, 11 at most)");
	ck(p->screen.panel_w == 720 && p->screen.panel_h == 1280 && p->screen.turn % 180 == 90 &&
	   p->screen.aspect_w == 16 && p->screen.aspect_h == 9,
	   "smartpro: a 720x1280 panel, turned a quarter, 16:9");
	ck(near(p->screen.active_w_mm, 109.8f) && near(p->screen.active_h_mm, 61.8f),
	   "smartpro: 109.8 x 61.8 mm of glass");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release &&
	   !p->chords.lr2_taps && !p->chords.home_chord && !p->chords.battery_chord,
	   "smartpro: brightness on MENU+VOL, MENU on release, no taps, Home or battery lights");
	ck(p->model == &td_model_smartpro && !p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && !p->player2 && !p->usb_shared_port && p->wifi == DEV_WIFI_BUILTIN,
	   "smartpro: its own drawing, the Brick's board's answers, the GPU path as the Brick's");
	ck(!p->mute_switch, "smartpro: no mute switch (the Brick's side switch is not on it)");
	ck(dev_button_of(p, IN_SELECT)->icon == DEV_ICON_SQUARE && dev_button_of(p, IN_START)->icon == DEV_ICON_PLAY,
	   "smartpro: SELECT's square and START's triangle, as printed");
	ck(p->coreopts == device_profile_brick.coreopts && p->screen_colors && !p->rumble,
	   "smartpro: the Brick's core options and Screen Colors, its motor not run yet");
	ck(menu && !strcmp(menu->label, "MENU") && menu->icon == DEV_ICON_NONE,
	   "smartpro: MENU is the word (no vendor mark as an icon)");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN),
	   "smartpro: no brightness keys of its own");
	ck(label_is(p, IN_ACCEPT, "A") && label_is(p, IN_VOLDN, "VOL-") && label_is(p, IN_R2, "R2") &&
	   label_is(p, IN_SELECT, "SELECT") && label_is(p, IN_START, "START"),
	   "smartpro: A, VOL-, R2, SELECT and START as printed");
	ck(p->side_lights == 0, "smartpro: no lights the gauge drives, no Side Lights");
}

/* The R36S: a start for volunteers (docs/devices/r36s.md), its facts from
 * ROCKNIX's device tree and photos of a real one */
static void r36s(void)
{
	const device_profile *p = &device_profile_r36s;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "r36s") && !strcmp(p->userdata, "r36s") && !strcmp(p->boot_label, "R36SBOOT"),
	   "r36s: its id, folder and boot label");
	ck(p->screen.panel_w == 640 && p->screen.panel_h == 480 && p->screen.turn == 0,
	   "r36s: a 640x480 panel, not turned");
	ck(near(p->screen.active_w_mm, 70.0f) && near(p->screen.active_h_mm, 52.5f), "r36s: 3.5 in of glass at 4:3");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release && !p->chords.lr2_taps &&
	   p->chords.home_chord && !p->chords.battery_chord,
	   "r36s: brightness on FN+VOL, FN on release, Home, one light that cannot flash four levels so L2/R2 plain keys");
	ck(p->side_lights == ((1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER)),
	   "r36s: its one light, red or green, shows the charging, the low battery, files and covers and the "
	   "sparkle; not Battery Level's four steps or the volume's eight");
	ck(menu && !strcmp(menu->label, "FN") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_NONE,
	   "r36s: MENU is the round key printed FN");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN), "r36s: no brightness keys of its own");
	ck(p->model == &td_model_r36s && !p->model_borrowed && !p->bluetooth && !p->rumble && p->speaker_mono &&
	   !p->player2 && p->wifi == DEV_WIFI_ADAPTER, "r36s: its own model, no Bluetooth, no motor, one speaker, "
	   "no Player 2, Wi-Fi only on an adapter");
	{
		bool rumble = false, any = false;
		int i;

		for (i = 0; p->coreopts && p->coreopts[i].key; i++) {
			any = true;
			if (strstr(p->coreopts[i].key, "pak1") || strstr(p->coreopts[i].key, "rumble")) rumble = true;
		}
		ck(any && !rumble, "r36s: the Pixel 2's core options (the same chip and GPU), no rumble in them");
	}
	ck(p->batt_empty_mv == 0, "r36s: no voltage rule until its cutoff is measured");
	ck(!strcmp(dev_menu_word(p), "FN") && !strcmp(dev_menu_word(&device_profile_pixel2), "MENU") &&
	   !strcmp(dev_menu_word(&device_profile_brick), "MENU") && !strcmp(dev_menu_word(NULL), "MENU"),
	   "the MENU key's word: FN on the R36S, MENU on the others and with no profile");
}

static void rg35xxsp(void)
{
	const device_profile *p = &device_profile_rg35xxsp;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "rg35xxsp") && !strcmp(p->name, "Anbernic RG35XX SP") &&
	   !strcmp(p->userdata, "rg35xxsp") && !strcmp(p->boot_label, "RG35XXSP"),
	   "rg35xxsp: its id, its name, its folder and boot label");
	ck(p->screen.panel_w == 640 && p->screen.panel_h == 480 && p->screen.turn == 0 &&
	   p->screen.aspect_w == 4 && p->screen.aspect_h == 3,
	   "rg35xxsp: a 640x480 4:3 panel, not turned");
	ck(near(p->screen.active_w_mm, 71.1f) && near(p->screen.active_h_mm, 53.3f),
	   "rg35xxsp: 71.1 x 53.3 mm of glass");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && !p->chords.menu_on_release &&
	   !p->chords.lr2_taps && p->chords.home_chord && !p->chords.battery_chord &&
	   !p->chords.stick_dpad,
	   "rg35xxsp: brightness on MENU+VOL, MENU on press, Home, no taps or battery lights, no stick");
	ck(p->model == NULL && !p->model_borrowed && !p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   p->speaker_mono && !p->rumble && !p->player2 && !p->usb_shared_port && p->wifi == DEV_WIFI_BUILTIN,
	   "rg35xxsp: no model yet, no Bluetooth, GPU shaders and frames, one speaker, no motor until the "
	   "joypad driver is in, no Player 2, a port of its own and built-in Wi-Fi");
	ck(!p->mute_switch && p->screen_colors && p->batt_empty_mv == 0,
	   "rg35xxsp: no mute switch, Screen Colors on the sunxi table, and no empty voltage until its cutoff "
	   "is measured");
	ck(menu && !strcmp(menu->label, "MENU") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_NONE,
	   "rg35xxsp: MENU is the word on a round key");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN) &&
	   !dev_button_of(p, IN_L3) && !dev_button_of(p, IN_R3),
	   "rg35xxsp: no brightness keys and no stick, so no L3 or R3");
	ck(label_is(p, IN_ACCEPT, "A") && label_is(p, IN_BACK, "B") && label_is(p, IN_X, "X") &&
	   label_is(p, IN_Y, "Y") && label_is(p, IN_VOLDN, "VOL-"),
	   "rg35xxsp: A, B, X, Y and VOL- as printed");
	/* Its table: the A cap sends BTN_EAST (the unit's label/code swap) and
	 * the B cap BTN_SOUTH, as on the R36S; the caps printed X and Y send
	 * BTN_NORTH and BTN_WEST, the Linux positions, as on the R36S too -
	 * the board's tree labels those two pads the other way round, and its
	 * linux,code values follow the caps (board/rg35xxsp/dts says why); no
	 * stick and no L3 */
	ck(dev_button_of_code(&p->input, EVC_BTN_EAST) == IN_ACCEPT &&
	   dev_button_of_code(&p->input, EVC_BTN_SOUTH) == IN_BACK &&
	   dev_button_of_code(&p->input, EVC_BTN_NORTH) == IN_X &&
	   dev_button_of_code(&p->input, EVC_BTN_WEST) == IN_Y,
	   "rg35xxsp: A on BTN_EAST, B on BTN_SOUTH, X on BTN_NORTH and Y on BTN_WEST");
	ck(dev_button_of_code(&p->input, EVC_BTN_MODE) == IN_MENU &&
	   dev_button_of_code(&p->input, EVC_KEY_VOLUMEUP) == IN_VOLUP &&
	   dev_button_of_code(&p->input, EVC_KEY_VOLUMEDOWN) == IN_VOLDN &&
	   dev_button_of_code(&p->input, EVC_KEY_POWER) == IN_POWER,
	   "rg35xxsp: MENU on BTN_MODE, the volume keys and POWER");
	ck(dev_button_of_code(&p->input, EVC_BTN_THUMBL) == IN_NONE &&
	   dev_button_of_code(&p->input, EVC_BTN_THUMBR) == IN_NONE &&
	   !p->input.stick[DEV_STICK_L].present && !p->input.stick[DEV_STICK_R].present,
	   "rg35xxsp: the pad's BTN_THUMBL and BTN_THUMBR unmapped, no stick");
	{
		const dev_default *d = p->coreopts;
		bool any = false;
		int rumble = 0;

		for (; d && d->key; d++) {
			any = true;
			if (strstr(d->key, "pak1") || strstr(d->key, "rumble")) rumble++;
		}
		ck(any && rumble == 0,
		   "rg35xxsp: the Pixel 2's core options, and none of its rumble options while no pad is there");
	}
	ck(zones_are(p->thermal_zones, "cpu-thermal", "gpu-thermal"),
	   "rg35xxsp: its chip's zones, its device tree's cpu-thermal and gpu-thermal");
	{
		/* Its backlight: twelve rising rungs to 2499, and a dim on the
		 * lowest (88, 3.5%), not PANELGAMMA_FLOOR's 17 (0.7%, black) */
		static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
		int i, n = (int)(sizeof ladder / sizeof ladder[0]);
		bool rising = true;

		for (i = 1; i < n; i++)
			if (ladder[i] <= ladder[i - 1]) rising = false;
		ck(n == 12 && rising && ladder[0] == RG35XXSP_BRIGHT_FLOOR && ladder[n - 1] == RG35XXSP_BRIGHT_TOP &&
		   RG35XXSP_BRIGHT_FLOOR * 100 >= RG35XXSP_BRIGHT_TOP * 2,
		   "rg35xxsp: twelve rising rungs 88..2499, and a dim on the floor (3.5% of 2499), not near zero");
		/* The default is 8% of the panel, on the rung nearest it, and at
		 * most the design's 10% ceiling: 225 (rung 3), not the Pixel 2's
		 * middle rung 5 (412, 16.5%) */
		{
			int want8 = RG35XXSP_BRIGHT_TOP * 8 / 100, best = 0;

			for (i = 1; i < n; i++)
				if (abs(ladder[i] - want8) < abs(ladder[best] - want8)) best = i;
			ck(RG35XXSP_BRIGHT_DEFAULT >= 0 && RG35XXSP_BRIGHT_DEFAULT < n &&
			   RG35XXSP_BRIGHT_DEFAULT == best &&
			   ladder[RG35XXSP_BRIGHT_DEFAULT] * 100 <= RG35XXSP_BRIGHT_TOP * 10,
			   "rg35xxsp: default brightness rung 3 (225, 9.0%), the rung nearest 8% and under 10%");
		}
	}
	{
		/* Its GPU: the H700's gpu@1800000 and the six OPPs plastron's 0007
		 * patch gives it, 420..648 MHz, and Diatom's levels on two of
		 * them: Light the lowest, Medium the second, Fast Forward's
		 * floor the top (src/device/rg35xxsp_gpu.h). */
		static const int opps[] = RG35XXSP_GPU_OPPS;
		int i, n = (int)(sizeof opps / sizeof opps[0]);
		bool rising = true;

		for (i = 1; i < n; i++)
			if (opps[i] <= opps[i - 1]) rising = false;
		ck(!strcmp(RG35XXSP_GPU_NODE, "1800000.gpu") && n == RG35XXSP_GPU_OPP_N &&
		   n == 6 && rising && opps[0] == 420000000 && opps[n - 1] == 648000000,
		   "rg35xxsp: the H700's GPU devfreq gpu@1800000, six rising OPPs 420..648 MHz");
		ck(RG35XXSP_GPU_LIGHT == opps[0] && RG35XXSP_GPU_MEDIUM == opps[1] &&
		   RG35XXSP_GPU_TOP == opps[n - 1],
		   "rg35xxsp: Diatom's light and medium on its two lowest steps, the floor on its top");
	}
	ck(rg35xxsp_cable_attached(1, 1) && !rg35xxsp_cable_attached(0, 1) &&
	   !rg35xxsp_cable_attached(1, 0) && !rg35xxsp_cable_attached(-1, 1) &&
	   !rg35xxsp_cable_attached(1, -1),
	   "rg35xxsp: a cable is usb0's carrier and the AXP717's VBUS; a charger or no cable is no link");
}

static void desktop(void)
{
	const device_profile *p = &device_profile_desktop, *b = &device_profile_brick;

	ck(!strcmp(p->id, "desktop") && !strcmp(p->userdata, "brick"),
	   "desktop: its id, and the Brick's folder the host has always used");
	{
		/* The Brick's chords but its LEDs': a host has no gauge, so its
		 * L2 and R2 stay plain keys and MENU has no Side Lights */
		dev_chords c = b->chords;

		c.lr2_taps = false;
		c.battery_chord = false;
		ck(!memcmp(&p->chords, &c, sizeof p->chords) && !p->chords.lr2_taps && !p->chords.battery_chord,
		   "desktop: the Brick's chords, but for the battery on its LEDs");
	}
	ck(p->model == &td_model_pixel2 && p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && !p->player2 && !p->usb_shared_port && p->wifi == DEV_WIFI_BUILTIN,
	   "desktop: today's host answers (the Pixel 2's art, borrowed, shaders and GPU frames, the Brick's rest)");
	ck(p->batt_empty_mv == 0, "desktop: no empty voltage, the host's test level alone");
}

/* The constant questions the launcher asks the platform, answered from the
 * profile in force */
static void answers(void)
{
	char what[96];
	const device_profile *at;
	int i;

	/* every linked one: each handheld in config/handhelds, and the host */
	for (i = 0; (at = plat_profile_at(i)); i++) {
		const device_profile *p;

		ck(plat_profile_select(at->id), "a profile to answer from");
		p = plat_profile();
		snprintf(what, sizeof what, "%s: the platform answers from its profile", at->id);
		ck(plat_has_bluetooth() == p->bluetooth && plat_gpu_shaders() == p->gpu_shaders &&
		   plat_gpu_frames() == p->gpu_frames &&
		   plat_speaker_mono() == p->speaker_mono && plat_boost_vol_cells() == p->boost_vol_cells &&
		   plat_player2() == p->player2 &&
		   plat_link_wifi() == p->link_wifi && plat_link_cable() == p->link_cable &&
		   plat_has_mute_switch() == p->mute_switch &&
		   plat_brightness_on_volume() == (p->chords.bright == DEV_BRIGHT_MENU_VOL) &&
		   plat_battery_lights() == p->chords.battery_chord &&
		   plat_side_light_parts() == p->side_lights, what);
	}
	plat_profile_select("desktop");
}

/* The tutorial's handheld: each device's own beside its lessons, whatever
 * its chords; the desktop's borrowed one only with the Pixel 2's chords
 * (--fn-volume), not with the Brick's F1 and F2 it teaches */
static void tutorial(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick;
	const device_profile *dk = &device_profile_desktop;
	const dev_chords fn = dev_chords_fn_volume(dk->chords);

	ck(dev_tutorial_model(px, &px->chords) == &td_model_pixel2, "pixel2: the tutorial draws its model");
	ck(dev_tutorial_model(br, &br->chords) == &td_model_brick && dev_tutorial_model(br, &fn) == &td_model_brick,
	   "brick: the tutorial draws its own model, with its chords or the Pixel 2's");
	ck(!dev_tutorial_model(dk, &dk->chords), "desktop: none beside F1 and F2");
	ck(dev_tutorial_model(&device_profile_smartpro, &device_profile_smartpro.chords) == &td_model_smartpro,
	   "smartpro: the tutorial draws its own model, though its chords are the Pixel 2's");
	ck(dev_tutorial_model(dk, &fn) == &td_model_pixel2, "desktop: the Pixel 2's with --fn-volume");
}

/* Where a button is, for the design system: each model's places; none for
 * a key it has not */
static void places(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick;
	td_face f = TD_FACE_TOP;
	float x = 0.0f, z = 0.0f;

	ck(dev_button_place(px, IN_ACCEPT, &f, &x, &z) && f == TD_FACE_FRONT && x == 23.6f && z == -21.5f,
	   "pixel2: A on the front at (23.6, -21.5)");
	ck(dev_button_place(px, IN_MENU, &f, &x, &z) && f == TD_FACE_RIGHT && x == -1.54f && z == 17.13f,
	   "pixel2: MENU on the right side at (-1.54, 17.13)");
	ck(dev_button_place(px, IN_UP, &f, &x, &z) && f == TD_FACE_FRONT && x == -16.9f && z == -21.0f,
	   "pixel2: up is the d-pad's place");
	ck(dev_button_place(px, IN_L2, &f, &x, &z) && f == TD_FACE_TOP && x == -12.6f,
	   "pixel2: L2 on the top edge, left of the middle");
	f = TD_FACE_TOP; x = z = 7.0f;
	ck(!dev_button_place(px, IN_BRIGHTUP, &f, &x, &z) && f == TD_FACE_TOP && x == 7.0f && z == 7.0f,
	   "pixel2: no brightness key, and nothing set");
	ck(!dev_button_place(px, IN_NONE, &f, &x, &z) && !dev_button_place(px, IN_COUNT, &f, &x, &z),
	   "no place for no button");
	ck(dev_button_place(br, IN_ACCEPT, &f, &x, &z) && f == TD_FACE_FRONT && x == 27.3f && z == -17.15f,
	   "brick: A on the front at (27.3, -17.15)");
	ck(dev_button_place(br, IN_MENU, &f, &x, &z) && f == TD_FACE_FRONT && x == -10.5f && z == -46.45f,
	   "brick: MENU on the front, the bottom row's left");
	ck(dev_button_place(br, IN_BRIGHTUP, &f, &x, &z) && f == TD_FACE_FRONT && x == 5.0f,
	   "brick: brightness up is F2");
	ck(dev_button_place(br, IN_R1, &f, &x, &z) && f == TD_FACE_LEDGE && x == 27.85f,
	   "brick: R1 on the back ledge, right of the middle");
}

/* What the system has: the image's has line where it has one, whatever the
 * files say; the program's file on an image without one (none on the host) */
static void system_has(void)
{
	char dir[] = "/tmp/zyperos-sysfile-XXXXXX", path[64];
	FILE *f;

	if (!mkdtemp(dir)) { ck(0, "a scratch folder"); return; }
	snprintf(path, sizeof path, "%s/system", dir);
	setenv("ZYPEROS_SYSTEM_FILE", path, 1);
	if ((f = fopen(path, "w"))) {
		fputs("version 1.0.6\nupdate 1\ndevice pixel2\ntable mbr\npart-boot 1\nhas usbdrive hostapd\n", f);
		fclose(f);
	}
	ck(plat_system_has("usbdrive") && plat_system_has("hostapd"), "the image says usbdrive and hostapd: both");
	ck(!plat_system_has("teleporter") && !plat_system_has("") && !plat_system_has(NULL),
	   "and nothing it does not name");
	if ((f = fopen(path, "w"))) { fputs("version 1.0.6\ndevice brick\nhas\n", f); fclose(f); }
	ck(!plat_system_has("usbdrive") && !plat_system_has("hostapd"), "an empty has line: none");
	if ((f = fopen(path, "w"))) { fputs("version 1.0.5\nupdate 1\ndevice pixel2\nhashes x\n", f); fclose(f); }
	ck(!plat_system_has("usbdrive"), "an image from before the line: the files, none here");
	unlink(path);
	ck(!plat_system_has("usbdrive"), "no system file: the files, none here");
	unsetenv("ZYPEROS_SYSTEM_FILE");
	rmdir(dir);
}

/* Whether `z` is the two zone types `a` and `b`, in that order, and no more */
static bool zones_are(const char *const *z, const char *a, const char *b)
{
	return z && z[0] && !strcmp(z[0], a) && z[1] && !strcmp(z[1], b) && !z[2];
}

/* One thermal zone under `root`, as the kernel shows it: its folder, its
 * type and, unless NULL, its temperature in mC. Each path made is kept in
 * `made`, so the scratch folder goes again in the reverse order. */
static char made[48][128];
static int nmade;

static void made_dir(const char *path)
{
	if (nmade < (int)(sizeof made / sizeof made[0]) && mkdir(path, 0700) == 0)
		snprintf(made[nmade++], sizeof made[0], "%s", path);
}

static void made_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) return;
	fputs(text, f);
	fclose(f);
	if (nmade < (int)(sizeof made / sizeof made[0]))
		snprintf(made[nmade++], sizeof made[0], "%s", path);
}

static void zone(const char *root, int i, const char *type, const char *temp)
{
	char path[128];

	snprintf(path, sizeof path, "%s/sys", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d", root, i);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/type", root, i);
	made_file(path, type);
	if (!temp) return;
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/temp", root, i);
	made_file(path, temp);
}

/* The chip's temperature (src/thermal.h): the zones a profile names, found by
 * their type wherever the kernel numbered them, the hottest of them in whole
 * degrees; a zone of another type, or with no reading, left out; -1 for none */
static void thermal(void)
{
	static const char *const battery[] = { "battery", NULL };
	static const char *const unknown[] = { "tsadc", "cpu-thermal", NULL };
	static const char *const none[] = { NULL };
	const char *const *px = device_profile_pixel2.thermal_zones;
	const char *const *br = device_profile_brick.thermal_zones;
	char root[] = "/tmp/zyperos-thermal-XXXXXX", other[] = "/tmp/zyperos-thermal-XXXXXX";

	ck(zones_are(px, "soc-thermal", "gpu-thermal"),
	   "pixel2: its chip's zones, px30.dtsi's soc-thermal and gpu-thermal");
	ck(zones_are(br, "cpu_thermal_zone", "gpu_thermal_zone"),
	   "brick: its chip's zones, its device tree's cpu_thermal_zone and gpu_thermal_zone");
	ck(!device_profile_desktop.thermal_zones, "desktop: no zones, the computer's chip is not watched");
	if (!mkdtemp(root) || !mkdtemp(other)) { ck(0, "two scratch folders"); return; }

	/* Both devices' zones on one sysfs, numbered with a gap, a hotter zone
	 * of a type neither names among them */
	zone(root, 0, "soc-thermal\n", "61500\n");
	zone(root, 1, "gpu-thermal\n", "72900\n");
	zone(root, 2, "battery\n", "99000\n");
	zone(root, 4, "cpu_thermal_zone\n", "48000\n");
	zone(root, 5, "gpu_thermal_zone\n", "51999\n");
	zone(root, 6, "ddr_thermal_zone\n", "90000\n");
	ck(thermal_max_c(px, root) == 72, "pixel2: the hotter of its two zones, in whole degrees");
	ck(thermal_max_c(br, root) == 51, "brick: the hotter of its two, past a gap in the numbers, not the DDR's");
	ck(thermal_max_c(battery, root) == 99, "a zone by its type alone");
	ck(thermal_max_c(unknown, root) == -1, "types no zone has: -1");
	ck(thermal_max_c(none, root) == -1 && thermal_max_c(NULL, root) == -1, "no types: -1");

	/* A zone with no temperature, and one under 0 C, are no reading */
	zone(other, 0, "soc-thermal\n", NULL);
	zone(other, 1, "gpu-thermal\n", "40000\n");
	zone(other, 2, "cpu_thermal_zone\n", "-5000\n");
	ck(thermal_max_c(px, other) == 40, "pixel2: a zone with no reading left out");
	ck(thermal_max_c(br, other) == -1, "brick: one zone under 0 C and the other not there: -1");

	while (nmade > 0) remove(made[--nmade]);
	rmdir(other);
	rmdir(root);
	ck(thermal_max_c(px, root) == -1, "no thermal zones at all: -1");
}

/* Each device's build and card (src/device/build.h): its own id, the
 * shared aarch64 baseline, its Diatom port, its partitions and helpers */
/* The pad as SDL knows it, for your PICO-8's mapping line (src/p8pad.h):
 * each named one a GUID of 32 hex digits whose bus is the pad's and whose
 * second word is the name's checksum, and the d-pad after A to START (and
 * after MENU and the front keys, as SDL counts the Brick's pad); none where
 * the handheld plays no PICO-8 of the player's */
static bool hex_of(const char *s, size_t n)
{
	size_t i;

	if (!s || strlen(s) != n) return false;
	for (i = 0; i < n; i++)
		if (!strchr("0123456789abcdef", s[i])) return false;
	return true;
}

static void sdl_pads(void)
{
	const dev_sdl_pad *px = &device_profile_pixel2.sdl_pad, *br = &device_profile_brick.sdl_pad;
	const device_profile *each[] = { &device_profile_pixel2, &device_profile_brick };
	size_t i;

	for (i = 0; i < sizeof each / sizeof each[0]; i++) {
		const dev_sdl_pad *p = &each[i]->sdl_pad;
		char what[96];

		snprintf(what, sizeof what, "%s: its pad's GUID, 32 hex digits, its second word the name's checksum",
		         each[i]->id);
		ck(hex_of(p->guid, 32) && hex_of(p->crc, 4) && p->name && *p->name &&
		   !strncmp(p->guid + 4, p->crc + 2, 2) && !strncmp(p->guid + 6, p->crc, 2), what);
	}
	ck(!strcmp(px->name, "gkd_pixel2_joypad") && px->dpad == 10 && !strncmp(px->guid, "1900", 4),
	   "pixel2: gkd_pixel2_joypad on the host bus, its d-pad from b10");
	ck(!strcmp(br->name, "Brick Gamepad") && br->dpad == 13 && !strncmp(br->guid, "1900", 4) &&
	   !strncmp(br->guid + 8, "427269636b2047616d6570", 22),
	   "brick: Brick Gamepad on the host bus, named in its GUID (no vendor), its d-pad from b13");
	ck(!device_profile_smartpro.sdl_pad.guid && !device_profile_r36s.sdl_pad.guid,
	   "smartpro, r36s: no pad named (no PICO-8 of the player's there yet)");
}

static void builds(void)
{
	const dev_build *px = &device_build_pixel2, *br = &device_build_brick;

	ck(!strcmp(px->id, device_profile_pixel2.id) && !strcmp(br->id, device_profile_brick.id),
	   "each build is its profile's device");
	ck(!strcmp(px->arch, "aarch64") && !strcmp(px->mcpu, "cortex-a53") && !strcmp(px->cpu, "cortex-a35"),
	   "pixel2: aarch64, built for the A53 baseline, an A35 inside");
	ck(!strcmp(br->arch, "aarch64") && !strcmp(br->mcpu, "cortex-a53") && !strcmp(br->cpu, "cortex-a53"),
	   "brick: aarch64, the same baseline, an A53 inside");
	ck(!strcmp(px->diatom_port, "pixel2") && !strcmp(br->diatom_port, "brick"), "each its own Diatom port");
	ck(!strcmp(px->table, "mbr") && px->part_boot == 1 && px->part_root_a == 2 && px->part_root_b == 4 &&
	   px->part_games == 3, "pixel2: MBR, boot 1, roots 2 and 4, games 3");
	ck(!strcmp(br->table, "gpt") && br->part_boot == 1 && br->part_root_a == 2 && br->part_root_b == 4 &&
	   br->part_games == 5, "brick: GPT, boot 1, roots 2 and 4 (the Pixel 2's numbers), state 3, games 5");
	ck(px->helpers == (DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_P2D |
	                   DEV_HELPER_PORTS | DEV_HELPER_P8FX),
	   "pixel2: portkeys, zyhome, System Update, Player 2, ports, your PICO-8's shader library");
	ck(br->helpers == (DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_BTPLAYER | DEV_HELPER_BTALSA |
	                   DEV_HELPER_P2D | DEV_HELPER_PORTS | DEV_HELPER_P8FX),
	   "brick: portkeys, zyhome, System Update, btplayer, Bluetooth sound, Player 2, ports, your PICO-8's shader library");
	/* Home is MENU+START where zyhome runs, and only there: the profile's
	 * chord and the build's helper say the same on every handheld */
	{
		const struct { const device_profile *p; const dev_build *b; } dev[] = {
			{ &device_profile_pixel2, &device_build_pixel2 }, { &device_profile_brick, &device_build_brick },
			{ &device_profile_smartpro, &device_build_smartpro }, { &device_profile_r36s, &device_build_r36s },
		};
		int i, same = 0;

		for (i = 0; i < (int)(sizeof dev / sizeof dev[0]); i++)
			same += dev[i].p->chords.home_chord == ((dev[i].b->helpers & DEV_HELPER_ZYHOME) != 0);
		ck(same == (int)(sizeof dev / sizeof dev[0]), "every handheld: Home's chord where its payload has zyhome");
	}
	ck(!strcmp(px->backend, "pixel2") && !strcmp(br->backend, "brick"), "pixel2 and brick: each its own platform layer");

	/* The Smart Pro: the Brick's chip, platform layer, Diatom port and card
	 * layout, and sppad for its serial halves */
	const dev_build *sp = &device_build_smartpro;
	ck(!strcmp(sp->id, device_profile_smartpro.id), "smartpro: the build is its profile's device");
	ck(!strcmp(sp->arch, "aarch64") && !strcmp(sp->mcpu, "cortex-a53") && !strcmp(sp->cpu, "cortex-a53"),
	   "smartpro: aarch64, the A53 baseline, an A53 inside");
	ck(!strcmp(sp->backend, "brick") && !strcmp(sp->diatom_port, "brick"),
	   "smartpro: the Brick's platform layer and Diatom port");
	ck(!strcmp(sp->table, "gpt") && sp->part_boot == 1 && sp->part_root_a == 2 && sp->part_root_b == 4 &&
	   sp->part_games == 5, "smartpro: the Brick's card layout");
	ck(sp->helpers == (DEV_HELPER_UPDATE | DEV_HELPER_BTPLAYER | DEV_HELPER_BTALSA | DEV_HELPER_SPPAD),
	   "smartpro: the Brick's helpers, and sppad");

	/* A device's card folder is its id: mk/cross.mk names the build's
	 * .userdata folder by it (ZYPEROS_DEVICE_ID) for a platform layer two
	 * devices share */
	ck(!strcmp(device_profile_pixel2.userdata, px->id) && !strcmp(device_profile_brick.userdata, br->id) &&
	   !strcmp(device_profile_smartpro.userdata, sp->id) && !strcmp(device_profile_r36s.userdata, "r36s"),
	   "each device's .userdata folder is its id");
	{
		const dev_build *r = &device_build_r36s;

		ck(!strcmp(r->id, device_profile_r36s.id) && !strcmp(r->arch, "aarch64") &&
		   !strcmp(r->mcpu, "cortex-a53") && !strcmp(r->cpu, "cortex-a35") && !strcmp(r->backend, "r36s") &&
		   !strcmp(r->diatom_port, "r36s"),
		   "r36s: the Pixel 2's chip and baseline, its own platform layer and Diatom port");
		ck(!strcmp(r->table, px->table) && r->part_boot == px->part_boot && r->part_root_a == px->part_root_a &&
		   r->part_root_b == px->part_root_b && r->part_games == px->part_games, "r36s: the Pixel 2's card");
		ck(r->helpers == (DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE),
		   "r36s: a first test card's helpers, Home and System Update");
	}
}

/* A button as `p` prints it (src/ds/button.h): its glyph's shape, mark and
 * word */
static bool key_is(const device_profile *p, const char *name, ds_key_shape shape, ds_key_mark mark,
                   const char *text)
{
	ds_key k;

	ds_keys_set(p ? p->buttons : NULL, p ? p->n_buttons : 0);
	k = ds_key_of(name);
	ds_keys_set(NULL, 0);
	return k.shape == shape && k.mark == mark && !strcmp(k.text, text);
}

/* The buttons' look: the Pixel 2's as its keys are printed, the host's as
 * the Pixel 2's (its shots always showed them), the Brick's own */
static void menu_look(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick,
	                     *dt = &device_profile_desktop;

	ck(key_is(px, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU"), "pixel2: MENU is its three-dot key");
	ck(key_is(px, "SELECT", DS_KEY_FACE, DS_KEY_MARK_NONE, "SE") &&
	   key_is(px, "START", DS_KEY_FACE, DS_KEY_MARK_NONE, "ST"),
	   "pixel2: SELECT and START are round keys printed SE and ST (tools/build-pixel2-model.py)");
	ck(key_is(px, "A", DS_KEY_FACE, DS_KEY_MARK_NONE, "A") && key_is(px, "L1", DS_KEY_PILL, DS_KEY_MARK_NONE, "L1"),
	   "pixel2: A is a face, L1 a pill");
	ck(key_is(dt, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU") &&
	   key_is(dt, "SELECT", DS_KEY_FACE, DS_KEY_MARK_NONE, "SE") &&
	   key_is(dt, "START", DS_KEY_FACE, DS_KEY_MARK_NONE, "ST"),
	   "desktop: the Pixel 2's MENU, SELECT and START");
	ck(key_is(dt, "F1", DS_KEY_PILL, DS_KEY_MARK_NONE, "F1"), "desktop: the Brick's F1, a pill");
	ck(key_is(br, "MENU", DS_KEY_PILL, DS_KEY_MARK_NONE, "MENU"), "brick: MENU is the word on its key");
	ck(key_is(br, "SELECT", DS_KEY_FACE, DS_KEY_MARK_SQUARE, "SELECT"), "brick: SELECT is round, a square on it");
	ck(key_is(br, "START", DS_KEY_FACE, DS_KEY_MARK_PLAY, "START"), "brick: START is round, a play triangle on it");
	ck(key_is(br, "POWER", DS_KEY_PILL, DS_KEY_MARK_NONE, "POWER"), "brick: POWER's word in a pill");
	ck(key_is(br, "F2", DS_KEY_PILL, DS_KEY_MARK_NONE, "F2"), "brick: F2 a pill");
	ck(key_is(&device_profile_smartpro, "MENU", DS_KEY_PILL, DS_KEY_MARK_NONE, "MENU") &&
	   key_is(&device_profile_smartpro, "SELECT", DS_KEY_FACE, DS_KEY_MARK_SQUARE, "SELECT") &&
	   key_is(&device_profile_smartpro, "START", DS_KEY_FACE, DS_KEY_MARK_PLAY, "START") &&
	   key_is(&device_profile_smartpro, "A", DS_KEY_FACE, DS_KEY_MARK_NONE, "A"),
	   "smartpro: MENU its word in a pill, SELECT's square and START's triangle as the Brick's, A a face");
	ck(key_is(NULL, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU") &&
	   key_is(NULL, "SELECT", DS_KEY_PILL, DS_KEY_MARK_NONE, "SELECT") &&
	   key_is(NULL, "Y", DS_KEY_FACE, DS_KEY_MARK_NONE, "Y"), "no table: the glyphs the launcher always drew");
	ck(key_is(br, "< >", DS_KEY_DPAD_LR, DS_KEY_MARK_NONE, "< >") &&
	   key_is(px, "^ v", DS_KEY_DPAD_UD, DS_KEY_MARK_NONE, "^ v"), "the d-pad's hints are the d-pad");
	ck(key_is(br, "PIN", DS_KEY_PILL, DS_KEY_MARK_NONE, "PIN"), "a name no button has: a pill with its word");
	{
		/* A stick's cap, for the handhelds that have them (the Smart Pro's
		 * and the Brick Pro's L3 and R3), and a round key with a word */
		static const dev_button sticks[] = {
			{ IN_L1, "L3", DEV_CAP_STICK, DEV_ICON_NONE, 0 },
			{ IN_R1, "R3", DEV_CAP_ROUND, DEV_ICON_STICK, 0 },
			{ IN_START, "HOME", DEV_CAP_ROUND, DEV_ICON_NONE, 0 },
		};
		ds_key k;

		ds_keys_set(sticks, 3);
		k = ds_key_of("L1");
		ck(k.shape == DS_KEY_STICK && !strcmp(k.text, "L3"), "a stick's cap is the stick, its word on it");
		k = ds_key_of("R1");
		ck(k.shape == DS_KEY_STICK && !strcmp(k.text, "R3"), "a stick mark makes the stick too");
		k = ds_key_of("START");
		ck(k.shape == DS_KEY_PILL && !strcmp(k.text, "HOME"), "a round key with a word is a pill");
		ds_keys_set(NULL, 0);
	}
	ck(ds_key_id("F1") == IN_BRIGHTDN && ds_key_id("F2") == IN_BRIGHTUP && ds_key_id("PIN") == IN_NONE,
	   "the ids' names");
	/* A chord by what it does: each handheld's own buttons */
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_BRIGHTNESS), "MENU+VOL") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_BRIGHTNESS), "F1/F2") &&
	   !strcmp(dev_role_keys(&device_profile_desktop.chords, DEV_ROLE_BRIGHTNESS), "F1/F2") &&
	   !strcmp(dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_BRIGHTNESS), "MENU+VOL"),
	   "brightness: MENU+VOL on the Pixel 2 and the Smart Pro, F1/F2 on the Brick and the host");
	ck(!dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_HOME) &&
	   !dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_BATTERY),
	   "smartpro: no Home chord (no zyhome on its board) and no battery lights");
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_HOME), "MENU+START") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_HOME), "MENU+START"),
	   "home: MENU+START on the Pixel 2 and the Brick");
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_BATTERY), "L2+R2") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_BATTERY), "L2+R2") &&
	   !dev_role_keys(&device_profile_desktop.chords, DEV_ROLE_BATTERY), "battery: L2+R2 where it has lights");
	ck(!dev_role_keys(NULL, DEV_ROLE_BRIGHTNESS), "no chords: no buttons");
	/* About's kernel thanks: ROCKNIX's on the Pixel 2 and on the host's shots,
	 * Allwinner's on the Brick */
	ck(!strcmp(device_profile_pixel2.kernel.by, "ROCKNIX") &&
	   !strcmp(device_profile_pixel2.kernel.of, "Pixel 2"), "pixel2: ROCKNIX's kernel");
	ck(!strcmp(device_profile_desktop.kernel.by, "ROCKNIX"), "desktop: the Pixel 2's kernel thanks");
	ck(!strcmp(device_profile_brick.kernel.by, "Allwinner") &&
	   !strcmp(device_profile_brick.kernel.of, "Brick"), "brick: Allwinner's kernel");
	ck(!strcmp(device_profile_smartpro.kernel.by, "Allwinner") &&
	   !strcmp(device_profile_smartpro.kernel.of, "Smart Pro"), "smartpro: Allwinner's kernel");
}

static void choosing(void)
{
	ck(plat_profile() == &device_profile_desktop, "the host starts as desktop");
	ck(plat_profile_select("pixel2") && plat_profile() == &device_profile_pixel2,
	   "--device pixel2 takes the Pixel 2's profile");
	ck(!plat_profile_select("gameboy") && plat_profile() == &device_profile_pixel2,
	   "an unknown id is refused and changes nothing");
	ck(plat_profile_select("brick") && plat_profile() == &device_profile_brick,
	   "--device brick takes the Brick's");
	ck(plat_profile_select("smartpro") && plat_profile() == &device_profile_smartpro,
	   "--device smartpro takes the Smart Pro's");
	ck(plat_profile_select("desktop") && plat_profile() == &device_profile_desktop, "and back");
	ck(!dev_button_of(plat_profile(), IN_NONE), "no button for IN_NONE");
	ck(!plat_system_has("teleporter") && !plat_system_has(NULL),
	   "a part the system cannot have is never had");
	{
		/* config/handhelds' ids in its order (src/device/handhelds.h), then
		 * the host's */
#define ZY_ID(id) #id ", "
		static const char want[] = ZY_HANDHELDS(ZY_ID) "desktop";
#undef ZY_ID
		char ids[sizeof want + 16];

		plat_profile_ids(ids, sizeof ids);
		ck(!strcmp(ids, want), "the linked ids, for --device's error");
		plat_profile_ids(ids, 9);
		ck(!strcmp(ids, "pixel2, "), "and cut to the room there is");
	}
}

/* The canvas (src/canvas.h): 768 high, as wide as the panel's shape, on the
 * 8-unit grid; a 4:3 handheld's is the 1024 every screen was made in */
static void canvas(void)
{
	static const struct { int aw, ah, w; } shapes[] = {
		{ 4, 3, 1024 }, { 16, 9, 1368 }, { 3, 2, 1152 }, { 1, 1, 768 }, { 5, 3, 1280 },
		{ 16, 10, 1232 }, { 0, 0, 1024 }, { 4, 0, 1024 }, { 1, 4, CANVAS_W_MIN }, { 4, 1, CANVAS_W_MAX },
	};
	size_t i;
	char what[96];

	for (i = 0; i < sizeof shapes / sizeof shapes[0]; i++) {
		int w = canvas_w_for(shapes[i].aw, shapes[i].ah);

		snprintf(what, sizeof what, "canvas: %d:%d is %d units wide (got %d)", shapes[i].aw, shapes[i].ah,
		         shapes[i].w, w);
		ck(w == shapes[i].w && w % 8 == 0, what);
	}
	/* The shapes a profile may have: what the canvas is made for, no more */
	{
		static const struct { int aw, ah; bool ok; } takes[] = {
			{ 4, 3, true }, { 16, 9, true }, { 3, 2, true }, { 1, 1, true }, { 2, 1, true },
			{ 16, 10, true }, { 5, 3, true }, { 21, 9, false }, { 3, 4, false }, { 0, 0, false }, { 4, 0, false },
		};

		for (i = 0; i < sizeof takes / sizeof takes[0]; i++) {
			snprintf(what, sizeof what, "canvas: a %d:%d panel is %s", takes[i].aw, takes[i].ah,
			         takes[i].ok ? "one it is made for" : "not one it is made for");
			ck(canvas_takes(takes[i].aw, takes[i].ah) == takes[i].ok, what);
		}
	}
	canvas_init(&device_profile_pixel2);
	ck(canvas_w == 1024 && !canvas_wide() && canvas_col_x() == 0, "canvas: the Pixel 2's is 1024, as it was");
	canvas_init(&device_profile_brick);
	ck(canvas_w == 1024 && !canvas_wide(), "canvas: the Brick's is 1024, as it was");
	canvas_init(&device_profile_desktop);
	ck(canvas_w == 1024, "canvas: the host's desktop is 1024");
	canvas_init(&device_profile_smartpro);
	ck(canvas_w == 1368 && canvas_wide() && canvas_col_x() == 172, "canvas: the Smart Pro's is 1368, its 4:3 column at 172");
	canvas_init(NULL);
	ck(canvas_w == 1024, "canvas: no profile is 4:3");
}

int main(void)
{
	{
		/* every linked profile whole: each handheld in config/handhelds,
		 * and the host's */
		const device_profile *at;
		int i, n = 0;

		for (i = 0; (at = plat_profile_at(i)); i++, n++) whole(at);
#define ZY_COUNT(id) + 1
		ck(n == 0 ZY_HANDHELDS(ZY_COUNT) + 1, "every handheld in config/handhelds is linked, and the host");
#undef ZY_COUNT
	}
	pixel2();
	brick();
	smartpro();
	r36s();
	rg35xxsp();
	desktop();
	answers();
	tutorial();
	places();
	system_has();
	thermal();
	sdl_pads();
	builds();
	menu_look();
	choosing();
	canvas();
	if (fails) {
		printf("devices: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("devices: %d checks passed\n", checks);
	return 0;
}

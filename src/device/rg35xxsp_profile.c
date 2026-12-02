/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP as a profile (src/device/profile.h): its glass is
 * 3.5 in at 640x480, 71.1 x 53.3 mm, scanned as it is seen (no turn), and it
 * has no touch and no HDMI. Its chip is Allwinner's H700, a quad Cortex-A53
 * with a Mali-G31 under Panfrost, which is the Pixel 2's GPU and driver.
 *
 * Its controls are its joypad's and its own two keys (src/device/
 * rg35xxsp_input.h): A, B, X, Y, the d-pad, L1/L2/R1/R2, SELECT, START,
 * MENU, VOL+ and VOL-, and POWER. It has no sticks, so no L3 or R3, and no
 * brightness keys of its own: brightness is MENU with a volume key, as on
 * the Pixel 2. There is no model yet (the tutorial draws none beside its
 * lessons); photos of a real SP are what gives it one. */
#include "profile.h"
#include "rg35xxsp_input.h"

/* Its core options (src/device/rg35xxsp_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_rg35xxsp[];

static const dev_button rg35xxsp_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The words printed on the body under the round blank keys */
	{ IN_SELECT, "SELECT", DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_MENU,   "MENU",   DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* Two keys on the right edge, not a rocker, and POWER on the left */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The H700's thermal sensor as the device tree names its zones: its CPU's,
 * whose passive trips slow the cores, and its GPU's, whose critical trip
 * powers the handheld off (sun50i-h700-anbernic-rg35xx-sp.dts's
 * thermal-zones). Its third and fourth, the video engine's and the DDR's,
 * are not the chip's warning to the player. */
static const char *const rg35xxsp_zones[] = { "cpu-thermal", "gpu-thermal", NULL };

const device_profile device_profile_rg35xxsp = {
	.id = "rg35xxsp",
	.name = "Anbernic RG35XX SP",
	/* As another handheld names it down the Link Cable (src/link.h's
	 * LINK_MODEL_MAX) */
	.short_name = "RG35XX SP",
	/* Linux 7.2.0 with ROCKNIX's H700 patch stack (plastron's
	 * board/rg35xxsp/patches/linux) */
	.kernel = { "ROCKNIX", "RG35XX SP" },
	.userdata = "rg35xxsp",
	.boot_label = "RG35XXSP",
	.screen = {
		/* 640x480 as it scans, 3.5 in at 4:3. No touch, no HDMI. */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 71.1f, .active_h_mm = 53.3f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = false,
		.lr2_taps = false,
		.home_chord = true,
		.battery_chord = false,
		.stick_dpad = false,
	},
	.input = RG35XXSP_INPUT,
	.buttons = rg35xxsp_buttons,
	.n_buttons = (int)(sizeof rg35xxsp_buttons / sizeof rg35xxsp_buttons[0]),
	/* None yet: the tutorial shows no handheld beside its lessons until
	 * one is measured from a real SP */
	.model = NULL,
	/* The RTL8821CS is on the board (plastron's kernel and firmware); no
	 * Bluetooth radio is built */
	.bluetooth = false,
	/* The H700's Mali-G31 under Panfrost: the Pixel 2's GPU and driver,
	 * so its old screens' GPU pass and its GPU frames */
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_rg35xxsp,
	.speaker_mono = true,   /* one speaker */
	.mute_switch = false,   /* no side switch */
	/* The joypad's motor is on PWM channel 2 and the pad would be its
	 * FF_RUMBLE device (plastron's dts: pwms "enable"), but this kernel
	 * does not build the joypad driver yet, so there is no pad and no
	 * motor to run: false until a unit has felt the buzz. */
	.rumble = false,
	.player2 = false,       /* not built or tried on it */
	/* Its USB-C is the port to a computer and its charger; the Wi-Fi radio
	 * is built in, so no adapter shares the port and nothing is unplugged
	 * for the cable (the Pixel 2's and R36S's shared port is not this) */
	.usb_shared_port = false,
	/* The DE33 display engine has a gamma table, through the sunxi path
	 * (src/panelgamma_sunxi.h, /dev/disp), not the RK3326 VOP's DRM
	 * GAMMA_LUT: the SP's sun4i-drm has no such property. The rows are
	 * shown only while that node exists (src/device/rg35xxsp.c's
	 * plat_screen_colors_present), so a kernel without it hides them
	 * rather than offering controls that do nothing. */
	.screen_colors = true,
	.wifi = DEV_WIFI_BUILTIN,
	.thermal_zones = rg35xxsp_zones,
	/* None until a real SP's cutoff is measured: the level's rule alone */
	.batt_empty_mv = 0,
};

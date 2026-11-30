/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_LEVELS_H
#define ZYPEROS_RG35XXSP_LEVELS_H

#include <stdbool.h>
#include <unistd.h>

/* The Anbernic RG35XX SP's backlight rungs and its dim floor, its default
 * brightness and the first position of its volume; and its codec's controls.
 * Read by src/device/rg35xxsp.c, Diatom's port for it
 * (diatom/port/rg35xxsp.c) and tools/devices-check.c
 * (tools/spfeatures-check.c holds the numbers below). No SDL. */

/* Whether the sunxi display node is there to take the gamma table. The SP's
 * kernel is mainline sun4i-drm, which has no DRM GAMMA_LUT and (with
 * CONFIG_VIDEO_SUNXI/FB_SUNXI off) no /dev/disp: the Screen Colors and Night
 * Mode rows are hidden then, by plat_screen_colors_present in
 * src/device/rg35xxsp.c, rather than offering controls that do nothing. A
 * kernel that provides the node makes them appear. Pure, for the check. */
static inline bool rg35xxsp_screen_colors_at(const char *disp)
{
	return disp && *disp && access(disp, R_OK | W_OK) == 0;
}

/* The default brightness is 8% of the panel, the design's figure, on the
 * rung nearest it: 2499 * 8 / 100 is 199.9, between rung 2 (167, 6.7%) and
 * rung 3 (225, 9.0%), and 225 is the nearer in ratio (1.13x against 0.84x)
 * and still under the design's 10% ceiling. The Pixel 2's middle rung, 412,
 * is 16.5% of this panel and too bright to start at. */
#define RG35XXSP_BRIGHT_DEFAULT 3

/* The codec's playback control. The H616's sound is the SoC's own
 * allwinner,sun50i-h616-codec, mainline's sun4i-codec, not the Pixel 2's
 * RK817: it has no "Master Playback Volume". Its playback controls, from
 * sound/soc/sunxi/sun4i-codec.c (sun50i_h616_codec_codec_controls and
 * sun50i_h616_card_controls):
 *
 *   "DAC Playback Volume"      0..63, -73.08..0 dB, 1.16 dB a step,
 *                              inverted in the register but not to ALSA:
 *                              63 is 0 dB and 0 is -73.08 dB;
 *   "Line Out Playback Volume" 0..31, -43.5..0 dB, 1.5 dB a step, 31 is 0 dB;
 *   "Line Out Playback Switch" on/off;
 *   "Speaker Switch"           on/off (the card's SOC_DAPM_PIN_SWITCH).
 *
 * The DAC's digital volume is the player's level: it has the finest steps
 * (1.16 dB) and the widest range of the two, and the line out is held at the
 * unit's own -19.5 dB (18), not 0 dB, so the level is the DAC's alone and
 * the amplifier's gain is the one the unit booted with. The window is the
 * Pixel 2's speaker
 * window in this codec's units: a span of 29 attenuation units lands 28 raw
 * steps, from raw 63 at position 20 to raw 35 at position 1, about 32.5 dB
 * over the twenty positions, 1.7 dB a press as the Pixel 2's speaker is. NOT
 * WALKED BY EAR ON THIS CODEC: it is the shape and span of the RK817's
 * measured window, and a tester with a game playing should move its ends.
 * The headphone window is the same because the SP has no jack (RK_JACK 0):
 * hp-det-gpios is deleted from its codec node. */
#define RG35XXSP_GAIN_CTL       "DAC Playback Volume"
#define RG35XXSP_GAIN_RAW_MAX   63
#define RG35XXSP_SPK_ATT_TOP    0
#define RG35XXSP_SPK_ATT_BOTTOM 29
#define RG35XXSP_HP_ATT_TOP     0
#define RG35XXSP_HP_ATT_BOTTOM  29

/* Routing, set once as the sound starts (rg35xxsp.c's sp_audio_route): the
 * DAC switch and the line out on, at the unit's own line-out gain, and the
 * speaker pin connected. Without them the card's reset state can leave the
 * DAC's mixer switch open, the line out muted or the speaker pin
 * disconnected, and the volume keys would move a level nothing hears.
 *
 * The unit's mixer at boot, read with `amixer -c 0 contents` on
 * root@192.168.68.107 (2026-11-30, kernel 7.2.0): DAC Playback Switch
 * on,on; DAC Reversed Playback Switch off,off; DAC Playback Volume 63 (0
 * dB); Line Out Playback Volume 18 (-19.5 dB); Line Out Playback Switch
 * on,on; Speaker Switch on; Headphone Jack off; Line Out Source Stereo.
 * The line out is set to that 18, not 31 (0 dB), so the route does not add
 * 19.5 dB the amplifier has never been measured with; the DAC volume is the
 * level. The DAC switch is written because it is a register-backed DAPM
 * mixer switch (0x314) the driver does not initialise: it read on here, but
 * a reset state of 0 would silence the speaker however the volume moved. */
#define RG35XXSP_DAC_SWITCH_CTL      "DAC Playback Switch"
#define RG35XXSP_DAC_SWITCH_EN       1
#define RG35XXSP_LINEOUT_CTL         "Line Out Playback Volume"
#define RG35XXSP_LINEOUT_VOL         18
#define RG35XXSP_LINEOUT_SWITCH_CTL  "Line Out Playback Switch"
#define RG35XXSP_LINEOUT_EN          1
#define RG35XXSP_SPEAKER_CTL         "Speaker Switch"
#define RG35XXSP_SPEAKER_EN          1

/* A USB-C DAC's software volume, as on the Pixel 2: the same control name
 * and scale, so the launcher's and Diatom's arithmetic and the ALSA
 * softvol in the SP's own asound.conf agree. The SP's port can be a host
 * on the ID pin (plastron's usbrole), so a DAC is reachable here. */
#define RG35XXSP_USB_CTL        "USB Playback Volume"
#define RG35XXSP_USB_RAW_MAX    255
#define RG35XXSP_USB_ATT_TOP    11
#define RG35XXSP_USB_ATT_BOTTOM 188

/* A new card starts at the middle of the volume, not at -73 dB or at the
 * codec's reset, so the first sound is heard and the first press moves from
 * a known place. */
#define RG35XXSP_VOL_DEFAULT    10

/* 2 dB down entering Diatom's audio, as the RK817 is: that figure was
 * measured against its speaker amplifier's clipping, not this codec's, so it
 * is a conservative start here and not a measurement. */
#define RG35XXSP_HEADROOM       0.7943f

/* The AXP717's charger, the power supply the SP's kernel registers for its
 * USB-C input (axp20x_usb_power.c's "axp20x-usb"). The Pixel 2's rk817
 * charger is not on this board. */
#define RG35XXSP_CHARGER_ONLINE "/sys/class/power_supply/axp20x-usb/online"

/* The backlight: 0..2499 (plastron/buildroot/board/rg35xxsp/dts's
 * brightness-levels, interpolated to that top). The twelve rungs are the
 * Pixel 2's geometric ladder (src/device/pixel2_levels.h) scaled to it: the
 * same ratios, the panel's top at 2499 and the floor at 88 (3.5% of it),
 * where this PWM's light is still plainly on.
 *
 * PANELGAMMA_FLOOR (17) is a rung of the Pixel 2's 0..255 backlight; used as
 * this device's dim floor it would be 0.7% of the panel, a black screen. */
#define RG35XXSP_BRIGHT_LADDER { 88, 127, 167, 225, 304, 412, 559, 755, 1010, 1372, 1853, 2499 }
#define RG35XXSP_BRIGHT_FLOOR 88
#define RG35XXSP_BRIGHT_TOP   2499

#endif

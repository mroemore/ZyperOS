/* RG35XX SP port: the GKD Pixel 2's (port/pixel2.c), whose KMS flip thread
 * and Panfrost Mali-G31 it shares, with the SP's keys as the launcher's own
 * table of them (ZyperOS's src/device/rg35xxsp_input.h) and its folder on the
 * card. Its panel scans 640x480 as it is seen
 * (plastron/buildroot/board/rg35xxsp/dts: the "plus-panel"), so pixel2.c's
 * turn, which follows the panel's mode, is none here.
 *
 * No sticks (RK_STICKS 0): the SP has none, and its joypad's BTN_THUMBL and
 * BTN_THUMBR have no caps, so neither is a button here.
 *
 * Its motor is the joypad's own: the device tree gives the rocknix joypad
 * PWM channel 2 with pwm-names "enable", so a kernel with that driver makes
 * the pad an FF_RUMBLE device, and pixel2.c's rumble, opened on the pad it
 * finds by BTN_SOUTH and reported as the port's caps, is this handheld's
 * motor. This kernel does not build the driver yet (its port is the
 * maintainer next step), so the port finds no pad and no motor: the
 * launcher profile says rumble false until it is tried on a unit.
 *
 * No headphone jack read (RK_JACK 0): its device tree has no jack switch, the
 * SoC's own codec (allwinner,sun50i-h616-codec) being the sound, and ZyperOS's
 * launcher reads none either (its src/device/rg35xxsp.c), so the volume keeps
 * the speaker's window.
 *
 * No DDR ceiling (RK_DMC 0): its device tree has no DMC node, so there is no
 * /sys/class/devfreq/dmc to write.
 *
 * Its GPU is the SoC's gpu@1800000 with its own six OPPs, 420 to 648 MHz
 * (ZyperOS's src/device/rg35xxsp_gpu.h, from plastron's 0002 and 0007
 * patches), so the power ceilings take RK_GPU_NODE and its steps: Light the
 * lowest OPP and Medium the second, as the Pixel 2's are of its five, and the
 * Fast Forward floor the top. WHICH STEPS the levels should take on the H700
 * is NOT MEASURED ON THE UNIT yet.
 *
 * Its On-Screen Stats read the CPU's own thermal zone, cpu-thermal, where the
 * Pixel 2's tree calls that sensor soc-thermal.
 *
 * Its brightness rungs are its pwm-backlight's 0..2499, the launcher's own
 * (ZyperOS's src/device/rg35xxsp_levels.h), not the Pixel 2's 0..255: the
 * Pixel 2's top would be 10% of this panel and its floor black, so the port
 * takes RK_BRIGHT_LADDER from that header.
 *
 * Its sound is SDL2's, as the Pixel 2's, and its codec the SoC's H616
 * (allwinner,sun50i-h616-codec, mainline's sun4i-codec): the level is its
 * "DAC Playback Volume" and its DAC, line-out and speaker switches are the
 * route (ZyperOS's src/device/rg35xxsp_levels.h), where the Pixel 2 writes the
 * RK817's "Master Playback Volume". Its 2 dB headroom is the RK817's figure,
 * a conservative start on this codec, not a measurement. */
#define RK_PORT          "rg35xxsp"
#include "../../src/device/rg35xxsp_input.h"
#include "../../src/device/rg35xxsp_levels.h"
#include "../../src/device/rg35xxsp_gpu.h"
/* The H616 codec's controls and windows */
#define GAIN_CTL         RG35XXSP_GAIN_CTL
#define GAIN_RAW_MAX     RG35XXSP_GAIN_RAW_MAX
#define SPK_ATT_TOP      RG35XXSP_SPK_ATT_TOP
#define SPK_ATT_BOTTOM   RG35XXSP_SPK_ATT_BOTTOM
#define HP_ATT_TOP       RG35XXSP_HP_ATT_TOP
#define HP_ATT_BOTTOM    RG35XXSP_HP_ATT_BOTTOM
#define USB_CTL          RG35XXSP_USB_CTL
#define USB_RAW_MAX      RG35XXSP_USB_RAW_MAX
#define USB_ATT_TOP      RG35XXSP_USB_ATT_TOP
#define USB_ATT_BOTTOM   RG35XXSP_USB_ATT_BOTTOM
#define RK_HEADROOM      RG35XXSP_HEADROOM
/* The sunxi display's gamma table, not the PX30 VOP's GAMMA_LUT */
#define RK_GAMMA_SUNXI
/* The codec's line out and speaker on before any level is heard */
#define RK_AUDIO_ROUTE() sp_audio_route()
static void sp_audio_route(void);
#define RK_KEYS          RG35XXSP_KEYS
#define RK_BRIGHT_LADDER RG35XXSP_BRIGHT_LADDER
#define RK_GPU_NODE      RG35XXSP_GPU_NODE
#define RK_GPU_LIGHT     RG35XXSP_GPU_LIGHT
#define RK_GPU_MEDIUM    RG35XXSP_GPU_MEDIUM
#define RK_GPU_TOP       RG35XXSP_GPU_TOP
#define HUD_ZONE_A       "cpu-thermal"
#define RK_STICKS        0
#define RK_JACK          0
#define RK_DMC           0
/* Its own windows, from the H616 codec's controls above, not the RK817's */
#define RK_LEVELS        1

#include "pixel2.c"

/* The H616 codec's route: the DAC switch closed, the line out on at the
 * unit's own -19.5 dB and the speaker pin connected, so the DAC's level
 * reaches LINEOUT and the speaker. Same as the launcher's (ZyperOS's
 * src/device/rg35xxsp.c); a rejection is logged and the level is still
 * written. The DAC switch is a register-backed DAPM mixer switch the driver
 * never initialises, so it is written even though the unit read it on. */
static void sp_audio_route(void)
{
	long v;

	v = RG35XXSP_DAC_SWITCH_EN;
	ctl_io(RG35XXSP_DAC_SWITCH_CTL, &v, 1);
	v = RG35XXSP_LINEOUT_VOL;
	ctl_io(RG35XXSP_LINEOUT_CTL, &v, 1);
	v = RG35XXSP_LINEOUT_EN;
	ctl_io(RG35XXSP_LINEOUT_SWITCH_CTL, &v, 1);
	v = RG35XXSP_SPEAKER_EN;
	ctl_io(RG35XXSP_SPEAKER_CTL, &v, 1);
}

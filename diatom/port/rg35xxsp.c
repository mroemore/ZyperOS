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
 * Its motor is the joypad's own: the device tree gives the
 * rocknix-singleadc-joypad PWM channel 2 with pwm-names "enable", so the
 * kernel makes the pad an FF_RUMBLE device, and pixel2.c's rumble, opened on
 * the pad it finds by BTN_SOUTH and reported as the port's caps, is this
 * handheld's motor.
 *
 * No headphone jack read (RK_JACK 0): its device tree has no jack switch, the
 * SoC's own codec (allwinner,sun50i-h616-codec) being the sound, and ZyperOS's
 * launcher reads none either (its src/device/rg35xxsp.c), so the volume keeps
 * the speaker's window.
 *
 * No DDR ceiling (RK_DMC 0): its device tree has no DMC node, so there is no
 * /sys/class/devfreq/dmc to write.
 *
 * Its brightness rungs are its pwm-backlight's 0..2499, the launcher's own
 * (ZyperOS's src/device/rg35xxsp_levels.h), not the Pixel 2's 0..255: the
 * Pixel 2's top would be 10% of this panel and its floor black, so the port
 * takes RK_BRIGHT_LADDER from that header.
 *
 * Its sound is SDL2's, as the Pixel 2's, but the levels are the RK817's mixer
 * controls, which the SP's codec does not share: the volume steps are not
 * heard on this handheld yet. The launcher's audio waits on the same codec
 * work (ZyperOS's src/device/rg35xxsp.c). */
#define RK_PORT          "rg35xxsp"
#include "../../src/device/rg35xxsp_input.h"
#include "../../src/device/rg35xxsp_levels.h"
#define RK_KEYS          RG35XXSP_KEYS
#define RK_BRIGHT_LADDER RG35XXSP_BRIGHT_LADDER
#define RK_STICKS        0
#define RK_JACK          0
#define RK_DMC           0

#include "pixel2.c"

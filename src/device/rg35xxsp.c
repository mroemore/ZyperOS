/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP: the Pixel 2's platform layer (src/device/pixel2.c),
 * whose KMS/DRM display, Mali-G31 under Panfrost, sysfs pwm-backlight and
 * power_supply battery are the SP's too, with what tells the two apart:
 *
 * - its folder on the card, .userdata/rg35xxsp, which the build's
 *   ZYPEROS_DEVICE_ID names;
 * - its keys (src/device/rg35xxsp_input.h): the cap printed A sends
 *   BTN_EAST and the one printed B BTN_SOUTH, as on the R36S; the volume
 *   keys are two keys of their own, not a rocker axis; no stick, so no
 *   sticks to read; MENU is BTN_MODE. Its POWER is the AXP717's
 *   axp20x-pek, which sends KEY_POWER like the Pixel 2's;
 * - no headphone jack to read (RK_JACK 0): the codec reports a switch on a
 *   board with no jack wired to it, so the speaker's window is the one
 *   sound uses and the status bar shows no headphones;
 * - its backlight is the device tree's pwm-backlight, 0..2499 (RK_BRIGHT_
 *   LADDER's twelve rungs), not the Pixel 2's 0..255;
 * - its radio is on the board (RK_WIFI_PRESENT true): the RTL8821CS, so
 *   wlan0 gone is Wi-Fi off, not a missing adapter.
 *
 * The lid (gpio-keys-lid's SW_LID) is not read here yet: closing it sleeps
 * the handheld in a change of its own, and it is never a button.
 * The USB-C port follows its ID pin (no fixed ROLE in the board's
 * etc/default/usbrole), so it has no policy of its own beyond the shared
 * default: a computer's cable makes it a device, as File Transfer and the
 * charging screen expect; no adapter is needed for the port to work.
 *
 * The key codes are the device tree's (plastron/buildroot/board/rg35xxsp/
 * dts, from the unit's own decompiled tree), not measured with evtest yet;
 * docs/devices/rg35xxsp.md, "For a tester", says how. */
#define RK_ID          "rg35xxsp"
#define RK_JACK        0
/* 0..2499, the twelve rungs of the Pixel 2's ladder scaled to the SP's
 * pwm-backlight (its device tree's max_brightness): equal ratios, the
 * panel's own top, and a floor under which this PWM is not tried */
#define RK_BRIGHT_LADDER { 88, 127, 167, 225, 304, 412, 559, 755, 1010, 1372, 1853, 2499 }
/* The RTL8821CS is on the board: wlan0 absent is the radio off */
#define RK_WIFI_PRESENT true

#include "pixel2.c"

/* The USB-C port, a device on a computer's cable as the shared default
 * (src/usbport.h): the SP's controller follows its ID pin, and the board
 * sets no fixed role, so there is no far end of its own to read and no
 * cable line to draw. The port's state itself is the controller's. */
#include "usbport.h"

const usb_port *plat_usb_port(void)
{
	static const usb_port port = { false, NULL, 0 };

	return &port;
}

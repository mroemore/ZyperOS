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
 * etc/default/usbrole), so it has no usb_port policy of its own: a
 * computer's cable makes it a device, as File Transfer and the charging
 * screen expect; no adapter is needed for the port to work. Whether a
 * computer is on that cable is read from its two facts (rg35xxsp_usb.h),
 * not from the usb_role switch this board does not have.
 *
 * The key codes are the device tree's (plastron/buildroot/board/rg35xxsp/
 * dts, from the unit's own decompiled tree), not measured with evtest yet;
 * docs/devices/rg35xxsp.md, "For a tester", says how. */
#include "rg35xxsp_levels.h"
#include "rg35xxsp_usb.h"

#define RK_ID          "rg35xxsp"
#define RK_JACK        0
/* 0..2499, the twelve rungs of the Pixel 2's ladder scaled to the SP's
 * pwm-backlight (its device tree's max_brightness): equal ratios, the
 * panel's own top, and a floor under which this PWM is not tried */
#define RK_BRIGHT_LADDER  RG35XXSP_BRIGHT_LADDER
/* Its dim floor is its lowest rung, not PANELGAMMA_FLOOR's rung of a 0..255
 * backlight, which is 0.7% of this one (a black screen) */
#define RK_BACKLIGHT_FLOOR (RG35XXSP_BRIGHT_FLOOR)
/* The RTL8821CS is on the board: wlan0 absent is the radio off */
#define RK_WIFI_PRESENT (true)
/* A computer on the cable, as this board tells it (rg35xxsp_usb.h); the
 * Pixel 2's usb_role switch is not there to read */
#define RK_CABLE_ATTACHED (rg35xxsp_cable_attached_now())
/* The cable's own probe, the Brick's (this file's plat_usb_peer below) */
#define RK_USB_PEER

_Static_assert(RG35XXSP_BRIGHT_FLOOR * 100 >= RG35XXSP_BRIGHT_TOP * 2,
               "a dim on the SP is at least 2% of its backlight, not black");
_Static_assert(RG35XXSP_BRIGHT_FLOOR * 10 <= RG35XXSP_BRIGHT_TOP,
               "the SP's dim floor is a low rung, not the top");

#define SP_USB_ONLINE "/sys/class/power_supply/axp20x-usb/online"

static rg35xxsp_usb sp_usb;      /* the probe's state (rg35xxsp_usb.h) */

static bool rg35xxsp_cable_attached_now(void);
static bool sp_host_seen(void);

#include "pixel2.c"

/* A host past "not attached": a reset, an address or a configuration in
 * whichever controller the board's UDC class names (the SP's is musb). The
 * Brick reads its one controller by path; this one is not known by name, so
 * every UDC is looked at. */
static bool sp_host_seen(void)
{
	DIR *d = opendir("/sys/class/udc");
	struct dirent *e;
	bool seen = false;

	while (d && !seen && (e = readdir(d))) {
		char path[300], st[24] = "";
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		if (read(fd, st, sizeof st - 1) < 0) st[0] = '\0';
		close(fd);
		seen = !strncmp(st, "default", 7) || !strncmp(st, "addressed", 9) ||
		       !strncmp(st, "configured", 10);
	}
	if (d) closedir(d);
	return seen;
}

/* The cable: the AXP717's VBUS says one is in, and the gadget is bound then,
 * before any screen asks, so a computer's reset shows and `usb0`'s carrier
 * comes up. That is what makes the link below true at a plug rather than
 * only after File Transfer opens (which the shelf refuses to open without
 * it). The probe's binding is not usblink's: sp_usb.link_on is, so usblink
 * letting the link go never ends a probe before the host has had its 3 s. */
usb_peer plat_usb_peer(void)
{
	bool bind, unbind;
	int was = sp_usb.plug;
	usb_peer peer;

	link_setup();
	gadget_pump();
	peer = rg35xxsp_usb_step(&sp_usb, read_int(SP_USB_ONLINE) == 1, sp_host_seen(),
	                         plat_now_ms(), &bind, &unbind);
	if (bind) {
		if (!gadget_link(1)) fprintf(stderr, "usb: the gadget would not bind to probe the cable\n");
	} else if (unbind) {
		gadget_link(0);
	}
	if (was != sp_usb.plug) {
		if (sp_usb.plug == RG35XXSP_PLUG_COMPUTER)
			fprintf(stderr, "usb: a computer on the cable (it reset the bus in %u ms)\n",
			        plat_now_ms() - sp_usb.t0);
		else if (sp_usb.plug == RG35XXSP_PLUG_CHARGER)
			fprintf(stderr, "usb: a charger on the cable (no reset in %u ms)\n",
			        RG35XXSP_USB_PROBE_MS);
		else if (sp_usb.plug == RG35XXSP_PLUG_OUT && was == RG35XXSP_PLUG_COMPUTER)
			fprintf(stderr, "usb: the cable came out\n");
	}
	return peer;
}

/* usblink's link: -1 asks what usblink set, never the probe's binding, so
 * the probe is left alone (the Brick's link_on, src/device/brick.c) */
bool plat_usb_link(int op)
{
	link_setup();
	if (op < 0) return sp_usb.link_on;
	sp_usb.link_on = gadget_link(op);
	return sp_usb.link_on;
}

/* A computer on the cable: usb0's carrier (the gadget bound and the
 * computer's link up) and the AXP717's VBUS. A charger gives the power and
 * never the carrier. */
static bool rg35xxsp_cable_attached_now(void)
{
	return rg35xxsp_cable_attached(read_int("/sys/class/net/usb0/carrier"),
	                               read_int(SP_USB_ONLINE));
}

/* The USB-C port, a device on a computer's cable as the shared default
 * (src/usbport.h): the SP's controller follows its ID pin, and the board
 * sets no fixed role, so there is no usb_role to hold and no peer of its
 * own. The cable's presence is the pair read above. */
#include "usbport.h"

const usb_port *plat_usb_port(void)
{
	static const usb_port port = { false, NULL, 0 };

	return &port;
}

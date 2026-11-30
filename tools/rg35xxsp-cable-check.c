/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's cable, from the board's two facts to the three ways the
 * launcher opens File Transfer over it:
 *
 *     make check-rg35xxsp-cable
 *
 * The probe is walked as the platform walks it (src/device/rg35xxsp_usb.h):
 * a computer's plug binds the gadget before any screen asks, a host's reset
 * is a computer, and a charger after 3 s is a charger with the probe let go.
 * The link is VBUS and usb0's carrier, so a computer is a link and a charger
 * is not. Then the actual decision functions: the empty home's A press
 * (eh_words, src/emptyhome.c), the MENU row (sys_menu_build, src/sys_menu.c)
 * and Developer Mode's gate (the same boolean, src/devmode_screen.c). No
 * SDL device, no renderer. */
#include "../src/device/rg35xxsp_usb.h"
#include "../src/emptyhome.h"
#include "../src/sys_menu.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

/* A computer on a data cable: VBUS, the gadget bound at the plug, then the
 * host resets it. Returns the cable link the platform would report. */
static bool computer(void)
{
	rg35xxsp_usb u = { 0 };
	bool bind = false, unbind = false;
	usb_peer p;

	p = rg35xxsp_usb_step(&u, true, false, 0, &bind, &unbind);
	ck(p == USB_PEER_NONE && bind && !unbind,
	   "a computer's plug binds the gadget before any screen asks");
	p = rg35xxsp_usb_step(&u, true, true, 500, &bind, &unbind);
	ck(p == USB_PEER_COMPUTER && !unbind,
	   "a host's reset is a computer, its probe binding kept for the link");
	ck(u.plug == RG35XXSP_PLUG_COMPUTER, "the probe stays a computer");
	return rg35xxsp_cable_attached(1, 1);        /* carrier and VBUS */
}

/* A charger: VBUS, no host ever resets the bound gadget. */
static bool charger(void)
{
	rg35xxsp_usb u = { 0 };
	bool bind = false, unbind = false;
	usb_peer p;

	(void)rg35xxsp_usb_step(&u, true, false, 0, &bind, &unbind);
	p = rg35xxsp_usb_step(&u, true, false, RG35XXSP_USB_PROBE_MS - 1, &bind, &unbind);
	ck(p == USB_PEER_NONE && !unbind, "a charger's probe still waits inside the 3 s");
	p = rg35xxsp_usb_step(&u, true, false, RG35XXSP_USB_PROBE_MS, &bind, &unbind);
	ck(p == USB_PEER_CHARGER && unbind,
	   "no reset in 3 s is a charger, and the probe's binding goes");
	return rg35xxsp_cable_attached(0, 1);        /* no carrier, VBUS */
}

int main(void)
{
	bool comp = computer(), chg = charger();
	eh_state s;
	eh_text t;
	char buf[64];
	sys_ui u;
	menu_row rows[MENU_MAX_ROWS];
	menu_bufs b;
	const char *heading;

	ck(comp, "a computer: carrier and VBUS -> the cable link is on");
	ck(!chg, "a charger: VBUS without carrier -> the cable link is off");
	ck(!rg35xxsp_cable_attached(0, 0) && !rg35xxsp_cable_attached(-1, 1),
	   "no cable, or a reading that is not there, is no link");

	/* The empty home's A press: g_eh.ok[EH_USB] is this link
	 * (src/shelf_draw.c, eh_poll); A refuses when it is false. The SP's
	 * port is its own (usb_shared_port false: no adapter to unplug). */
	memset(&s, 0, sizeof s);
	s.shared_port = false;
	snprintf(s.cable_addr, sizeof s.cable_addr, "%s", "10.42.0.1");
	s.ok[EH_USB] = comp;
	eh_words(&s, EH_USB, &t, buf, sizeof buf);
	ck(!t.why && !strcmp(t.step[1], "Press A"),
	   "empty home, a computer: A opens USB File Transfer");
	s.ok[EH_USB] = chg;
	eh_words(&s, EH_USB, &t, buf, sizeof buf);
	ck(t.why && !strcmp(t.why, "Plug into a computer first."),
	   "empty home, a charger: A is refused, the computer is not there");

	/* MENU's File Transfer row: u.cable_xfer is xfer_link_up(), which is
	 * plat_cable_link (src/main.c), so the same boolean. */
	memset(&u, 0, sizeof u);
	u.tab = PT_TABS;
	u.cable_xfer = comp;
	sys_menu_build(&u, rows, &b, &heading);
	ck(!strcmp(rows[PM_XFER].label, "USB File Transfer"),
	   "MENU, a computer: the row is USB File Transfer");
	memset(&u, 0, sizeof u);
	u.tab = PT_TABS;
	u.cable_xfer = chg;
	sys_menu_build(&u, rows, &b, &heading);
	ck(!strcmp(rows[PM_XFER].label, "Wi-Fi File Transfer"),
	   "MENU, a charger: the cable row is not offered");

	/* Developer Mode's SSH over the cable: its gate is
	 * `if (!plat_cable_link(...)) return;` (src/devmode_screen.c), the
	 * same boolean, so open for a computer and refused for a charger. */
	ck(comp && !chg, "Developer Mode's cable SSH: open for a computer, refused for a charger");

	if (fails) return 1;
	puts("ok: the SP's cable reaches File Transfer at a computer, not at a charger");
	return 0;
}

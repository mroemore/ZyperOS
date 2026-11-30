/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's cable, from the board's real files to the three ways the
 * launcher opens File Transfer over it:
 *
 *     make check-rg35xxsp-cable
 *
 * No hand-fed booleans: src/device/rg35xxsp_usb.c is linked as it is, its
 * paths pointed at a stub sysfs tree here, and the probe is driven through
 * the real rg35xxsp_vbus_now() and rg35xxsp_host_seen(). The real
 * plat_cable_link() then feeds the empty home's A (eh_words,
 * src/emptyhome.c) and the MENU row (sys_menu_build, src/sys_menu.c), and
 * is the gate Developer Mode's cable SSH asks (src/devmode_screen.c; the
 * screen itself is the desktop stack and is not linked here). No SDL
 * device, no renderer. */
#include "../src/device/rg35xxsp_usb.h"
#include "../src/emptyhome.h"
#include "../src/sys_menu.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define SYS        "build-native/rg35xxsp-usb-sys"
#define SYS_ONLINE SYS "/online"
#define SYS_CARRIER SYS "/carrier"
#define SYS_UDC    SYS "/udc"
#define SYS_STATE  SYS_UDC "/5100000.usb/state"

static int fails;

static void ck(int cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static void stub_make(void)
{
	mkdir(SYS, 0700);
	mkdir(SYS_UDC, 0700);
	mkdir(SYS_UDC "/5100000.usb", 0700);
}

/* The stub as a computer from the board's point of view: VBUS, its link, and
 * the gadget's controller configured. */
static void stub_computer(void)
{
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "1\n");
	put(SYS_STATE, "configured\n");
}

/* A charger: VBUS, no carrier, the controller never past "not attached". */
static void stub_charger(void)
{
	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "0\n");
	put(SYS_STATE, "not attached\n");
}

/* A computer's plug, as the platform probes it: VBUS first, no host yet, then
 * the host resets and its link comes up. Returns what the real
 * plat_cable_link() says once the host is there. */
static bool computer(void)
{
	rg35xxsp_usb u = { 0 };
	bool bind = false, unbind = false;
	char addr[32] = "";
	usb_peer p;

	put(SYS_ONLINE, "1\n");
	put(SYS_CARRIER, "0\n");
	put(SYS_STATE, "not attached\n");
	p = rg35xxsp_usb_step(&u, rg35xxsp_vbus_now(), rg35xxsp_host_seen(), 0, &bind, &unbind);
	ck(p == USB_PEER_NONE && bind && !unbind,
	   "a computer's plug binds the gadget before any screen asks");
	ck(!plat_cable_link(NULL, 0), "and the link is not up before the host enumerates");
	put(SYS_STATE, "configured\n");
	p = rg35xxsp_usb_step(&u, rg35xxsp_vbus_now(), rg35xxsp_host_seen(), 500, &bind, &unbind);
	ck(p == USB_PEER_COMPUTER && !unbind,
	   "a host's reset is a computer, its probe binding kept for the link");
	put(SYS_CARRIER, "1\n");
	ck(plat_cable_link(addr, sizeof addr) && !strcmp(addr, "10.42.0.1"),
	   "the real plat_cable_link: carrier and VBUS -> 10.42.0.1");
	return plat_cable_link(NULL, 0);
}

/* A charger: VBUS, no host ever resets the bound gadget. */
static bool charger(void)
{
	rg35xxsp_usb u = { 0 };
	bool bind = false, unbind = false;
	usb_peer p;

	stub_charger();
	(void)rg35xxsp_usb_step(&u, rg35xxsp_vbus_now(), rg35xxsp_host_seen(), 0, &bind, &unbind);
	p = rg35xxsp_usb_step(&u, rg35xxsp_vbus_now(), rg35xxsp_host_seen(),
	                      RG35XXSP_USB_PROBE_MS - 1, &bind, &unbind);
	ck(p == USB_PEER_NONE && !unbind, "a charger's probe still waits inside the 3 s");
	p = rg35xxsp_usb_step(&u, rg35xxsp_vbus_now(), rg35xxsp_host_seen(),
	                      RG35XXSP_USB_PROBE_MS, &bind, &unbind);
	ck(p == USB_PEER_CHARGER && unbind,
	   "no reset in 3 s is a charger, and the probe's binding goes");
	ck(!plat_cable_link(NULL, 0), "the real plat_cable_link: VBUS without carrier -> no link");
	return plat_cable_link(NULL, 0);
}

int main(void)
{
	bool comp, chg;
	eh_state s;
	eh_text t;
	char buf[64];
	sys_ui u;
	menu_row rows[MENU_MAX_ROWS];
	menu_bufs b;
	const char *heading;

	stub_make();
	rg35xxsp_usb_paths(SYS_CARRIER, SYS_ONLINE, SYS_UDC);

	comp = computer();
	chg = charger();
	stub_make();                                   /* no cable: neither file says 1 */
	put(SYS_ONLINE, "0\n");
	put(SYS_CARRIER, "0\n");
	put(SYS_STATE, "not attached\n");
	ck(!plat_cable_link(NULL, 0), "no cable: the real link is off");
	ck(comp && !chg, "a computer is a link and a charger is not");

	/* The empty home's A press: g_eh.ok[EH_USB] is plat_cable_link
	 * (src/shelf_draw.c, eh_poll); A refuses when it is false. The SP's port
	 * is its own (usb_shared_port false: no adapter to unplug). */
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
	 * plat_cable_link (src/main.c), so the same bool from the real read. */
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
	 * `if (!plat_cable_link(...)) return;` (src/devmode_screen.c), asked
	 * here of the real function with each stub. */
	stub_computer();
	ck(plat_cable_link(NULL, 0), "Developer Mode's cable SSH gate: open at a computer");
	stub_charger();
	ck(!plat_cable_link(NULL, 0), "Developer Mode's cable SSH gate: refused at a charger");

	if (fails) return 1;
	puts("ok: the SP's cable reaches File Transfer at a computer, not at a charger");
	return 0;
}

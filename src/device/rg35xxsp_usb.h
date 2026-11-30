/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_USB_H
#define ZYPEROS_RG35XXSP_USB_H

/* The Anbernic RG35XX SP's USB-C cable, told apart the way the Brick's is:
 *
 * - the AXP717's VBUS (`axp20x-usb/online`, 1 while the port has power) says
 *   a cable is in, a charger or a computer;
 * - the only tell of a computer is that it resets and configures a device, so
 *   the gadget is bound as soon as VBUS appears (not when File Transfer opens:
 *   the shelf asks about the cable before any screen is opened) and a host's
 *   reset, address or configuration in RG35XXSP_USB_PROBE_MS is a computer.
 *   No reset is a charger, and the probe lets go.
 *
 * Binding on VBUS is what makes `usb0`'s carrier appear when a computer
 * enumerates, so the cable link below can be VBUS and carrier: a wall charger
 * gives VBUS without carrier, a computer gives both.
 *
 * `rg35xxsp_usb_step` is the probe's state machine, pure, so the device check
 * can walk it and the screen checks can ask the same answer. `link_on` is
 * what usblink asked through plat_usb_link, never the probe's own binding:
 * usblink's "let it go" must not end a probe before the host has had its
 * time. No SDL. */
#include <stdbool.h>
#include <stddef.h>

#include "../usbpeer.h"

/* How long a bound gadget waits for a host to reset and configure it: the
 * Brick's 3 s (src/device/brick.c, USB_PROBE_MS), not measured on this
 * board. A host slower than that is read as a charger and the probe's
 * binding dropped; a steady plug is not a new VBUS edge, so it stays
 * "charger" until the cable comes out and in again. A tester with a slow hub
 * is what would move this. */
#define RG35XXSP_USB_PROBE_MS 3000u

enum { RG35XXSP_PLUG_OUT, RG35XXSP_PLUG_PROBING, RG35XXSP_PLUG_COMPUTER, RG35XXSP_PLUG_CHARGER };

typedef struct {
	int      plug;      /* RG35XXSP_PLUG_* */
	unsigned t0;        /* when this plug began, ms */
	bool     link_on;    /* what usblink asked: plat_usb_link's answer */
} rg35xxsp_usb;

/* The next look: vbus from the AXP717, host_seen from the gadget
 * controller's state, now in ms. Returns the peer to report; *bind and
 * *unbind ask for the gadget, at most one. */
static inline usb_peer rg35xxsp_usb_step(rg35xxsp_usb *u, bool vbus, bool host_seen,
                                         unsigned now, bool *bind, bool *unbind)
{
	*bind = *unbind = false;
	if (!vbus) {
		/* Out: the probe's binding goes; usblink's own is its to let go */
		if (u->plug != RG35XXSP_PLUG_OUT && !u->link_on) *unbind = true;
		u->plug = RG35XXSP_PLUG_OUT;
		return USB_PEER_NONE;
	}
	switch (u->plug) {
	case RG35XXSP_PLUG_OUT:
		/* A new plug, or the cable already in at the start: probed */
		u->t0 = now;
		u->plug = RG35XXSP_PLUG_PROBING;
		*bind = true;
		return USB_PEER_NONE;
	case RG35XXSP_PLUG_PROBING:
		if (host_seen) {
			u->plug = RG35XXSP_PLUG_COMPUTER;
			return USB_PEER_COMPUTER;
		}
		if (now - u->t0 < RG35XXSP_USB_PROBE_MS) return USB_PEER_NONE;
		u->plug = RG35XXSP_PLUG_CHARGER;
		if (!u->link_on) *unbind = true;
		return USB_PEER_CHARGER;
	case RG35XXSP_PLUG_COMPUTER:
		return USB_PEER_COMPUTER;
	default:
		return USB_PEER_CHARGER;
	}
}

/* A computer on the cable, from the two facts the board gives: usb0's
 * carrier (the NCM gadget bound and the computer's link up) and the AXP717's
 * VBUS. The readings as read: 1 is 1, 0 is 0, -1 no file. */
static inline bool rg35xxsp_cable_attached(int carrier, int online)
{
	return carrier == 1 && online == 1;
}

/* The board's real files, and this device's plat_cable_link: in
 * src/device/rg35xxsp_usb.c, so the check links the code the launcher runs
 * rather than a copy. `rg35xxsp_usb_paths` is the check's stub tree (NULL
 * leaves a path as it is); the launcher never calls it. */
void rg35xxsp_usb_paths(const char *carrier, const char *online, const char *udc);
bool rg35xxsp_vbus_now(void);
bool rg35xxsp_host_seen(void);
bool rg35xxsp_cable_attached_now(void);
bool plat_cable_link(char *addr, size_t n);

#endif

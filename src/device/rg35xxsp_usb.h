/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_USB_H
#define ZYPEROS_RG35XXSP_USB_H

/* Whether a computer is on the RG35XX SP's USB-C cable, from the two facts
 * its board gives: usb0's carrier (the NCM gadget bound and the computer's
 * link up) and the AXP717's VBUS (axp20x-usb/online, 1 while the port has
 * power). A charger gives VBUS and no carrier; no cable gives neither.
 *
 * The SP has no usb_role switch for pixel2.c's answer to read, so that
 * answer was "a cable" with nothing plugged in. This is the Brick's pair
 * (src/device/brick.c's plat_cable_link: usb0's carrier and its AXP's
 * online), read through a pure function the device check can hold.
 *
 * The readings as read: 1 is 1, 0 is 0, -1 no file. No SDL. */
#include <stdbool.h>

static inline bool rg35xxsp_cable_attached(int carrier, int online)
{
	return carrier == 1 && online == 1;
}

#endif

/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's USB-C cable, as the board states it (rg35xxsp_usb.h): the
 * AXP717's VBUS, the gadget controller's state, and this device's
 * plat_cable_link. No SDL, so check-rg35xxsp-cable links this file and calls
 * the same functions the launcher runs, against a stub sysfs tree. */
#include "rg35xxsp_usb.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CABLE_ADDR     "10.42.0.1"
#define CABLE_CARRIER  "/sys/class/net/usb0/carrier"
#define CABLE_ONLINE   "/sys/class/power_supply/axp20x-usb/online"
#define CABLE_UDC_DIR  "/sys/class/udc"

static const char *carrier_path = CABLE_CARRIER;
static const char *online_path  = CABLE_ONLINE;
static const char *udc_dir      = CABLE_UDC_DIR;

/* The check's stub tree. NULL leaves the real path; the launcher never asks. */
void rg35xxsp_usb_paths(const char *carrier, const char *online, const char *udc)
{
	if (carrier) carrier_path = carrier;
	if (online) online_path = online;
	if (udc) udc_dir = udc;
}

/* A small file's first number, -1 without it (a name of its own: pixel2.c's
 * read_int is in the same translation unit when rg35xxsp.c includes this) */
static int usb_read_int(const char *path)
{
	char buf[16];
	ssize_t n;
	int fd;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return -1;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = 0;
	return atoi(buf);
}

/* The AXP717's VBUS: 1 while the port has power */
bool rg35xxsp_vbus_now(void)
{
	return usb_read_int(online_path) == 1;
}

/* A host past "not attached": a reset, an address or a configuration in
 * whichever controller the board's UDC class names (the SP's is musb). The
 * Brick reads its one controller by path; this one is not known by name, so
 * every UDC is looked at. */
bool rg35xxsp_host_seen(void)
{
	DIR *d = opendir(udc_dir);
	struct dirent *e;
	bool seen = false;

	while (d && !seen && (e = readdir(d))) {
		char path[300], st[24] = "";
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "%s/%s/state", udc_dir, e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		if (read(fd, st, sizeof st - 1) < 0) st[0] = '\0';
		close(fd);
		seen = !strncmp(st, "default", 7) || !strncmp(st, "addressed", 9) ||
		       !strncmp(st, "configured", 10);
	}
	if (d) closedir(d);
	return seen;
}

/* A computer on the cable: usb0's carrier (the gadget bound and the
 * computer's link up) and the AXP717's VBUS. A charger gives the power and
 * never the carrier. */
bool rg35xxsp_cable_attached_now(void)
{
	return rg35xxsp_cable_attached(usb_read_int(carrier_path), usb_read_int(online_path));
}

/* Files over the cable: the address plastron's S40usbgadget gives usb0 and
 * udhcpd hands the computer beside (10.42.0.1/30). */
bool plat_cable_link(char *addr, size_t n)
{
	if (!rg35xxsp_cable_attached_now()) return false;
	if (addr && n) snprintf(addr, n, "%s", CABLE_ADDR);
	return true;
}

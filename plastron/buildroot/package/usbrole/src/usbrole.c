/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbrole: the USB port is a host while something that wants power is
 * plugged into it, and a device otherwise.
 *
 * The Pixel 2's one USB-C port is both: a device to a computer (charging, and
 * the networking development runs over) and a host to a USB-C DAC. The USB
 * PHY tells them apart by the ID pin and reports it as its extcon's USB-HOST
 * cable, but nothing in the kernel acts on it: the dwc2 controller takes its
 * role from the role switch. This sets the role from the pin, once at startup
 * and then on every change, as ROCKNIX does on this device. It sleeps on the
 * kernel's uevents in between.
 *
 * It asks for host only while USB-HOST reads 1, so the port never supplies
 * power while a computer or a charger is powering it, which ROCKNIX warns can
 * damage the board. And the pin is not enough on its own: plugged into a
 * computer by a USB-C cable, it read 1 for a moment as the plug settled, and
 * the port went host for 4 to 10 seconds with the computer powering it, the
 * computer seeing nothing meanwhile (2026-11-05). And on 2026-11-10 it went
 * host with a Mac on the cable whose port had taken the sink side, and fed
 * it: such a Mac looks exactly like a DAC. When the port may be a host is
 * rule.c's. A plug that wants power and gives none is asked about by the
 * launcher (What did you plug in?: USB Accessory, or Computer), and only USB
 * Accessory for that plug makes it one, with every safety rule still
 * holding; or, with MENU > USB Accessories on Automatic, the plug having
 * waited UR_SETTLE_MS under the same rules (a computer that shows up on the
 * bus then ends it at once).
 *
 * The launcher and usbrole meet in /run/usbrole, root's alone (0700, made
 * and checked here): usbrole writes "state" (the plug's number, whether it
 * may be asked about, the readings, whether a computer showed up during the
 * plug, the role and the setting), and the launcher writes "host" with the
 * plug's number for USB Accessory, which usbrole reads once and deletes, and
 * "mode" ("auto" or "ask") for the setting. usbrole stays the only writer of
 * the role.
 *
 * And when a DAC's sound card appears, it turns the DAC's own playback volume
 * to full: the volume the player moves is a software one in front of it
 * (asound.conf's pcm.usb), the same for every DAC.
 *
 * Or one role for good, where the port has no pin to follow: ROLE=device or
 * ROLE=host in /etc/default/usbrole (a board's rootfs-overlay, which says
 * why). Nothing is asked about then, and the rest below works as ever. A
 * port that is a host for good yields to the launcher while it holds the
 * port for a computer (DEVICE_FILE, its process id: the launcher's
 * src/usbport.h), and stays a device after while a computer's session is
 * on the cable (rule.c, ur_fixed_want).
 *
 * And it loads the driver for anything plugged in that has one as a module,
 * by the alias the kernel gives the device, as udev would: a USB Wi-Fi
 * adapter's, whose driver and wireless stack are modules so a boot without
 * one starts none of it. Everything else here is built in, and modprobe
 * finds nothing to load for it.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/netlink.h>
#include <poll.h>
#include <signal.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "rule.h"

/* Room for a directory name of the most a name can be, 255 */
static char host_state[320];   /* the USB-HOST cable's state file */
static char ext_state[320];    /* its extcon's every cable: SDP=1, CDP=0, ... */
static char role_file[320];    /* the role switch */
#define RUN_DIR    "/run/usbrole"
#define STATE_FILE RUN_DIR "/state"
#define HOST_FILE  RUN_DIR "/host"
#define DEVICE_FILE RUN_DIR "/device"  /* the launcher holds the port for a computer */
#define MODE_FILE  RUN_DIR "/mode"
static int run_ok;             /* RUN_DIR is root's own directory */
static const char *fixed_role; /* "host" or "device" for good, or NULL */
#define DEFAULTS   "/etc/default/usbrole"
/* Power coming in from the other end: a computer or a charger */
#define VBUS_IN "/sys/class/power_supply/rk817-charger/online"

static void log_to_kernel(const char *text)
{
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		if (write(fd, text, strlen(text)) < 0) { /* nowhere to say so */ }
		close(fd);
	}
}

static int read_line(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0)
		return -1;
	got = read(fd, out, n - 1);
	close(fd);
	if (got < 0)
		return -1;
	out[got] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return 0;
}

/* The USB-HOST cable, among every extcon's cables, and the role switch */
static int find_files(void)
{
	DIR *d;
	struct dirent *e;

	if ((d = opendir("/sys/class/extcon"))) {
		while ((e = readdir(d)) && !host_state[0]) {
			for (int i = 0; i < 16; i++) {
				char path[320], name[32];

				snprintf(path, sizeof path, "/sys/class/extcon/%s/cable.%d/name",
				         e->d_name, i);
				if (read_line(path, name, sizeof name) < 0)
					break;
				if (strcmp(name, "USB-HOST"))
					continue;
				snprintf(host_state, sizeof host_state,
				         "/sys/class/extcon/%s/cable.%d/state", e->d_name, i);
				snprintf(ext_state, sizeof ext_state,
				         "/sys/class/extcon/%s/state", e->d_name);
				break;
			}
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/usb_role"))) {
		while ((e = readdir(d)) && !role_file[0]) {
			if (e->d_name[0] == '.')
				continue;
			snprintf(role_file, sizeof role_file, "/sys/class/usb_role/%s/role",
			         e->d_name);
		}
		closedir(d);
	}
	return (host_state[0] || fixed_role) && role_file[0] ? 0 : -1;
}

/* DEFAULTS' text, kept for the board's diagnostics (log_facts) */
static char defaults[4096];

/* ROLE=host or ROLE=device in DEFAULTS, a line of its own (rule.c) */
static const char *read_fixed(void)
{
	ssize_t got;
	int fd = open(DEFAULTS, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return NULL;
	got = read(fd, defaults, sizeof defaults - 1);
	close(fd);
	defaults[got > 0 ? got : 0] = '\0';
	return ur_fixed_role(defaults);
}

static unsigned now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000);
}

/* A computer on the bus as a USB device: a Mac whose port took the device
 * side, "Product: Mac" by Apple (2026-11-10). Only there while host. */
static int computer_on_bus(void)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;
	int found = 0;

	if (!d)
		return 0;
	while (!found && (e = readdir(d))) {
		char path[320], v[16], p[64];

		if (e->d_name[0] == '.' || !strncmp(e->d_name, "usb", 3) || strchr(e->d_name, ':'))
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
		if (read_line(path, v, sizeof v) < 0 || strcmp(v, "05ac"))
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/product", e->d_name);
		found = read_line(path, p, sizeof p) == 0 && !strcmp(p, "Mac");
	}
	closedir(d);
	return found;
}

static ur_state rule;
static void read_mode(void);

/* RUN_DIR made, or found, and checked to be root's own directory and no
 * link: else nothing is written or read there, and no plug can be powered */
static void run_dir(void)
{
	struct stat st;

	if (mkdir(RUN_DIR, 0700) < 0 && errno != EEXIST)
		return;
	if (lstat(RUN_DIR, &st) < 0 || !S_ISDIR(st.st_mode) || st.st_uid != 0 ||
	    (st.st_mode & 0077)) {
		log_to_kernel("usbrole: " RUN_DIR " is not root's own: no plug can be powered\n");
		return;
	}
	unlink(HOST_FILE);             /* a request from before this start */
	/* Not the launcher's hold (DEVICE_FILE): init restarting usbrole while
	 * File Transfer holds the port must leave it held. A hold whose launcher
	 * is gone holds nothing (device_asked), and the next launcher drops
	 * what the last one left at its start (src/usbport.h, usbport_reset). */
	run_ok = 1;
	read_mode();                   /* the setting the launcher left, if any */
}

/* The state for the launcher, when it changed: written beside and renamed,
 * so it is read whole */
static void write_state(const ur_sense *in, const char *role)
{
	static char last[128];
	char line[128];
	int fd, n;

	if (!run_ok)
		return;
	n = snprintf(line, sizeof line, "plug=%u ask=%d pin=%d vbus=%d computer=%d role=%s auto=%d paused=%d\n",
	             rule.plug, rule.can_ask, in->pin, in->vbus, rule.computer, role, rule.auto_mode, rule.paused);
	if (n <= 0 || !strcmp(line, last))
		return;
	fd = open(STATE_FILE ".new", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0)
		return;
	if (write(fd, line, (size_t)n) == n && rename(STATE_FILE ".new", STATE_FILE) == 0)
		snprintf(last, sizeof last, "%s", line);
	close(fd);
}

/* The setting, as the launcher keeps it (MENU > USB Accessories): "auto" in
 * MODE_FILE is Automatic, anything else (or none) is Ask. Read whenever it is
 * written; a regular file of root's, a few bytes, as the request is. */
static void read_mode(void)
{
	char text[16] = "";
	struct stat st;
	ssize_t got;
	int fd, was = rule.auto_mode;

	if (!run_ok)
		return;
	fd = open(MODE_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) { rule.auto_mode = 0; return; }
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		rule.auto_mode = 0;
		return;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	if (got < 0) got = 0;
	text[got] = '\0';
	rule.auto_mode = !strncmp(text, "auto", 4);
	if (rule.auto_mode != was)
		log_to_kernel(rule.auto_mode ? "usbrole: accessories powered automatically\n"
		                             : "usbrole: accessories asked about\n");
}

/* The launcher's USB Accessory: the plug's number in HOST_FILE, read once
 * (a regular file of root's, a few bytes) and deleted */
static void read_request(void)
{
	char text[32];
	struct stat st;
	ssize_t got;
	unsigned plug;
	int fd;

	if (!run_ok)
		return;
	fd = open(HOST_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		unlink(HOST_FILE);
		return;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	unlink(HOST_FILE);
	if (got <= 0)
		return;
	text[got] = '\0';
	plug = (unsigned)strtoul(text, NULL, 10);
	log_to_kernel(ur_grant(&rule, plug) ? "usbrole: power it, as the player said\n"
	                                    : "usbrole: a request for a plug that cannot have power now\n");
}

/* With one role for good (the R36S's, whose port has no pin to follow),
 * what the port's other readings say, into the kernel's log at the start and
 * whenever one changes (looked at on each USB or power event, and every
 * FACTS_MS): every power supply's online and uevent (its moving values left
 * out, rule.c), the role switch, each extcon's cables, the USB controller's
 * own registers where debugfs has them, each gadget controller's state (a
 * computer's session: "configured"), and the USB devices on the bus. What a
 * rule for that port can be built from: whether a computer's power reaches
 * anything the system can read (Tarik's R36S, 2026-11-28). Nothing written
 * to any of them. Each second since test.3, whose logs had none of it from
 * the session the cable went in: the card's log now follows the kernel's
 * (sd/r36s/device.sh), with the kernel's time on each line. A USB supply's
 * voltage_avg in words too (the RK817's VUSB ADC: 5.0 V in test.3 with
 * online 0, the RK817 feeding the pin itself), and the controller's
 * registers in words (rule.c, ur_dwc2_line). */
#define FACTS_MS 1000u
/* A sysfs file's text, its line ends as spaces, or "-" */
static void read_flat(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = fd >= 0 ? read(fd, out, n - 1) : -1;

	if (fd >= 0) close(fd);
	if (got <= 0) { snprintf(out, n, "-"); return; }
	out[got] = '\0';
	while (got > 0 && (out[got - 1] == '\n' || out[got - 1] == ' ')) out[--got] = '\0';
	for (char *c = out; *c; c++) if (*c == '\n') *c = ' ';
}

/* A regdump file in words (rule.c), "-" unreadable. The whole dump: every
 * endpoint's and host channel's registers come before HPRT0 */
static void regdump_line(const char *path, char *out, size_t n)
{
	static char dump[32768];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = 0, k;

	if (fd < 0) { snprintf(out, n, "-"); return; }
	while (got < (ssize_t)sizeof dump - 1 && (k = read(fd, dump + got, sizeof dump - 1 - got)) > 0)
		got += k;
	close(fd);
	dump[got] = '\0';
	ur_dwc2_line(dump, out, n);
}

/* Once a start, with one role for good, the first time the port is a device
 * with the gadget bound and no computer on it yet: the controller's pull-up
 * taken off for a tenth of a second and the D+ D- lines read. Nothing pulls them up but a device's upstream port: a hub
 * between the port and the controller (dArkOSen's KERNEL/
 * USB_Gadget_Mass_Storage.md: some boards with Wi-Fi have one, and a hub
 * cannot pass a gadget to a computer), powered, shows as D+ high; a
 * computer's port (its pull-downs) or nothing shows both low. */
static int line_probe(void)
{
	DIR *d, *g;
	struct dirent *e, *u;
	char path[320], words[700], line[800];
	int ran = 0;

	if (!fixed_role || !(d = opendir("/sys/class/udc")))
		return 0;
	while ((e = readdir(d))) {
		const char *k;
		int fd;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/soft_connect", e->d_name);
		if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) continue;
		if (write(fd, "disconnect", 10) != 10) {
			close(fd);
			continue;            /* no gadget bound yet: the next look */
		}
		usleep(100000);
		words[0] = '\0';
		if ((g = opendir("/sys/kernel/debug/usb"))) {
			while ((u = readdir(g)))
				if (u->d_name[0] != '.' && strstr(u->d_name, e->d_name)) {
					char rp[320];

					snprintf(rp, sizeof rp, "/sys/kernel/debug/usb/%s/regdump", u->d_name);
					regdump_line(rp, words, sizeof words);
				}
			closedir(g);
		}
		if (write(fd, "connect", 7) != 7) { /* said by the facts that follow */ }
		close(fd);
		/* the device side's part alone: the host port's lines follow it */
		k = strstr(words, "device side");
		{
			char *semi = k ? strchr(k, ';') : NULL;

			if (semi) *semi = '\0';
		}
		snprintf(line, sizeof line, "usbrole: the line probe, %s's pull-up off: %s: %s\n", e->d_name,
		         !k ? "the lines unreadable" : strstr(k, "D+ 1") ? "D+ high, something pulls it up "
		         "(a powered hub's or a device's upstream port on the lines)"
		         : "D+ low (nothing pulls it up: no powered hub on the lines)", words[0] ? words : "-");
		log_to_kernel(line);
		ran = 1;
	}
	closedir(d);
	return ran;
}

/* A board's own diagnostics, named in its DEFAULTS (rule.c, ur_default):
 *
 * - FACTS_REGULATORS, regulators by their names, each one's state, voltage
 *   and users (/sys/class/regulator): the R36S's vcc_host, the OTG port's
 *   5 V as the controller's vbus-supply, usb_midu, the RK817's boost, and
 *   otg_switch, the RK817's switch out of its charger input (the DC side);
 * - FACTS_PX30_USB2PHY, the RK3326's USB2 PHY's GRF base: its OTG port's
 *   status and control registers (rule.c, ur_usb2phy_line), read through
 *   /dev/mem, read-only. The R36S's device tree leaves that port disabled,
 *   so no driver reads its ID pin or its B-valid there; the kernel's PHY
 *   driver reads the same status register for the host port every minute,
 *   so reading it is safe.
 *
 * What test.6 asks of the R36S's port (2026-11-29): whether its 5 V reaches
 * the regulators that feed it, and whether the PHY sees its ID pin, its 5 V
 * and its lines move at a plug. Nothing written to any of them. */
static const volatile unsigned *phy_grf; /* the GRF page, mapped once */
static int phy_grf_tried;
static char phy_grf_why[96];             /* why it is not, for the facts */

static void phy_grf_map(void)
{
	char v[32];
	unsigned long base;
	long page = sysconf(_SC_PAGESIZE);
	void *m;
	int fd;

	if (phy_grf_tried) return;
	phy_grf_tried = 1;
	if (!ur_default(defaults, "FACTS_PX30_USB2PHY", v, sizeof v) || page <= 0)
		return;
	base = strtoul(v, NULL, 0);
	if (!base || (base & ((unsigned long)page - 1))) {
		snprintf(phy_grf_why, sizeof phy_grf_why, "unread (%.32s is not a page's start)", v);
		return;
	}
	if ((fd = open("/dev/mem", O_RDONLY | O_SYNC | O_CLOEXEC)) < 0) {
		snprintf(phy_grf_why, sizeof phy_grf_why, "unread (/dev/mem: %s)", strerror(errno));
		return;
	}
	m = mmap(NULL, (size_t)page, PROT_READ, MAP_SHARED, fd, (off_t)base);
	if (m == MAP_FAILED)
		snprintf(phy_grf_why, sizeof phy_grf_why, "unread (its mapping: %s)", strerror(errno));
	else
		phy_grf = m;
	close(fd);
}

/* The named regulator's facts in words, "-" when it is not found */
static void regulator_words(const char *name, char *out, size_t n)
{
	DIR *d = opendir("/sys/class/regulator");
	struct dirent *e;

	snprintf(out, n, "-");
	while (d && (e = readdir(d))) {
		char path[320], got[64], st[32], uv[32], us[16];

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/name", e->d_name);
		if (read_line(path, got, sizeof got) < 0 || strcmp(got, name)) continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/state", e->d_name);
		int has_st = read_line(path, st, sizeof st) == 0;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/microvolts", e->d_name);
		int has_uv = read_line(path, uv, sizeof uv) == 0;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/num_users", e->d_name);
		int has_us = read_line(path, us, sizeof us) == 0;

		ur_regulator_line(has_st ? st : NULL, has_uv ? uv : NULL, has_us ? us : NULL, out, n);
		break;
	}
	if (d) closedir(d);
}

/* Each second for FACTS_BURST_MS after the role is set, or after a USB
 * device or the gadget controller comes or goes, the facts said even when
 * none changed: a plug's first
 * seconds, where a line or a session can come and go between two changes */
#define FACTS_BURST_MS 10000u
static unsigned burst_until, burst_said;
static void facts_burst(void)
{
	burst_until = now_ms() + FACTS_BURST_MS;
	burst_said = now_ms() - FACTS_MS;
}

static void log_facts(void)
{
	static char last[4096];
	static int said;
	int each = (int)(burst_until - now_ms()) > 0 && now_ms() - burst_said >= FACTS_MS - 50;
	char all[4096] = "", path[320], v[512], line[700];
	size_t used = 0;
	DIR *d;
	struct dirent *e;

#define ADD(what, text) do { \
	int k_ = snprintf(all + used, sizeof all - used, "%s: %s\n", (what), (text)); \
	if (k_ > 0 && (size_t)k_ < sizeof all - used) used += (size_t)k_; \
} while (0)
	read_flat(role_file, v, sizeof v);
	ADD("role", v);
	if ((d = opendir("/sys/class/power_supply"))) {
		while ((e = readdir(d))) {
			char ue[2048];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/power_supply/%s/online", e->d_name);
			read_flat(path, v, 16);
			snprintf(path, sizeof path, "/sys/class/power_supply/%s/uevent", e->d_name);
			{
				int fd = open(path, O_RDONLY | O_CLOEXEC);
				ssize_t got = fd >= 0 ? read(fd, ue, sizeof ue - 1) : -1;

				if (fd >= 0) close(fd);
				ue[got > 0 ? got : 0] = '\0';
			}
			{
				char flat[400], what[300], uv[32];

				ur_uevent_line(ue, flat, sizeof flat);
				/* a USB input's power in words: the only reading of VBUS
				 * the R36S has, the RK817's VUSB */
				if (strstr(ue, "POWER_SUPPLY_TYPE=USB")) {
					snprintf(path, sizeof path, "/sys/class/power_supply/%s/voltage_avg", e->d_name);
					read_flat(path, uv, sizeof uv);
					snprintf(what, sizeof what, "supply %.40s online=%.8s in=%s", e->d_name, v,
					         ur_vbus_words(uv[0] == '-' ? -1 : strtol(uv, NULL, 10)));
				} else {
					snprintf(what, sizeof what, "supply %.40s online=%.8s", e->d_name, v);
				}
				ADD(what, flat);
			}
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/extcon"))) {
		while ((e = readdir(d))) {
			char what[300];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/extcon/%s/state", e->d_name);
			read_flat(path, v, sizeof v);
			snprintf(what, sizeof what, "extcon %.40s", e->d_name);
			ADD(what, v);
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/udc"))) {
		while ((e = readdir(d))) {
			char st[64], sp[64], what[300];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
			read_flat(path, st, sizeof st);
			snprintf(path, sizeof path, "/sys/class/udc/%s/current_speed", e->d_name);
			read_flat(path, sp, sizeof sp);
			snprintf(what, sizeof what, "gadget controller %.40s", e->d_name);
			snprintf(v, sizeof v, "state %s, speed %s", st, sp);
			ADD(what, v);
		}
		closedir(d);
	}
	/* The DWC2's own registers (its debugfs regdump, where debugfs is
	 * mounted), in words (rule.c, ur_dwc2_line): the mode, the sessions and
	 * the ID it sees, the pull-up, the device side's state and lines, the
	 * host port's power and connection */
	if ((d = opendir("/sys/kernel/debug/usb"))) {
		while ((e = readdir(d))) {
			char what[300];

			if (e->d_name[0] == '.' || !strstr(e->d_name, ".usb")) continue;
			snprintf(path, sizeof path, "/sys/kernel/debug/usb/%s/regdump", e->d_name);
			snprintf(what, sizeof what, "controller %.40s", e->d_name);
			regdump_line(path, v, sizeof v);
			ADD(what, v);
		}
		closedir(d);
	}
	{
		char names[256], *tok, *save = NULL;

		if (ur_default(defaults, "FACTS_REGULATORS", names, sizeof names))
			for (tok = strtok_r(names, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
				char what[300];

				regulator_words(tok, v, sizeof v);
				snprintf(what, sizeof what, "regulator %.60s", tok);
				ADD(what, v);
			}
	}
	phy_grf_map();
	if (phy_grf) {
		ur_usb2phy_line((long)phy_grf[0x120 / 4], (long)phy_grf[0x100 / 4], v, sizeof v);
		ADD("PHY otg-port", v);
	} else if (phy_grf_why[0]) {
		ADD("PHY otg-port", phy_grf_why);
	}
	if ((d = opendir("/sys/bus/usb/devices"))) {
		while ((e = readdir(d))) {
			char vid[16], pid[16], prod[128], what[300];

			if (e->d_name[0] == '.' || strchr(e->d_name, ':')) continue;
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idVendor", e->d_name);
			read_flat(path, vid, sizeof vid);
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/idProduct", e->d_name);
			read_flat(path, pid, sizeof pid);
			snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/product", e->d_name);
			read_flat(path, prod, sizeof prod);
			snprintf(what, sizeof what, "usb device %.40s", e->d_name);
			snprintf(v, sizeof v, "%s:%s %s", vid, pid, prod);
			ADD(what, v);
		}
		closedir(d);
	}
#undef ADD
	if (said && !strcmp(all, last) && !each)
		return;
	if (each) burst_said = now_ms();
	log_to_kernel(!said ? "usbrole: the port's facts, at the start:\n"
	              : strcmp(all, last) ? "usbrole: the port's facts changed:\n"
	              : "usbrole: the port's facts, the same a second on (10 s after a role or a plug):\n");
	snprintf(last, sizeof last, "%s", all);
	said = 1;
	for (char *l = all, *nl; *l; l = nl + 1) {
		if (!(nl = strchr(l, '\n'))) break;
		*nl = '\0';
		snprintf(line, sizeof line, "usbrole:   %s\n", l);
		log_to_kernel(line);
	}
}

/* The first gadget controller's state, its line end off, "" unreadable */
static void udc_state(char *out, size_t n)
{
	DIR *d = opendir("/sys/class/udc");
	struct dirent *e;

	out[0] = '\0';
	while (d && !out[0] && (e = readdir(d))) {
		char path[320];

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
		if (read_line(path, out, n) < 0) out[0] = '\0';
	}
	if (d) closedir(d);
}

/* The launcher's hold (DEVICE_FILE): a regular file of root's, a few bytes,
 * its process id, which must still live: a launcher that stopped (a crash, a
 * restart) holds nothing, and its file goes */
static int device_asked(void)
{
	char text[32];
	struct stat st;
	ssize_t got;
	int fd;

	if (!run_ok)
		return 0;
	fd = open(DEVICE_FILE, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return 0;
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
	    st.st_size >= (off_t)sizeof text) {
		close(fd);
		unlink(DEVICE_FILE);
		return 0;
	}
	got = read(fd, text, sizeof text - 1);
	close(fd);
	text[got > 0 ? got : 0] = '\0';
	if (ur_request_held(text))
		return 1;
	unlink(DEVICE_FILE);
	log_to_kernel("usbrole: the launcher that held the port is gone: its hold let go\n");
	return 0;
}

/* The port's facts, rule.c's answer, and the role switch set to it. How
 * long until it wants to look again with no event, 0 for not. */
static unsigned follow_pin(void)
{
	char state[8], role[16], vbus[8], ext[256] = "";
	ur_sense in;
	const char *want;
	unsigned again;
	int fd;
	static unsigned said;   /* the plug last said to wait for an answer */

	if (read_line(role_file, role, sizeof role) < 0)
		return 0;
	if (fixed_role) {
		static int probed;
		char udc[32], line[200];
		const char *why;

		in = (ur_sense){ 0 };
		udc_state(udc, sizeof udc);
		want = ur_fixed_want(fixed_role, device_asked(), role, udc, &why);
		write_state(&in, want);
		if (strcmp(role, want) && (fd = open(role_file, O_WRONLY | O_CLOEXEC)) >= 0) {
			/* to device, the controller's driver turns its vbus-supply (the
			 * port's 5 V) off before the device role, its own order
			 * (dwc2's conn_id_status_change); to host, on again */
			if (write(fd, want, strlen(want)) > 0) {
				snprintf(line, sizeof line, "usbrole: %s: %s (the gadget controller %s)\n",
				         want, why, udc[0] ? udc : "-");
				log_to_kernel(line);
				snprintf(role, sizeof role, "%s", want);
				facts_burst();
			}
			close(fd);
		}
		/* the line probe once, on a device port with no computer yet */
		if (!probed && !strcmp(role, "device") && !strncmp(udc, "not attached", 12))
			probed = line_probe();
		log_facts();
		return FACTS_MS;
	}
	in.pin = read_line(host_state, state, sizeof state) < 0 ? -1 : !strcmp(state, "1");
	in.vbus = read_line(VBUS_IN, vbus, sizeof vbus) < 0 ? -1 : !strcmp(vbus, "1");
	/* Every cable of the PHY's extcon, one a line: its charger detection */
	in.charger = 0;
	if ((fd = open(ext_state, O_RDONLY | O_CLOEXEC)) >= 0) {
		ssize_t got = read(fd, ext, sizeof ext - 1);

		close(fd);
		ext[got > 0 ? got : 0] = '\0';
		in.charger = strstr(ext, "SDP=1") || strstr(ext, "CDP=1") || strstr(ext, "DCP=1");
	}
	in.computer = !strcmp(role, "host") && computer_on_bus();
	want = ur_decide(&rule, &in, now_ms(), &again) == UR_HOST ? "host" : "device";
	write_state(&in, want);
	if (rule.can_ask && said != rule.plug) {
		said = rule.plug;
		log_to_kernel(rule.auto_mode && !rule.paused ? "usbrole: a plug wants power: powered after its settle\n"
		              : rule.auto_mode ? "usbrole: a plug wants power: asked, since a computer was just here\n"
		              : "usbrole: a plug wants power: waiting for the player\n");
	}
	if (in.computer)
		log_to_kernel("usbrole: a computer on the bus: device until it is unplugged\n");
	if (!strcmp(role, want))
		return again;
	fd = open(role_file, O_WRONLY | O_CLOEXEC);
	if (fd < 0)
		return again;
	if (write(fd, want, strlen(want)) > 0)
		log_to_kernel(strcmp(want, "host") ?
		              "usbrole: device, nothing plugged in wants power\n" :
		              "usbrole: host, something plugged in wants power\n");
	close(fd);
	return again;
}

/* The output's controls, "... Playback Volume" and "... Playback Switch", at
 * full and on. Not a headset's microphone monitor or sidetone, which are
 * playback controls too: full there is the room in your ears, or feedback. */
static void dac_full(int card)
{
	struct snd_ctl_elem_id ids[64];
	struct snd_ctl_elem_list list = { .space = 64, .pids = ids };
	char path[32];
	int fd, set = 0;

	snprintf(path, sizeof path, "/dev/snd/controlC%d", card);
	if ((fd = open(path, O_RDWR | O_CLOEXEC)) < 0)
		return;
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0)
		list.used = 0;
	for (unsigned int i = 0; i < list.used; i++) {
		struct snd_ctl_elem_info info = { .id = ids[i] };
		struct snd_ctl_elem_value v = { .id = ids[i] };
		const char *name = (const char *)ids[i].name;
		int volume = strstr(name, "Playback Volume") != NULL;
		int on = strstr(name, "Playback Switch") != NULL;

		if ((!volume && !on) || strstr(name, "Mic") || strstr(name, "Sidetone") ||
		    strstr(name, "Monitor"))
			continue;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 ||
		    !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) ||
		    info.type != (volume ? SNDRV_CTL_ELEM_TYPE_INTEGER
		                         : SNDRV_CTL_ELEM_TYPE_BOOLEAN))
			continue;
		for (unsigned int c = 0; c < info.count && c < 128; c++)
			v.value.integer.value[c] = volume ? info.value.integer.max : 1;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) >= 0)
			set++;
	}
	close(fd);
	if (set) {
		char text[64];

		snprintf(text, sizeof text, "usbrole: card %d's playback at full\n", card);
		log_to_kernel(text);
	}
}

/* The driver for a device, by its alias ("usb:v0BDAp8179..."). Not waited
 * for: SIGCHLD is ignored, so nothing has to reap it. */
static void load_driver(const char *alias)
{
	if (strncmp(alias, "usb:", 4) || fork() != 0)
		return;
	execl("/sbin/modprobe", "modprobe", "-q", alias, (char *)NULL);
	_exit(127);
}

/* Devices plugged in before this started: the boot's own events came before
 * there was anyone to hear them */
static void load_present(void)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;

	if (!d)
		return;
	while ((e = readdir(d))) {
		char path[320], alias[256];

		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/modalias", e->d_name);
		if (read_line(path, alias, sizeof alias) == 0)
			load_driver(alias);
	}
	closedir(d);
}

int main(void)
{
	struct sockaddr_nl addr = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	char msg[4096];
	int sock;

	fixed_role = read_fixed();
	if (find_files() < 0) {
		log_to_kernel("usbrole: no USB-HOST cable or no role switch\n");
		/* init respawns us; don't spin */
		sleep(10);
		return 1;
	}
	sock = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
	if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof addr) < 0) {
		log_to_kernel("usbrole: can't listen for the kernel's events\n");
		sleep(10);
		return 1;
	}

	signal(SIGCHLD, SIG_IGN);
	run_dir();
	int watch = run_ok ? inotify_init1(IN_NONBLOCK | IN_CLOEXEC) : -1;

	if (watch >= 0 && inotify_add_watch(watch, RUN_DIR, IN_CLOSE_WRITE | IN_MOVED_TO | IN_DELETE) < 0) {
		close(watch);
		watch = -1;
	}
	/* The controller's registers for the facts (log_facts): debugfs, which
	 * only setuplog mounts, and only on a first start */
	if (fixed_role && access("/sys/kernel/debug/usb", F_OK) != 0 &&
	    mount("debugfs", "/sys/kernel/debug", "debugfs", 0, NULL) < 0) { /* the facts go without */ }
	unsigned again = follow_pin();
	/* A DAC already in, if init restarted us. Card 0 is the RK817. */
	for (int card = 1; card < 8; card++)
		dac_full(card);
	load_present();
	/* The PHY's extcon announces each change of its cables as a uevent:
	 * "change@/devices/.../extcon/extcon0". A sound card's controls arrive
	 * as "add@/devices/.../sound/card1/controlC1", the node already made. */
	for (;;) {
		struct pollfd p[2] = { { .fd = sock, .events = POLLIN }, { .fd = watch, .events = POLLIN } };
		ssize_t got;
		const char *last;
		int r;

		/* The grace running out: looked at again on time, events or not */
		r = poll(p, watch >= 0 ? 2 : 1, again ? (int)again : -1);
		if (r == 0) {
			again = follow_pin();
			continue;
		}
		/* The launcher's request, the moment it is written */
		if (watch >= 0 && (p[1].revents & POLLIN)) {
			char ev[1024];

			while (read(watch, ev, sizeof ev) > 0) {}
			read_mode();
			read_request();
			again = follow_pin();
		}
		if (!(p[0].revents & POLLIN))
			continue;
		got = recv(sock, msg, sizeof msg - 1, 0);
		if (got <= 0)
			continue;
		msg[got] = '\0';
		last = strrchr(msg, '/');
		/* The pin's cable, and the charger's input, which can settle
		 * after it */
		if (strstr(msg, "/extcon/") || strstr(msg, "/power_supply/") ||
		    strstr(msg, "/usb1/1-") || (fixed_role && (strstr(msg, "/udc/") || strstr(msg, "/usb")))) {
			/* a plug's first seconds said each second (log_facts) */
			if (fixed_role && (strstr(msg, "/usb1/1-") || strstr(msg, "/udc/")))
				facts_burst();
			again = follow_pin();
		}
		else if (!strncmp(msg, "add@", 4) && last && !strncmp(last, "/controlC", 9) &&
		         atoi(last + 9) > 0)
			dac_full(atoi(last + 9));
		/* The message's fields follow its header, each ended by a 0 */
		if (!strncmp(msg, "add@", 4))
			for (const char *f = msg + strlen(msg) + 1; f < msg + got; f += strlen(f) + 1)
				if (!strncmp(f, "MODALIAS=", 9))
					load_driver(f + 9);
	}
}

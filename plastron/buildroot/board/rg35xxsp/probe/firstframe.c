// firstframe: the boot's clock. It is the RG35XX SP's initramfs /rdinit when
// the card is a probe card (BR2_PACKAGE_RG35XXSP_ROOTSWITCH_PROBE, board/
// rg35xxsp/probe/README): the first userspace instruction the kernel runs
// stamps the monotonic time it starts, draws colour bars through the display
// engine, stamps the time SETCRTC returned, and then execs rootswitch
// (/rdinit-root), so the card still boots exactly as a normal one does.
//
// The two stamps are what the "kernel to /init" and "/init to first frame"
// segments of docs/devices/rg35xxsp.md are measured from, and they are
// CLOCK_MONOTONIC, which on Linux starts with the kernel: they line up with
// dmesg's [    0.xxx] prefixes, so the bootloader's end is the kernel's first
// line and the panel's first frame is a line in the same log.
//
// Lifted from the probe the port's bring-up used,
// ~/.tmp/opencode/rg35xxsp/firstframe.c: the DRM calls are that file's,
// unchanged, with its stderr line also written to /dev/kmsg (a probe card is
// read over the serial console or out of dmesg, and an initramfs has no shell
// to redirect it with), and with its stderr line's clock as the first stamp.
//
// Static, no libdrm, raw ioctls.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <libdrm/drm.h>
#include <libdrm/drm_mode.h>

/* Where shift_root leaves rootswitch, and what this execs when it is done. */
#define NEXT "/rdinit-root"

static int kmsg = -1;

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static double t0;

/* One line, to /dev/kmsg (so it is in dmesg, with the kernel's own stamps
 * beside it) and to stderr (the serial console). "zyper:" is the prefix the
 * unit's log and the deploy script grep for. */
static void log_line(const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (n < 0)
		return;
	if (n > (int)sizeof(buf) - 1)
		n = sizeof(buf) - 1;
	if (kmsg >= 0)
		(void)!write(kmsg, buf, n);
	(void)!write(2, buf, n);
}

static void stamp(const char *what)
{
	double t = now();

	log_line("zyper: %-22s t=%.3f (+%.3f)\n", what, t, t - t0);
}

/* Colour bars, sized from the mode we are given. */
static void paint(void *base, unsigned pitch, int w, int h)
{
	static const uint32_t bars[8] = {
		0xffffff, 0xffff00, 0x00ffff, 0x00ff00,
		0xff00ff, 0xff0000, 0x0000ff, 0x000000,
	};
	int b;

	for (b = 0; b < 8; b++) {
		int x0 = w * b / 8, x1 = w * (b + 1) / 8;
		int x, y;

		for (y = 0; y < h; y++) {
			uint32_t *row =
				(uint32_t *)((char *)base + (size_t)y * pitch);

			for (x = x0; x < x1; x++)
				row[x] = bars[b];
		}
	}
}

static void backlight(int on)
{
	int b = open("/sys/class/backlight/backlight/brightness",
		     O_WRONLY | O_CLOEXEC);

	if (b < 0) {
		log_line("zyper: backlight: %s\n", strerror(errno));
		return;
	}
	if (write(b, on ? "100" : "0", on ? 3 : 1) < 0)
		log_line("zyper: backlight write: %s\n", strerror(errno));
	close(b);
}

/* The display engine probes during the kernel's own boot, but its DRM client
 * finishes in a workqueue (the log shows the panel's modes read from
 * deferred_probe_work_func after "Run /init"): wait for card1 rather than
 * measure a NULL. The wait is not in either stamp - the frame's is taken when
 * SETCRTC returns - but a card that never gets it has no frame to time. */
static int open_card(int ms)
{
	int fd, waited;

	for (waited = 0; ; waited += 10) {
		fd = open("/dev/dri/card1", O_RDWR | O_CLOEXEC);
		if (fd >= 0)
			return fd;
		if (waited >= ms || errno != ENOENT)
			return -1;
		usleep(10 * 1000);
	}
}

int main(int argc, char **argv)
{
	int hold = argc > 1 ? atoi(argv[1]) : 0;
	struct drm_mode_card_res res;
	struct drm_mode_get_connector conn;
	struct drm_mode_get_encoder enc;
	struct drm_mode_create_dumb dumb = {0};
	struct drm_mode_map_dumb map = {0};
	struct drm_mode_fb_cmd fb = {0};
	struct drm_mode_crtc crtc = {0};
	uint32_t *crtcs = NULL, *conns = NULL, *encs = NULL, *fbs = NULL;
	uint32_t crtc_id = 0;
	int fd, i, ret = 1;
	void *buf;
	double ta, tb;

	/* The kernel mounts devtmpfs on /dev (CONFIG_DEVTMPFS_MOUNT); say so
	 * out loud if a future config stops.*/
	mkdir("/dev", 0755);
	mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
	kmsg = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	/* The first userspace instruction's clock: this is the segment the
	 * design's table calls "kernel to /init". */
	t0 = now();
	stamp("init start");

	fd = open_card(2000);
	if (fd < 0) {
		log_line("zyper: open card1: %s\n", strerror(errno));
		goto out;
	}
	stamp("card1 opened");
	backlight(1);
	stamp("backlight on");

	memset(&res, 0, sizeof(res));
	if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
		goto close;
	crtcs = calloc(res.count_crtcs ? res.count_crtcs : 1, 4);
	conns = calloc(res.count_connectors ? res.count_connectors : 1, 4);
	encs = calloc(res.count_encoders ? res.count_encoders : 1, 4);
	fbs = calloc(res.count_fbs ? res.count_fbs : 1, 4);
	if (!crtcs || !conns || !encs || !fbs)
		goto close;
	res.crtc_id_ptr = (uint64_t)(uintptr_t)crtcs;
	res.connector_id_ptr = (uint64_t)(uintptr_t)conns;
	res.encoder_id_ptr = (uint64_t)(uintptr_t)encs;
	res.fb_id_ptr = (uint64_t)(uintptr_t)fbs;
	if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
		goto close;
	stamp("resources");

	/* first connected connector that has a mode */
	for (i = 0; i < (int)res.count_connectors; i++) {
		memset(&conn, 0, sizeof(conn));
		conn.connector_id = conns[i];
		if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) < 0)
			continue;
		if (!conn.count_modes || conn.connection != 1)
			continue;
		break;
	}
	if (i == (int)res.count_connectors) {
		log_line("zyper: no connected connector with a mode\n");
		goto close;
	}
	stamp("connector found");

	/* mode list, then take the first */
	{
		/* the kernel rejects a second GETCONNECTOR whose counts and
		 * pointers disagree, so satisfy every array it reports */
		struct drm_mode_modeinfo *modes =
			calloc(conn.count_modes, sizeof(*modes));
		uint32_t *enc2 = calloc(conn.count_encoders + 1, 4);
		uint32_t *props = calloc(conn.count_props + 1, 4);
		uint64_t *propv = calloc(conn.count_props + 1, 8);

		if (!modes || !enc2 || !props || !propv) {
			free(modes);
			free(enc2);
			free(props);
			free(propv);
			goto close;
		}
		conn.modes_ptr = (uint64_t)(uintptr_t)modes;
		conn.encoders_ptr = (uint64_t)(uintptr_t)enc2;
		conn.props_ptr = (uint64_t)(uintptr_t)props;
		conn.prop_values_ptr = (uint64_t)(uintptr_t)propv;
		if (ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) < 0) {
			log_line("zyper: getconnector modes: %s "
				 "(modes %u enc %u props %u)\n", strerror(errno),
				 conn.count_modes, conn.count_encoders,
				 conn.count_props);
			goto close;
		}
		crtc.mode = modes[0];
		log_line("zyper: mode %dx%d '%s'\n", modes[0].hdisplay,
			 modes[0].vdisplay, modes[0].name);

		memset(&enc, 0, sizeof(enc));
		enc.encoder_id = conn.encoder_id;
		if (enc.encoder_id && ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0)
			crtc_id = enc.crtc_id;
		for (int k = 0; !crtc_id && k < (int)res.count_crtcs; k++) {
			struct drm_mode_crtc c;

			memset(&c, 0, sizeof(c));
			c.crtc_id = crtcs[k];
			if (ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &c) == 0 &&
			    !(c.mode_valid && c.mode.hdisplay))
				crtc_id = crtcs[k];
		}
	}

	dumb.width = crtc.mode.hdisplay;
	dumb.height = crtc.mode.vdisplay;
	dumb.bpp = 32;
	if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &dumb) < 0)
		goto close;
	stamp("dumb buffer");

	map.handle = dumb.handle;
	if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0)
		goto close;
	buf = mmap(NULL, dumb.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
		   map.offset);
	if (buf == MAP_FAILED)
		goto close;
	ta = now();
	paint(buf, dumb.pitch, dumb.width, dumb.height);
	tb = now();
	log_line("zyper: paint %.1f ms (%ux%u, pitch %u)\n", (tb - ta) * 1000,
		 dumb.width, dumb.height, dumb.pitch);
	stamp("painted");

	fb.width = dumb.width;
	fb.height = dumb.height;
	fb.pitch = dumb.pitch;
	fb.bpp = dumb.bpp;
	fb.depth = 24;
	fb.handle = dumb.handle;
	if (ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fb) < 0)
		goto close;
	stamp("addfb");

	crtc.set_connectors_ptr = (uint64_t)(uintptr_t)&conn.connector_id;
	crtc.count_connectors = 1;
	crtc.crtc_id = crtc_id;
	crtc.fb_id = fb.fb_id;
	crtc.mode_valid = 1;
	stamp("setcrtc enter");
	if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &crtc) < 0) {
		log_line("zyper: setcrtc: %s\n", strerror(errno));
		goto close;
	}

	/* The frame is committed: the pipeline has the buffer, and the panel
	 * shows it at the next refresh. This is the "/init to first frame"
	 * number, and the stopwatch's press-to-frame minus it is the rest. */
	stamp("first frame");
	log_line("zyper: DONE last-frame-only\n");
	ret = 0;

	if (hold > 0) {
		log_line("zyper: holding %d s\n", hold);
		sleep(hold);
	}

close:
	close(fd);
out:
	/* The card still boots: rootswitch does what a normal card's /rdinit
	 * does, and every path above ends here, drawn frame or not. */
	if (access(NEXT, X_OK) == 0) {
		execl(NEXT, NEXT, (char *)NULL);
		log_line("zyper: exec %s: %s\n", NEXT, strerror(errno));
	} else {
		log_line("zyper: no %s: nothing to hand over to\n", NEXT);
	}
	return ret;
}

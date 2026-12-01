/* SPDX-License-Identifier: GPL-3.0-only */
/* The Pixel 2's backlight off and on (plat_backlight), and its level while
 * it is off (plat_backlight_dim, the brightness rungs): the sysfs files of
 * the kernel's pwm-backlight, by the paths given, so tools/px2bl-check.c can
 * run it against files of its own. The R36S's file includes the Pixel 2's,
 * and this with it.
 *
 * WHAT THE KERNEL DOES (Linux 7.1.2, plastron's, read 2026-11-28): the
 * device tree's backlight is pwm-backlight on PWM1, inverted, with no
 * enable GPIO and no power supply (board/px2/dts/rk3326s-gkd-pixel2.dts).
 * Writing bl_power sets props.power and runs pwm_backlight_update_status,
 * which takes backlight_get_brightness: 0 whenever power is not on. At 0 it
 * sets the PWM's duty to 0 and keeps the PWM enabled, since there is no GPIO
 * or regulator to turn off. Writing brightness 0 takes the very same branch,
 * so on the kernel's side bl_power 4 and brightness 0 are one state.
 * actual_brightness is props.brightness as it is (pwm-backlight has no
 * get_brightness), so it says nothing of the light itself.
 *
 * WHY BRIGHTNESS 0 AS WELL, then: bl_power is not the launcher's alone.
 * drm_panel_enable ends in backlight_enable, which sets power on and keeps
 * the brightness, so a panel enabled again while the launcher holds it dark
 * would light it at the level it had, and the bl_power read just after the
 * launcher's write would still have said 4. Two testers saw MP4's lock
 * screen stay lit, frozen (1.1.0, 1.1.1-rc.3), where mine goes dark; which
 * of this or the light itself they hit is not known yet. With the
 * brightness at 0 as well, nothing that turns the power back on lights it:
 * only this, which puts the level back first. The level to come back to is
 * kept here while dark, and a rung step or the dim floor meanwhile changes
 * that rather than the sysfs file. On, it reads bl_power before writing, so
 * the log says whether something turned it on behind the launcher's back.
 *
 * Each change is one log line, at CLOCK_MONOTONIC milliseconds and with who
 * asked (MP4's lock going dark or waking, the shelf on the charger, ...), so
 * a log tells a light that never went off from one a press lit again.
 *
 * AND WHILE DARK, a look at the files every PX2BL_WATCH_MS (px2bl_watch):
 * r00zxx's Pixel 2 on 1.1.1-rc.4 still showed MP4's lock screen at its
 * lowest light with this off (a photo, 2026-11-28), where mine goes black.
 * His test build's log of the day before has the launcher's off and its
 * reads right after, bl_power 4, and no on until a press. Whether something
 * turned it on later, or his backlight glows with the PWM at a duty of 0, the
 * log could not say. The first look says once what the files read then; a
 * look that finds bl_power or brightness changed behind the launcher says so
 * and turns it off again. pixel2.c also puts a black frame up before the
 * light goes off, so a backlight that stays faintly on shows black. */
#ifndef ZYPEROS_PIXEL2_BACKLIGHT_H
#define ZYPEROS_PIXEL2_BACKLIGHT_H

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
	const char *brightness;   /* .../brightness */
	const char *power;        /* .../bl_power */
	const char *actual;       /* .../actual_brightness, for the log alone */
	int         lit;          /* -1 not said yet, 0 off, 1 on */
	int         kept;         /* the level to come back to while off, -1 none */
	unsigned    off_at;       /* when it last went off, ms */
	unsigned    watched_at;   /* the last look while off (px2bl_watch), ms */
	bool        watch_said;   /* this dark spell's first look is said */
} px2bl;

#define PX2BL_INIT(dir) { dir "/brightness", dir "/bl_power", dir "/actual_brightness", -1, -1, 0, 0, false }

#define PX2BL_WATCH_MS 2000u

static int px2bl_read(const char *path)
{
	char buf[16];
	ssize_t n;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0) return -1;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = 0;
	return atoi(buf);
}

/* 0, or the errno of the open or the write */
static int px2bl_write(const char *path, int v)
{
	char text[16];
	int fd, err = 0;

	snprintf(text, sizeof text, "%d\n", v);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) return errno;
	if (write(fd, text, strlen(text)) < 0) err = errno;
	close(fd);
	return err;
}

/* The level the light has, or comes back to while off: what the gamma table
 * goes by (src/panelgamma.h), which the sysfs file no longer says while dark */
static int px2bl_level_now(const px2bl *b)
{
	return b->lit == 0 && b->kept >= 0 ? b->kept : px2bl_read(b->brightness);
}

/* The level from now on: written while lit, kept for coming back while off */
static void px2bl_level(px2bl *b, int raw)
{
	if (b->lit == 0) b->kept = raw;
	else px2bl_write(b->brightness, raw);
}

/* Off or on, `why` the caller, `now` CLOCK_MONOTONIC ms. The same state again
 * is written again, in case something else changed it, and said only when a
 * write fails. */
static void px2bl_set(px2bl *b, bool on, const char *why, unsigned now, FILE *log)
{
	const char *word = on ? "on" : "off";
	int before = px2bl_read(b->power), err, err2 = 0, raw;

	if (!why) why = "?";
	if (on) {
		/* The level first, while the power is still off, then the power */
		if (b->kept >= 0) err2 = px2bl_write(b->brightness, b->kept);
		err = px2bl_write(b->power, 0);
		b->kept = -1;
	} else {
		/* Kept once: off again would keep the 0 it wrote */
		if (b->lit != 0 && (raw = px2bl_read(b->brightness)) > 0) b->kept = raw;
		err = px2bl_write(b->power, 4);
		err2 = px2bl_write(b->brightness, 0);
	}
	if (b->lit == (int)on && !err && !err2) return;
	if (err || err2) {
		fprintf(log, "backlight: %s (%s) at %u ms: could not write %s: %s\n", word, why, now,
		        err ? "bl_power" : "brightness", strerror(err ? err : err2));
	} else if (on) {
		char dark[48] = "";

		if (b->lit == 0) snprintf(dark, sizeof dark, ", %u ms dark", now - b->off_at);
		fprintf(log, "backlight: on (%s) at %u ms%s, bl_power %d before: bl_power %d, "
		        "actual_brightness %d, brightness %d\n", why, now, dark, before,
		        px2bl_read(b->power), px2bl_read(b->actual), px2bl_read(b->brightness));
	} else {
		fprintf(log, "backlight: off (%s) at %u ms: bl_power %d, actual_brightness %d, "
		        "brightness %d, back at %d\n", why, now, px2bl_read(b->power),
		        px2bl_read(b->actual), px2bl_read(b->brightness), b->kept);
	}
	if (!on && b->lit != 0) {
		b->off_at = b->watched_at = now;
		b->watch_said = false;
	}
	b->lit = on;
}

/* While off, called often (each look at the buttons): every PX2BL_WATCH_MS,
 * what bl_power and brightness read. The first look of a dark spell says it
 * once; any look that finds either changed behind the launcher says so and
 * writes off again, the level kept as it was. True when it wrote. */
static bool px2bl_watch(px2bl *b, unsigned now, FILE *log)
{
	int power, bright;

	if (b->lit != 0 || now - b->watched_at < PX2BL_WATCH_MS) return false;
	b->watched_at = now;
	power = px2bl_read(b->power);
	bright = px2bl_read(b->brightness);
	if (power == 4 && bright == 0) {
		if (!b->watch_said)
			fprintf(log, "backlight: still off %u ms later: bl_power 4, brightness 0, "
			        "actual_brightness %d\n", now - b->off_at, px2bl_read(b->actual));
		b->watch_said = true;
		return false;
	}
	fprintf(log, "backlight: off %u ms, but bl_power %d, brightness %d: changed behind the "
	        "launcher, off again\n", now - b->off_at, power, bright);
	px2bl_write(b->power, 4);
	px2bl_write(b->brightness, 0);
	b->watch_said = true;
	return true;
}

#endif

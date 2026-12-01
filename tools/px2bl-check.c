/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-px2bl
 *
 * The Pixel 2's backlight off and on (src/device/pixel2_backlight.h, which
 * plat_backlight and plat_backlight_dim go through), against stand-in sysfs
 * files in a folder of its own, and the kernel's pwm-backlight as the check
 * reads Linux 7.1.2's: lit when bl_power is 0 and brightness is not, at the
 * brightness, and actual_brightness the brightness as written (a link to
 * it here).
 *
 * Off is bl_power 4 and brightness 0, the level kept; on puts the level back
 * first. A panel enabled again behind the launcher (drm_panel_enable's
 * backlight_enable, bl_power 0 and the brightness kept) leaves it dark. The
 * dim floor and a rung step while dark change the level it comes back at,
 * not the light. Each change is one line, with its time and who asked, and
 * on says how long it was dark and what bl_power read before. While dark, a
 * look every 2 s says the files once a dark spell, and writes off again what
 * something else turned on.
 *
 * PX2BL_BEFORE=1 runs 1.1.1-rc.3's plat_backlight in its place, bl_power
 * alone and lines with no time and no caller, which fails. No SDL, no
 * device. */
#include "../src/device/pixel2_backlight.h"

#include <stdarg.h>
#include <sys/stat.h>

static int failures, checks;

#define CHECK(cond, what) do { \
	checks++; \
	if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

#ifdef PX2BL_BEFORE
/* 1.1.1-rc.3's, src/device/pixel2.c: bl_power alone, the brightness as it
 * was, and a line with no time and no caller */
static void before_set(px2bl *b, bool on, const char *why, unsigned now, FILE *log)
{
	int err;

	(void)why; (void)now;
	err = px2bl_write(b->power, on ? 0 : 4);
	if (b->lit == (int)on && !err) return;
	b->lit = on;
	if (err)
		fprintf(log, "backlight: %s: could not write bl_power: %s\n", on ? "on" : "off", strerror(err));
	else
		fprintf(log, "backlight: %s: bl_power %d, actual_brightness %d, brightness %d\n",
		        on ? "on" : "off", px2bl_read(b->power), px2bl_read(b->actual),
		        px2bl_read(b->brightness));
}
#define px2bl_set(b, on, why, now, log) before_set(b, on, why, now, log)
#define px2bl_level(b, raw)              px2bl_write((b)->brightness, raw)
#define px2bl_level_now(b)               px2bl_read((b)->brightness)
#endif

static char dir[96], f_bright[128], f_power[128], f_actual[128];
static char *logbuf;
static size_t loglen;
static FILE *logf;

static void put(const char *path, int v)
{
	FILE *f = fopen(path, "w");

	if (f) { fprintf(f, "%d\n", v); fclose(f); }
}

/* The light as pwm-backlight drives it: 0 dark, else the brightness */
static int light(void)
{
	int power = px2bl_read(f_power), bright = px2bl_read(f_bright);

	return power == 0 && bright > 0 ? bright : 0;
}

/* The lines said since the last call, in `out` */
static int lines_since(char *out, size_t n)
{
	static size_t seen;
	size_t len, k;
	int count = 0;

	fflush(logf);
	len = loglen - seen;
	if (len >= n) len = n - 1;
	memcpy(out, logbuf + seen, len);
	out[len] = 0;
	seen = loglen;
	for (k = 0; k < len; k++) count += out[k] == '\n';
	return count;
}

static void step(px2bl *b, bool on, const char *why, unsigned now)
{
	px2bl_set(b, on, why, now, logf);
}

int main(void)
{
	px2bl b = { f_bright, f_power, f_actual, -1, -1, 0, 0, false };
	char said[1024];
	int n;

	snprintf(dir, sizeof dir, "/tmp/px2bl-check.XXXXXX");
	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	snprintf(f_bright, sizeof f_bright, "%s/brightness", dir);
	snprintf(f_power, sizeof f_power, "%s/bl_power", dir);
	snprintf(f_actual, sizeof f_actual, "%s/actual_brightness", dir);
	logf = open_memstream(&logbuf, &loglen);
	put(f_bright, 140);
	put(f_power, 0);
	/* pwm-backlight's actual_brightness is props.brightness as written */
	if (symlink(f_bright, f_actual)) { perror("symlink"); return 1; }

	printf("  px2bl: the Pixel 2's backlight off and on, against stand-in sysfs files\n");
	/* The launcher's start: lit at its rung */
	px2bl_level(&b, 140);
	step(&b, true, "start", 500);
	n = lines_since(said, sizeof said);
	CHECK(light() == 140, "start: not lit at 140");
	CHECK(n == 1 && strstr(said, "backlight: on (start) at 500 ms"), "start: no line with its time and caller");

	/* MP4's lock goes dark */
	step(&b, false, "mp4 lock dark", 1000);
	n = lines_since(said, sizeof said);
	CHECK(light() == 0, "lock dark: still lit");
	CHECK(px2bl_read(f_power) == 4, "lock dark: bl_power not 4");
	CHECK(px2bl_read(f_bright) == 0, "lock dark: brightness not 0");
	CHECK(px2bl_level_now(&b) == 140, "lock dark: the level to come back to is not 140");
	CHECK(n == 1 && strstr(said, "backlight: off (mp4 lock dark) at 1000 ms: bl_power 4"),
	      "lock dark: no line with its time and caller");
	CHECK(strstr(said, "brightness 0, back at 140") != NULL, "lock dark: the line does not say the kept level");

	/* The same again: written again, said once */
	step(&b, false, "mp4 lock dark", 1100);
	n = lines_since(said, sizeof said);
	CHECK(n == 0, "off twice: said twice");
	CHECK(px2bl_level_now(&b) == 140, "off twice: the kept level lost to the 0 it wrote");

	/* The panel enabled again behind the launcher: backlight_enable sets
	 * bl_power 0 and keeps the brightness */
	put(f_power, 0);
	CHECK(light() == 0, "the panel enabled again while dark: lit (bl_power alone)");

	/* A press under the lock: the dim floor, then the light */
	px2bl_level(&b, 17);
	CHECK(light() == 0, "the dim floor while dark: lit");
	CHECK(px2bl_level_now(&b) == 17, "the dim floor while dark: the level now is not 17");
	step(&b, true, "mp4 lock wake", 1545);
	n = lines_since(said, sizeof said);
	CHECK(light() == 17, "lock wake: not lit at the floor, 17");
	CHECK(n == 1 && strstr(said, "backlight: on (mp4 lock wake) at 1545 ms, 545 ms dark"),
	      "lock wake: no line with its time, caller and how long dark");
	CHECK(strstr(said, "bl_power 0 before") != NULL,
	      "lock wake: the line does not say bl_power was already 0 before");
	CHECK(strstr(said, "actual_brightness 17, brightness 17") != NULL, "lock wake: the line's levels");

	/* Dark again at the floor, and the shelf on the charger lights it with
	 * no dim of its own: back at the level it had */
	step(&b, false, "mp4 lock dark", 5545);
	step(&b, true, "charger wake", 6000);
	n = lines_since(said, sizeof said);
	CHECK(light() == 17, "on with no level asked: not back at 17");
	CHECK(n == 2 && strstr(said, "off (mp4 lock dark) at 5545 ms") && strstr(said, "on (charger wake) at 6000 ms, 455 ms dark") &&
	      strstr(said, "bl_power 4 before"), "dark again and lit: the two lines");

	/* A rung step while dark comes back at the new rung */
	step(&b, false, "charger dark", 7000);
	px2bl_level(&b, 189);
	CHECK(light() == 0, "a rung step while dark: lit");
	CHECK(px2bl_read(f_bright) == 0, "a rung step while dark: written to brightness");
	step(&b, true, "charger wake", 8000);
	CHECK(light() == 189, "after a rung step while dark: not back at 189");
	/* Lit, a step is written as it was */
	px2bl_level(&b, 140);
	CHECK(light() == 140 && px2bl_level_now(&b) == 140, "a rung step while lit: not written");
	lines_since(said, sizeof said);

	/* On again while lit: written, not said, the level untouched */
	step(&b, true, "mp4 unlock", 9000);
	n = lines_since(said, sizeof said);
	CHECK(n == 0 && light() == 140, "on while lit: said, or the level changed");

	/* A write that fails is said, with the caller */
	{
		px2bl gone = { "/nonexistent/brightness", "/nonexistent/bl_power", "/nonexistent/actual", 1, -1, 0, 0, false };

		px2bl_set(&gone, false, "power off", 9500, logf);
		n = lines_since(said, sizeof said);
		CHECK(n == 1 && strstr(said, "backlight: off (power off) at 9500 ms: could not write bl_power"),
		      "a write that fails: not said with its time and caller");
	}

	/* While dark, a look at the files every PX2BL_WATCH_MS: the first of a
	 * dark spell said once, a change behind the launcher said and written
	 * off again, the level to come back to kept */
	{
		px2bl w = { f_bright, f_power, f_actual, -1, -1, 0, 0, false };

		put(f_bright, 140);
		put(f_power, 0);
		step(&w, true, "start", 20000);
		step(&w, false, "mp4 lock dark", 21000);
		lines_since(said, sizeof said);
		CHECK(!px2bl_watch(&w, 22999, logf) && lines_since(said, sizeof said) == 0,
		      "watch: a look before 2 s dark");
		CHECK(!px2bl_watch(&w, 23000, logf), "watch: still off, but written");
		n = lines_since(said, sizeof said);
		CHECK(n == 1 && strstr(said, "backlight: still off 2000 ms later: bl_power 4, brightness 0"),
		      "watch: the first look of the dark spell not said");
		CHECK(!px2bl_watch(&w, 25000, logf) && lines_since(said, sizeof said) == 0,
		      "watch: still off said twice");
		/* drm_panel_enable's backlight_enable: bl_power 0 */
		put(f_power, 0);
		CHECK(px2bl_watch(&w, 27000, logf), "watch: bl_power 0 behind the launcher, not written off again");
		n = lines_since(said, sizeof said);
		CHECK(n == 1 && strstr(said, "backlight: off 6000 ms, but bl_power 0, brightness 0: "
		                             "changed behind the launcher, off again"),
		      "watch: bl_power changed behind the launcher, not said");
		CHECK(px2bl_read(f_power) == 4 && px2bl_read(f_bright) == 0 && light() == 0,
		      "watch: not off again after bl_power 0");
		/* A brightness written behind it: off again, the level kept */
		put(f_bright, 90);
		CHECK(px2bl_watch(&w, 29000, logf) && px2bl_read(f_bright) == 0,
		      "watch: brightness 90 behind the launcher, not written 0 again");
		CHECK(px2bl_level_now(&w) == 140, "watch: the level to come back to is not 140");
		lines_since(said, sizeof said);
		step(&w, true, "mp4 lock wake", 30000);
		CHECK(light() == 140, "watch: woken, not back at 140");
		lines_since(said, sizeof said);
		CHECK(!px2bl_watch(&w, 40000, logf) && lines_since(said, sizeof said) == 0 && light() == 140,
		      "watch: a look while lit did something");
		/* A new dark spell: its first look said again */
		step(&w, false, "charger dark", 41000);
		lines_since(said, sizeof said);
		px2bl_watch(&w, 43500, logf);
		n = lines_since(said, sizeof said);
		CHECK(n == 1 && strstr(said, "backlight: still off 2500 ms later"),
		      "watch: a new dark spell's first look not said");
	}

	fclose(logf);
	free(logbuf);
	unlink(f_bright);
	unlink(f_power);
	unlink(f_actual);
	rmdir(dir);
	printf("px2bl-check: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}

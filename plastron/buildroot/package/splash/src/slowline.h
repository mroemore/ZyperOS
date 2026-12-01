/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * slowline.h: what the boot screen says when a start takes longer than it
 * should (ZyperOS's DESIGN.md 11.20, "Slower than usual"), for splash.c (the
 * Pixel 2 and the R36S) and splash-fb.c (the Brick and the Smart Pro). Header
 * only and with no DRM in it, so ZyperOS's tools/bootslow-check.c reads and
 * draws with this same code on a computer.
 *
 * A start reaches ZyperOS's home in 1.4 to 2 s on a Pixel 2 and about 2.2 s
 * on a Brick. One that does not says so, in two steps:
 *
 *   SLOW_STAGE_S (5 s)  the step under way, at the foot where the first
 *                       start's line is: "Checking the card · C3", the
 *                       words in text-soft and the code in text-dim
 *   SLOW_HELP_S (20 s)  "Taking longer than usual" over Zyper, in label
 *                       text-soft, and under it, in meta text-dim, what to
 *                       do if it never ends: "Stuck? Hold POWER for 10 s,
 *                       then turn it on."
 *
 * The step is the one the start's scripts name in STAGE_FILE (datapart and
 * zyperos.init, as they go), one word: C1 the card's games partition
 * mounting, C2 it made and formatted, C3 its check, U1 System Update's switch,
 * U2 the first start's copy, L1 ZyperOS starting. The copy (U2) has its own
 * line and bar (copy_start in splash.c) and none of these; a step this does
 * not know says nothing.
 *
 * THE WORDS. Pictures, since the splash has no fonts: ZyperOS's
 * tools/genbootslow.py draws every line in every language, as coverage, one
 * file a language and a handheld's scale ("TSPN", described there), and this
 * lays each on the animation's ground in the theme's ink: each pixel a
 * letter covers is the ground mixed with the ink by its coverage, written
 * whole, so drawing it again on the same frame changes nothing, and a line
 * that goes is taken away by writing the ground on those pixels. The letters
 * are where no frame of the animation reaches, which ZyperOS's
 * tools/bootslow-check.c holds them to on every frame of every handheld.
 *
 * WHERE, in the launcher's units, scaled to the panel, centered: the step's
 * baseline at SLOW_LINE_Y, the first start's line's (11.20); the first line's
 * at SLOW_TOP_Y and the help's at SLOW_HELP_Y, over Zyper. The animation is
 * from 157 to 658 on every handheld (its frames, measured), so under the
 * wordmark there is room for one line, not two: a Chinese or Japanese letter
 * at meta reaches 35 units over its baseline and 11 under (the files,
 * measured), so a second line there would touch the wordmark or pass the
 * screen's inset. Over Zyper, 24 to 156, there is room for the two. On a panel mounted turned (the Pixel 2's, 480 x
 * 640) a landscape pixel (x, y) is the buffer's column y of row W - 1 - x,
 * as portout.h has it.
 *
 * THE BEAT. Every SLOW_BEAT_S while it runs, one line in the kernel's log
 * (slow_beat): the time, the frames it has put on the panel and the step.
 * After a watchdog's restart the console the kernel kept ends with it, which
 * tells a start whose splash was still drawing (the chip alive, something
 * else stuck) from one whose whole chip stopped.
 *
 * THE CARD'S CHECK (C3), which on a full card takes minutes (141,000 files
 * took one player's 237 s) and says nothing as it goes. The scripts tell the
 * splash its process and how much it read at the card's last check (the
 * splash's cardcheck.sh, SLOW_CHECK_FILE in slowio.h), and from SLOW_STAGE_S
 * the boot screen shows, in place of the lines over Zyper:
 *
 *   SLOW_TOP_Y   the time it has taken, "1 min 20 s", in label text-soft,
 *                every second;
 *   SLOW_HELP_Y  in meta text-dim, the time left, "About 3 min left" ("About
 *                40 s left", "Almost done"), when there is a fair estimate;
 *                "This can take a few minutes on a full card" when there is
 *                none (the card's first check, or a card that holds more
 *                than at its last); the help ("Stuck? ...") when what it
 *                reads has not moved for SLOW_STALL_S;
 *   SLOW_BAR_Y   under the step, the first start's bar (420 x 6, track and
 *                accent-ink), filling as it reads what it read last time, or,
 *                with no estimate, a quarter of it sweeping across and back
 *                (SLOW_SWEEP_S, on turn). A check that reaches last time's
 *                total and goes on gives up the estimate there: the bar
 *                sweeps from then, so it never sits full.
 *
 * Its words are templates: pictures for the words and slots for the numbers,
 * whose digits are pictures of their own, each as wide as the widest, so a
 * time that ticks does not move its line from side to side.
 */
#ifndef SPLASH_SLOWLINE_H
#define SPLASH_SLOWLINE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define SLOW_STAGE_S  5.0       /* the step from here */
#define SLOW_HELP_S   20.0      /* the first line and the help from here */
#define SLOW_STALL_S  60.0      /* the first start's bar still this long: the help in its line's place */
#define SLOW_BEAT_S   2.0       /* a line in the kernel's log this often */
#define SLOW_TESTER_S 2.0       /* SELECT held this long shows the kernel's lines (the tester's view) */

#define SLOW_QUICK_S  0.12      /* a line arriving: DESIGN.md 8's quick, on its out curve */
#define SLOW_DROP_Y   14        /* the first line and the help come down this far as they arrive, units */
#define SLOW_TOP_Y    80        /* the first line's baseline, units: 51 over it is 29 */
#define SLOW_HELP_Y   136       /* the help's: 11 under it is 147, Zyper from 157 */
#define SLOW_LINE_Y   706       /* the step's: the first start's line's */

/* The card's check: its bar, the first start's (DESIGN.md 11.20), in units */
#define SLOW_BAR_W    420
#define SLOW_BAR_H    6
#define SLOW_BAR_Y    728       /* its top: 16 under the step's descenders */
#define SLOW_SWEEP_S  1.2       /* DESIGN.md 8's sweep: the bar with no estimate, across once, on turn */
#define SLOW_ALMOST_S 15.0      /* less left than this: "Almost done" */
#define SLOW_CHECK_STEP 3       /* C3's line */

/* The lines: 0 the first line, 1 to 5 the steps, 6 the help, then the
 * check's: its time (label), the time left and its notes (meta), and the
 * digits of each size */
enum {
	SLOW_TOP = 0, SLOW_STUCK = 6,
	SLOW_CHK_S = 7, SLOW_CHK_MIN_S = 8, SLOW_CHK_H_MIN = 9,
	SLOW_CHK_LEFT_S = 10, SLOW_CHK_LEFT_MIN = 11, SLOW_CHK_ALMOST = 12, SLOW_CHK_LONG = 13,
	SLOW_DIGITS_LABEL = 14, SLOW_DIGITS_META = 24,
	SLOW_LINES = 34
};
#define SLOW_SEGS 6

enum { SLOW_BAR_NONE = 0, SLOW_BAR_FILL = 1, SLOW_BAR_SWEEP = 2 };

typedef struct {
	unsigned  w;                /* pixels; 0 for a slot */
	int       dim;              /* 1: in text-dim, 0: in the line's own ink */
	int       slot;             /* 0 a picture, 1 or 2 the template's first or second number */
	uint8_t  *cov;              /* w x the line's h */
} slow_seg;

typedef struct {
	int       have;
	unsigned  h, ascent, w, nseg;
	slow_seg  seg[SLOW_SEGS];
} slow_line;

typedef struct {
	unsigned  scale_milli;      /* panel pixels a unit, in thousandths */
	slow_line line[SLOW_LINES];
} slow_set;

static inline unsigned slow_u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static inline uint32_t slow_u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static inline void slow_free(slow_set *s)
{
	for (int i = 0; i < SLOW_LINES; i++)
		for (int k = 0; k < SLOW_SEGS; k++) {
			free(s->line[i].seg[k].cov);
			s->line[i].seg[k].cov = NULL;
		}
	memset(s, 0, sizeof *s);
}

/* A file's lines, unpacked: 0, or -1 for a file that does not hold together
 * (nothing kept then) */
static inline int slow_load(const uint8_t *f, size_t size, slow_set *s)
{
	size_t at = 12;
	unsigned n;

	memset(s, 0, sizeof *s);
	if (size < 12 || memcmp(f, "TSPN", 4) || slow_u16(f + 4) != 1) return -1;
	s->scale_milli = slow_u16(f + 6);
	n = slow_u16(f + 8);
	if (!s->scale_milli || s->scale_milli > 4000) return -1;
	for (unsigned i = 0; i < n; i++) {
		unsigned id, nseg, h, w = 0;
		slow_line *l;

		if (at + 8 > size) goto bad;
		id = f[at];
		nseg = f[at + 1];
		h = slow_u16(f + at + 2);
		if (id >= SLOW_LINES || nseg < 1 || nseg > SLOW_SEGS || !h || h > 512) goto bad;
		l = &s->line[id];
		l->h = h;
		l->ascent = slow_u16(f + at + 4);
		l->nseg = nseg;
		at += 8;
		for (unsigned k = 0; k < nseg; k++) {
			unsigned sw;
			uint32_t len;
			uLongf got;

			if (at + 8 > size) goto bad;
			l->seg[k].dim = f[at] == 1;
			l->seg[k].slot = f[at + 1];
			sw = slow_u16(f + at + 2);
			len = slow_u32(f + at + 4);
			at += 8;
			/* A template's number: no picture, its digits are lines of
			 * their own */
			if (l->seg[k].slot) {
				if (l->seg[k].slot > 2 || sw || len) goto bad;
				continue;
			}
			if (!sw || sw > 4096 || at + len > size) goto bad;
			got = (uLongf)sw * h;
			if (!(l->seg[k].cov = malloc(got))) goto bad;
			if (uncompress(l->seg[k].cov, &got, f + at, len) != Z_OK || got != (uLongf)sw * h) goto bad;
			l->seg[k].w = sw;
			w += sw;
			at += len;
		}
		l->w = w;
		l->have = 1;
	}
	return 0;
bad:
	slow_free(s);
	return -1;
}

/* A step's line, from its code: 1 to 5, or -1 for none (U2, the copy, has its
 * own; anything else is not known) */
static inline int slow_stage_line(const char *code)
{
	static const char *const C[] = { "C1", "C2", "C3", "U1", "L1" };

	for (int i = 0; i < 5; i++)
		if (code && !strcmp(code, C[i])) return i + 1;
	return -1;
}

/* What shows `t` seconds into the start with step `line` (slow_stage_line)
 * under way: *top the first line, *step the step's line (or -1), *help the
 * help under it */
static inline void slow_view(double t, int line, int *top, int *step, int *help)
{
	*top = *help = 0;
	*step = -1;
	if (line < 1 || t < SLOW_STAGE_S) return;
	*step = line;
	if (t >= SLOW_HELP_S) *top = *help = 1;
}

/* The pixel the ink makes over the ground at coverage a */
static inline uint32_t slow_mix(uint32_t ground, uint32_t ink, unsigned a)
{
	uint32_t r = ((ground >> 16 & 0xff) * (255 - a) + (ink >> 16 & 0xff) * a + 127) / 255;
	uint32_t g = ((ground >> 8 & 0xff) * (255 - a) + (ink >> 8 & 0xff) * a + 127) / 255;
	uint32_t b = ((ground & 0xff) * (255 - a) + (ink & 0xff) * a + 127) / 255;

	return 0xff000000u | r << 16 | g << 8 | b;
}

/* Into a landscape pixel (x, y) of a W x H screen, in a buffer of `stride`
 * pixels a row, turned (the Pixel 2's panel) or not */
static inline void slow_set_px(uint32_t *buf, unsigned stride, unsigned W, unsigned H, int turned,
                               int x, int y, uint32_t v)
{
	if (x < 0 || y < 0 || (unsigned)x >= W || (unsigned)y >= H) return;
	if (turned) buf[(size_t)(W - 1 - x) * stride + y] = v;
	else buf[(size_t)y * stride + x] = v;
}

/* Line `l` centered on landscape x `cx` with its baseline on `by`: each
 * pixel it inks written as the ground mixed with its segment's ink, by
 * coverage, the rest left as it is (the box's corners may reach the
 * wordmark's foot; the letters never do). `erase` writes the ground there
 * instead, which takes the line away again. `alpha` (0 to 256) is how much
 * of it is in, as it arrives. Its box in landscape pixels into *x0, *y0 (its
 * top left). */
static inline void slow_put(const slow_line *l, uint32_t *buf, unsigned stride, unsigned W, unsigned H,
                            int turned, int cx, int by, uint32_t ground, uint32_t ink, uint32_t dim,
                            int erase, unsigned alpha, int *x0, int *y0)
{
	int x = cx - (int)l->w / 2, y = by - (int)l->ascent;

	if (x0) *x0 = x;
	if (y0) *y0 = y;
	for (unsigned k = 0; k < l->nseg; k++) {
		const slow_seg *s = &l->seg[k];
		uint32_t c = s->dim ? dim : ink;

		for (unsigned r = 0; r < l->h; r++)
			for (unsigned i = 0; i < s->w; i++) {
				unsigned a = s->cov[(size_t)r * s->w + i];

				if (a) slow_set_px(buf, stride, W, H, turned, x + (int)i, y + (int)r,
				                   erase ? ground : slow_mix(ground, c, a * alpha >> 8));
			}
		x += (int)s->w;
	}
}

/* A rect of the landscape screen as one color */
static inline void slow_clear(uint32_t *buf, unsigned stride, unsigned W, unsigned H, int turned,
                              int x, int y, unsigned w, unsigned h, uint32_t ground)
{
	for (unsigned r = 0; r < h; r++)
		for (unsigned i = 0; i < w; i++)
			slow_set_px(buf, stride, W, H, turned, x + (int)i, y + (int)r, ground);
}

/* A unit's position in panel pixels */
static inline int slow_px(const slow_set *s, int units)
{
	return (int)(((long)units * (long)s->scale_milli + 500) / 1000);
}

/*
 * A line as it is drawn: its pictures in order, a template's numbers as
 * their digits' pictures (slow_compose). A line that is no template is its
 * own segments.
 */
#define SLOW_PARTS 16
typedef struct {
	const slow_seg *s;
	unsigned        h, ascent;
} slow_part;

typedef struct {
	int       n;
	unsigned  w, ascent, descent;   /* the whole, about the baseline */
	slow_part p[SLOW_PARTS];
} slow_comp;

/* The digits a template's numbers are drawn in: the label's for the
 * check's time, the meta's for the time left */
static inline int slow_digits_for(int id)
{
	return id >= SLOW_CHK_S && id <= SLOW_CHK_H_MIN ? SLOW_DIGITS_LABEL : SLOW_DIGITS_META;
}

static inline void slow_comp_add(slow_comp *c, const slow_line *l, const slow_seg *s)
{
	if (c->n >= SLOW_PARTS) return;
	c->p[c->n].s = s;
	c->p[c->n].h = l->h;
	c->p[c->n].ascent = l->ascent;
	c->n++;
	c->w += s->w;
	if (l->ascent > c->ascent) c->ascent = l->ascent;
	if (l->h - l->ascent > c->descent) c->descent = l->h - l->ascent;
}

/* Line `id` with the numbers `v` in its slots: 0, or -1 when it or a digit
 * it needs is not there */
static inline int slow_compose(const slow_set *set, int id, const int v[2], slow_comp *c)
{
	const slow_line *l;

	memset(c, 0, sizeof *c);
	if (id < 0 || id >= SLOW_LINES || !(l = &set->line[id])->have) return -1;
	for (unsigned k = 0; k < l->nseg; k++) {
		char d[12];
		int n;

		if (!l->seg[k].slot) {
			slow_comp_add(c, l, &l->seg[k]);
			continue;
		}
		n = snprintf(d, sizeof d, "%d", v ? (v[l->seg[k].slot - 1] < 0 ? 0 : v[l->seg[k].slot - 1]) : 0);
		for (int i = 0; i < n; i++) {
			const slow_line *g = &set->line[slow_digits_for(id) + d[i] - '0'];

			if (!g->have) return -1;
			slow_comp_add(c, g, &g->seg[0]);
		}
	}
	return 0;
}

/* A composed line centered on `cx`, its baseline on `by`, as slow_put draws
 * one; its box into *x0, *y0, *w, *h */
static inline void slow_put_comp(const slow_comp *c, uint32_t *buf, unsigned stride, unsigned W, unsigned H,
                                 int turned, int cx, int by, uint32_t ground, uint32_t ink, uint32_t dim,
                                 int erase, unsigned alpha, int *x0, int *y0, int *w, int *h)
{
	int x = cx - (int)c->w / 2;

	if (x0) *x0 = x;
	if (y0) *y0 = by - (int)c->ascent;
	if (w) *w = (int)c->w;
	if (h) *h = (int)(c->ascent + c->descent);
	for (int k = 0; k < c->n; k++) {
		const slow_seg *s = c->p[k].s;
		uint32_t col = s->dim ? dim : ink;
		int y = by - (int)c->p[k].ascent;

		for (unsigned r = 0; r < c->p[k].h; r++)
			for (unsigned i = 0; i < s->w; i++) {
				unsigned a = s->cov[(size_t)r * s->w + i];

				if (a) slow_set_px(buf, stride, W, H, turned, x + (int)i, y + (int)r,
				                   erase ? ground : slow_mix(ground, col, a * alpha >> 8));
			}
		x += (int)s->w;
	}
}

/*
 * The card's check as it goes, from what the scripts said (slow_parse_ask)
 * and what the splash reads of its process every quarter second
 * (slow_check_seen), and what it shows at a moment (slow_check_view).
 */
typedef struct {
	int     on;                 /* a check the scripts told of */
	long    pid;
	int     cpu;                /* its measure: 0 rchar (bytes asked for), 1 CPU time (ticks) */
	double  t0;                 /* when it began, s since the kernel started */
	double  expected;           /* the measure at the card's last check; 0 for none */
	double  done;               /* the measure so far */
	double  moved;              /* when it last grew */
	int     over;               /* it reached `expected` and went on: no estimate from then */
	int     gone;               /* its process is no more */
} slow_check;

static inline void slow_check_start(slow_check *c, long pid, int cpu, double expected, double t0)
{
	memset(c, 0, sizeof *c);
	c->on = 1;
	c->pid = pid;
	c->cpu = cpu;
	c->expected = expected;
	c->t0 = t0;
	c->moved = t0;
}

static inline void slow_check_seen(slow_check *c, double done, double now)
{
	if (done > c->done) {
		c->done = done;
		c->moved = now;
	}
	if (c->expected > 0 && c->done >= c->expected) c->over = 1;
}

typedef struct {
	int     time_id, time_v[2]; /* the time it has taken */
	int     note_id, note_v[2]; /* the time left or a note; -1 for nothing */
	int     bar;                /* SLOW_BAR_FILL or SLOW_BAR_SWEEP */
	double  frac;               /* the fill, 0 to 1 */
	double  left;               /* the estimate, s; < 0 for none */
} slow_check_out;

static inline void slow_check_view(const slow_check *c, double t, slow_check_out *o)
{
	double e = t - c->t0;
	long s;

	memset(o, 0, sizeof *o);
	if (e < 0) e = 0;
	s = (long)e;
	if (s < 60) {
		o->time_id = SLOW_CHK_S;
		o->time_v[0] = (int)s;
	} else if (s < 3600) {
		o->time_id = SLOW_CHK_MIN_S;
		o->time_v[0] = (int)(s / 60);
		o->time_v[1] = (int)(s % 60);
	} else {
		o->time_id = SLOW_CHK_H_MIN;
		o->time_v[0] = (int)(s / 3600 > 99 ? 99 : s / 3600);
		o->time_v[1] = (int)(s / 60 % 60);
	}
	o->left = -1;
	o->note_id = -1;
	if (c->expected > 0 && !c->over) {
		o->bar = SLOW_BAR_FILL;
		o->frac = c->done / c->expected;
		if (o->frac > 1) o->frac = 1;
		if (o->frac < 0) o->frac = 0;
		/* What it reads grows with the time it takes (cardcheck.sh): the
		 * rest at the rate so far */
		if (c->done > 0 && e > 0) o->left = (c->expected - c->done) * e / c->done;
	} else {
		o->bar = SLOW_BAR_SWEEP;
	}
	if (t - c->moved >= SLOW_STALL_S && !c->gone) {
		o->note_id = SLOW_STUCK;
	} else if (o->bar == SLOW_BAR_SWEEP) {
		o->note_id = SLOW_CHK_LONG;
	} else if (o->left >= 0 && o->left < SLOW_ALMOST_S) {
		o->note_id = SLOW_CHK_ALMOST;
	} else if (o->left >= 0 && o->left < 50) {
		o->note_id = SLOW_CHK_LEFT_S;
		o->note_v[0] = ((int)o->left + 9) / 10 * 10;
	} else if (o->left >= 0) {
		o->note_id = SLOW_CHK_LEFT_MIN;
		o->note_v[0] = (int)((o->left + 59) / 60);
		if (o->note_v[0] > 999) o->note_v[0] = 999;
	}
}

/* The scripts' word on the check (cardcheck.sh's cardcheck_ask): "PID
 * MEASURE EXPECTED T0", a line, MEASURE "rchar" or "cpu". 0, or -1 for one
 * not whole (a plain echo: a read may meet it half written) */
static inline int slow_parse_ask(const char *t, slow_check *c)
{
	char m[8];
	long pid;
	double e, s;

	if (!strchr(t, '\n')) return -1;
	if (sscanf(t, "%ld %7s %lf %lf", &pid, m, &e, &s) != 4 || pid <= 1 || e < 0 || s < 0) return -1;
	if (strcmp(m, "rchar") && strcmp(m, "cpu")) return -1;
	slow_check_start(c, pid, !strcmp(m, "cpu"), e, s);
	return 0;
}

/* rchar from a /proc/PID/io's text, -1 for none */
static inline double slow_parse_rchar(const char *t)
{
	const char *p = t;

	while (p && *p) {
		if (!strncmp(p, "rchar:", 6)) return (double)strtoull(p + 6, NULL, 10);
		if ((p = strchr(p, '\n'))) p++;
	}
	return -1;
}

/* utime and stime from a /proc/PID/stat's text, in ticks, -1 for none: the
 * 14th and 15th fields, the 12th and 13th after the name in brackets */
static inline double slow_parse_cpu(const char *t)
{
	const char *p = strrchr(t, ')');
	unsigned long long v[13];

	if (!p) return -1;
	p++;
	for (int i = 0; i < 13; i++) {
		char *end;

		while (*p == ' ') p++;
		if (i < 1) {    /* the state, a letter */
			if (!*p) return -1;
			while (*p && *p != ' ') p++;
			v[i] = 0;
			continue;
		}
		v[i] = strtoull(p, &end, 10);
		if (end == p) return -1;
		p = end;
	}
	return (double)(v[11] + v[12]);
}

/* The beat, a line for the kernel's log, with its line end */
static inline int slow_beat(char *out, size_t n, double t, unsigned frames, const char *stage)
{
	return snprintf(out, n, "splash: %.1f s, %u frames, stage=%s\n", t, frames,
	                stage && *stage ? stage : "-");
}

/* The step's code read from what the scripts wrote: its first word, at most
 * three characters of letters and digits; "" for none */
static inline void slow_stage_word(const char *text, char out[4])
{
	size_t i = 0;

	while (*text == ' ' || *text == '\t') text++;
	while (i < 3 && ((text[i] >= 'A' && text[i] <= 'Z') || (text[i] >= '0' && text[i] <= '9'))) {
		out[i] = text[i];
		i++;
	}
	if (text[i] && text[i] != '\n' && text[i] != ' ' && text[i] != '\r') i = 0;
	out[i] = 0;
}

/*
 * THE TESTER'S VIEW. SELECT held SLOW_TESTER_S on the boot screen shows the
 * kernel's latest lines at the foot, as they come, and under them the step,
 * the time and the frames, in the splash's ASCII letters (glyphs.bin, ZyperOS's
 * tools/genclosed.py) on a dark band; let go, and the boot screen is as it
 * was. A tester with a handheld that is slow to start reads where it is with
 * no computer. Kernel lines are English and ASCII: no pictures a language.
 * The band is from SLOW_TESTER_TOP_Y to the foot on every handheld: all of
 * Zyper shows over it and none of the wordmark, never a cut letter of it.
 * As many rows as fit: the foot's last, the kernel's newest over it.
 */
#define SLOW_TESTER_TOP_Y 481   /* the band's top, units: Zyper ends at 458, the wordmark starts at 505 */
#define SLOW_TESTER_MAXROWS 12  /* kernel rows shown at most, wrapped rows counted */

typedef struct {
	const uint8_t *at[128];
	unsigned h, ascent;
} slow_glyphs;

/* glyphs.bin ("TSPG", height, baseline, first, count, then each letter's
 * advance and coverage), mapped or read whole: 0, or -1 */
static inline int slow_glyphs_load(const uint8_t *f, size_t size, slow_glyphs *g)
{
	size_t at = 12;
	unsigned first, count;

	memset(g, 0, sizeof *g);
	if (size < 12 || memcmp(f, "TSPG", 4)) return -1;
	g->h = slow_u16(f + 4);
	g->ascent = slow_u16(f + 6);
	first = slow_u16(f + 8);
	count = slow_u16(f + 10);
	for (unsigned c = first; c < first + count && c < 128; c++) {
		if (at >= size || at + 1 + (size_t)f[at] * g->h > size) return -1;
		g->at[c] = f + at;
		at += 1 + (size_t)f[at] * g->h;
	}
	return g->h ? 0 : -1;
}

static inline unsigned slow_text_w(const slow_glyphs *g, const char *t, size_t n)
{
	unsigned w = 0;

	for (size_t i = 0; i < n && t[i]; i++)
		if ((unsigned char)t[i] < 128 && g->at[(unsigned char)t[i]]) w += g->at[(unsigned char)t[i]][0];
	return w;
}

/* n bytes of `t` from landscape (x, top y), over whatever is there (the band
 * was just filled, so the same text again looks the same) */
static inline void slow_text(const slow_glyphs *g, const char *t, size_t n, uint32_t *buf, unsigned stride,
                             unsigned W, unsigned H, int turned, int x, int y, uint32_t under, uint32_t ink)
{
	for (size_t i = 0; i < n && t[i]; i++) {
		const uint8_t *c = (unsigned char)t[i] < 128 ? g->at[(unsigned char)t[i]] : NULL;

		if (!c) continue;
		for (unsigned r = 0; r < g->h; r++)
			for (unsigned k = 0; k < c[0]; k++) {
				unsigned a = c[1 + r * c[0] + k];

				if (a) slow_set_px(buf, stride, W, H, turned, x + (int)k, y + (int)r, slow_mix(under, ink, a));
			}
		x += c[0];
	}
}

/* A /dev/kmsg record ("6,1234,620000,-;mmc0: new card\n") as the kernel's
 * log prints it ("[    0.620000] mmc0: new card"), its non-ASCII bytes as
 * "?": 0, or -1 for a record that is not one */
static inline int slow_kmsg_line(const char *rec, char *out, size_t n)
{
	unsigned long long us;
	const char *semi = strchr(rec, ';'), *p = rec;
	size_t k;
	int w;

	if (!semi) return -1;
	for (int field = 0; field < 2; field++) {
		p = strchr(p, ',');
		if (!p || p > semi) return -1;
		p++;
	}
	us = strtoull(p, NULL, 10);
	w = snprintf(out, n, "[%5llu.%06llu] ", us / 1000000, us % 1000000);
	if (w < 0 || (size_t)w >= n) return -1;
	for (k = (size_t)w, p = semi + 1; *p && *p != '\n' && k + 1 < n; p++)
		out[k++] = (unsigned char)*p >= 0x20 && (unsigned char)*p < 0x7f ? *p : '?';
	out[k] = 0;
	return 0;
}

/* The view: a band from landscape `y0` to the foot, `foot` on its last row,
 * brighter, and over it the kernel's `lines` wrapped to its width, the newest
 * last, as many rows as fit */
static inline void slow_tester(const slow_glyphs *g, char lines[][160], int nlines, const char *foot,
                               uint32_t *buf, unsigned stride, unsigned W, unsigned H, int turned,
                               uint32_t band, uint32_t ink, uint32_t bright, int y0)
{
	int margin = (int)(W / 32), maxw = (int)W - 2 * margin, pitch = (int)g->h + 2;
	int fit = ((int)H - y0 - margin) / pitch - 1, foot_y = (int)H - margin / 2 - pitch;
	const char *seg[64];
	size_t len[64];
	int nseg = 0;

	if (fit > SLOW_TESTER_MAXROWS) fit = SLOW_TESTER_MAXROWS;
	if (fit < 0) fit = 0;
	/* Wrap: each line in rows as wide as the band, at a space when the row
	 * has one, its next row from the word after it; a word longer than a
	 * row is cut where the row ends */
	for (int i = 0; i < nlines && nseg < 64; i++) {
		const char *t = lines[i];
		size_t rest = strlen(t);

		while (rest && nseg < 64) {
			size_t take = 0, cut;

			while (take < rest && (int)slow_text_w(g, t, take + 1) <= maxw) take++;
			if (!take) take = 1;
			cut = take;
			if (take < rest) {
				size_t sp = take;

				while (sp > 0 && t[sp] != ' ') sp--;
				if (sp > 0) {
					cut = sp;
					while (sp < rest && t[sp] == ' ') sp++;
					take = sp;
				}
			}
			seg[nseg] = t;
			len[nseg++] = cut;
			t += take;
			rest -= take;
		}
	}
	slow_clear(buf, stride, W, H, turned, 0, y0, W, H - (unsigned)y0, band);
	int first = nseg > fit ? nseg - fit : 0;
	for (int i = first; i < nseg; i++)
		slow_text(g, seg[i], len[i], buf, stride, W, H, turned, margin, foot_y - (nseg - i) * pitch, band, ink);
	slow_text(g, foot, strlen(foot), buf, stride, W, H, turned, margin, foot_y, band, bright);
}

/*
 * THE RUN: one boot screen's state, frame by frame (slow_frame), for the
 * splash's loop and the check alike. The caller reads the step, SELECT and
 * the kernel's log; this decides what shows, draws it into the frame being
 * made and says which of the buffer's rows changed, so a splash that copies
 * only changed rows to the panel copies these too (each of its two buffers,
 * the frame after).
 */
typedef struct {
	slow_set    set;
	slow_glyphs g;
	int         have, have_g;
	unsigned    W, H, stride;   /* the landscape screen, the buffer's row in pixels */
	int         turned;
	uint32_t    ground, soft, dim, band, bright;
	/* What is drawn: each line's id and baseline (landscape), -1 for none */
	int         id[3], cx[3], by[3];
	unsigned    alpha[3];       /* how much of each was in when drawn */
	/* What is wanted, drawn or not (the tester's view hides the step), and
	 * when each slot's line arrived: a line that comes where there was none
	 * fades in over SLOW_QUICK_S, the first line and the help coming down
	 * SLOW_DROP_Y as they do (the boot notice lab's picks) */
	int         want[3];
	double      at[3];
	int         keep;           /* the buffer keeps what is drawn: unchanged lines are not drawn again */
	int         tester;         /* the tester's view up */
	int         tester_y;
	uint32_t   *under;          /* the frame's pixels under the tester's band */
	char        tester_sig[64]; /* what it showed last */
	/* The card's check: what the splash read of it, each line's numbers
	 * as drawn, and the bar's colors (track and accent-ink) and what it
	 * drew of it: its kind and where its accent-ink is, in quarter pixels
	 * from its left */
	slow_check  check;
	int         val[3][2];
	uint32_t    track, fill;
	int         bar, bar_a, bar_b;
	unsigned    bar_alpha;      /* how much of it was in, as the step arrives */
} slow_run;

static inline void slow_run_init(slow_run *r, unsigned W, unsigned H, unsigned stride, int turned,
                                 uint32_t ground, uint32_t soft, uint32_t dim)
{
	memset(r, 0, sizeof *r);
	r->W = W;
	r->H = H;
	r->stride = stride;
	r->turned = turned;
	r->ground = ground;
	r->soft = soft;
	r->dim = dim;
	/* The tester's band: the ground darkened, its letters in the step's
	 * inks of Salt & Pepper whatever the theme (a tester's screen) */
	r->band = 0xff0b0c0a;
	r->bright = 0xffe6e4da;
	/* The bar in Salt & Pepper's track and accent-ink; Beard's are
	 * 0xffcfcdc2 and 0xff476b00 (DESIGN.md 3.2), which a light boot screen
	 * sets after this */
	r->track = 0xff3f4341;
	r->fill = 0xffbef23c;
	for (int i = 0; i < 3; i++) r->id[i] = r->want[i] = -1;
}

/* The bar's box, landscape pixels */
static inline void slow_bar_box(const slow_run *r, int *x0, int *y0, int *w, int *h)
{
	*w = slow_px(&r->set, SLOW_BAR_W);
	*h = slow_px(&r->set, SLOW_BAR_H);
	if (*h < 2) *h = 2;
	*x0 = (int)r->W / 2 - *w / 2;
	*y0 = slow_px(&r->set, SLOW_BAR_Y);
}

static inline double slow_root(double v)
{
	double x = v > 1 ? v : 1;

	if (v <= 0) return 0;
	for (int i = 0; i < 24; i++) x = 0.5 * (x + v / x);
	return x;
}

/* The bar: the track, a capsule as tall as the bar, with accent-ink from
 * quarter pixel `a` to `b` of it, cut square as the first start's fill is;
 * every pixel of its box and one round it written, so drawing it again
 * anywhere leaves nothing of where it was. `erase`: the ground there.
 * `alpha` (0 to 256): how much of it is in, as it arrives with the step. */
static inline void slow_bar_put(const slow_run *r, uint32_t *buf, int a, int b, int erase,
                                unsigned alpha)
{
	int x0, y0, w, h;
	double rad, cy, fa, fb;

	slow_bar_box(r, &x0, &y0, &w, &h);
	rad = h / 2.0;
	cy = y0 + rad;
	fa = x0 + a / 4.0;
	fb = x0 + b / 4.0;
	for (int y = y0 - 1; y <= y0 + h; y++)
		for (int x = x0 - 1; x <= x0 + w; x++) {
			double px = x + 0.5, py = y + 0.5, cx = px, d, cov, f;
			uint32_t c;

			if (erase) {
				slow_set_px(buf, r->stride, r->W, r->H, r->turned, x, y, r->ground);
				continue;
			}
			if (cx < x0 + rad) cx = x0 + rad;
			if (cx > x0 + w - rad) cx = x0 + w - rad;
			d = slow_root((px - cx) * (px - cx) + (py - cy) * (py - cy)) - rad;
			cov = 0.5 - d;
			if (cov > 1) cov = 1;
			if (cov < 0) cov = 0;
			/* How much of the pixel the accent-ink covers */
			f = (x + 1 < fb ? x + 1 : fb) - (x > fa ? x : fa);
			if (f < 0) f = 0;
			if (f > 1) f = 1;
			c = slow_mix(r->track, r->fill, (unsigned)(f * 255 + 0.5));
			slow_set_px(buf, r->stride, r->W, r->H, r->turned, x, y,
			            slow_mix(r->ground, c, (unsigned)(cov * 255 + 0.5) * alpha >> 8));
		}
}

/* Where the bar's accent-ink is at `t`, in quarter pixels: the fill to
 * `frac`, or the sweep's quarter of it, across in SLOW_SWEEP_S and back on
 * turn (t^2 (3 - 2t)) */
static inline void slow_bar_at(const slow_run *r, int bar, double frac, double t, int *a, int *b)
{
	int x0, y0, w, h;

	slow_bar_box(r, &x0, &y0, &w, &h);
	if (bar == SLOW_BAR_FILL) {
		*a = 0;
		*b = (int)(frac * w * 4 + 0.5);
		return;
	}
	{
		double k = (t > r->check.t0 ? t - r->check.t0 : 0) / SLOW_SWEEP_S, f;
		long n = (long)k;
		int sw = w / 4;

		f = k - (double)n;
		if (n & 1) f = 1 - f;
		f = f * f * (3 - 2 * f);
		*a = (int)(f * (w - sw) * 4 + 0.5);
		*b = *a + sw * 4;
	}
}

/* The buffer's rows a landscape box covers, merged into [*lo, *hi) */
static inline void slow_rows(const slow_run *r, int x, int y, int w, int h, int *lo, int *hi)
{
	int a, b;

	if (r->turned) { a = (int)r->W - (x + w); b = (int)r->W - x; }
	else { a = y; b = y + h; }
	if (a < 0) a = 0;
	if (b > (int)(r->turned ? r->W : r->H)) b = (int)(r->turned ? r->W : r->H);
	if (a >= b) return;
	if (*hi <= *lo) { *lo = a; *hi = b; return; }
	if (a < *lo) *lo = a;
	if (b > *hi) *hi = b;
}

/* Whether the set has every line the check's numbers need */
static inline int slow_check_lines(const slow_set *set)
{
	for (int id = SLOW_CHK_S; id < SLOW_LINES; id++)
		if (!set->line[id].have) return 0;
	return 1;
}

/* The slots: 0 the first line, 1 the step, 2 the help, each line's numbers
 * in val; and the bar, with its fill. The card's check, when the scripts
 * told of it, has its time in slot 0, the time left or a note in slot 2, and
 * the bar, from when its step shows. */
static inline void slow_want(const slow_run *r, double t, const char *stage, int id[3], int by[3],
                             int val[3][2], int *bar, double *frac)
{
	int top, step, help;

	slow_view(t, slow_stage_line(stage), &top, &step, &help);
	id[0] = top && r->set.line[SLOW_TOP].have ? SLOW_TOP : -1;
	id[1] = step > 0 && r->set.line[step].have ? step : -1;
	id[2] = help && r->set.line[SLOW_STUCK].have ? SLOW_STUCK : -1;
	by[0] = slow_px(&r->set, SLOW_TOP_Y);
	by[1] = slow_px(&r->set, SLOW_LINE_Y);
	by[2] = slow_px(&r->set, SLOW_HELP_Y);
	memset(val, 0, sizeof(int) * 6);
	*bar = SLOW_BAR_NONE;
	*frac = 0;
	if (step == SLOW_CHECK_STEP && r->check.on && slow_check_lines(&r->set)) {
		slow_check_out o;

		slow_check_view(&r->check, t, &o);
		id[0] = o.time_id;
		val[0][0] = o.time_v[0];
		val[0][1] = o.time_v[1];
		id[2] = o.note_id >= 0 && r->set.line[o.note_id].have ? o.note_id : -1;
		val[2][0] = o.note_v[0];
		val[2][1] = o.note_v[1];
		*bar = o.bar;
		*frac = o.frac;
	}
}

/* How far a line that arrived at `at` is in at `t`: 0 to 1 on the out
 * curve (1 - (1 - p)^5) */
static inline double slow_in(double at, double t)
{
	double p = (t - at) / SLOW_QUICK_S, q;

	if (p >= 1.0) return 1.0;
	if (p <= 0.0) return 0.0;
	q = 1.0 - p;
	return 1.0 - q * q * q * q * q;
}

/* The bar's rows from quarter pixel a to b of it (-1: its end), with a
 * pixel either side, into [*lo, *hi) */
static inline void slow_bar_rows(const slow_run *r, int a, int b, int *lo, int *hi)
{
	int x0, y0, w, h;

	slow_bar_box(r, &x0, &y0, &w, &h);
	if (b < 0) b = w * 4;       /* all of it */
	if (a > b) { int s = a; a = b; b = s; }
	slow_rows(r, x0 + a / 4 - 2, y0 - 1, (b - a) / 4 + 5, h + 2, lo, hi);
}

/* One frame at `t`: the lines for `stage`, or the tester's view while
 * `tester` (SELECT held long enough) with the kernel's `lines` and `foot`.
 * Drawn into `buf` every frame (the animation's bands may have written over
 * them); 1 when what shows changed, with the buffer's rows to copy in
 * [*lo, *hi) (left as they were when nothing changed) */
static inline int slow_frame(slow_run *r, uint32_t *buf, double t, const char *stage, int tester,
                             char lines[][160], int nlines, const char *foot, int *lo, int *hi)
{
	int id[3], by[3], val[3][2], changed = 0, cx = (int)r->W / 2, bar, a = 0, b = 0;
	unsigned alpha[3];
	double frac;

	if (!r->have) return 0;
	slow_want(r, t, stage, id, by, val, &bar, &frac);
	if (tester && !r->have_g) tester = 0;
	/* Arriving: a slot's line where there was none starts now; one that
	 * changes in place (the next step, the next second) is simply the next */
	for (int i = 0; i < 3; i++) {
		double in;

		if (id[i] >= 0 && r->want[i] < 0) r->at[i] = t;
		r->want[i] = id[i];
		in = id[i] >= 0 ? slow_in(r->at[i], t) : 1.0;
		alpha[i] = (unsigned)(in * 256.0 + 0.5);
		if (i != 1) by[i] -= slow_px(&r->set, SLOW_DROP_Y) - (int)(slow_px(&r->set, SLOW_DROP_Y) * in + 0.5);
	}
	/* The tester's view goes: the frame's own pixels back under its band */
	if (!tester && r->tester) {
		for (unsigned y = (unsigned)r->tester_y; y < r->H; y++)
			for (unsigned x = 0; x < r->W; x++)
				slow_set_px(buf, r->stride, r->W, r->H, r->turned, (int)x, (int)y,
				            r->under[(size_t)(y - (unsigned)r->tester_y) * r->W + x]);
		slow_rows(r, 0, r->tester_y, (int)r->W, (int)r->H - r->tester_y, lo, hi);
		r->tester = 0;
		r->tester_sig[0] = 0;
		changed = 1;
		for (int i = 0; i < 3; i++) r->id[i] = -1;   /* drawn again below */
		r->bar = SLOW_BAR_NONE;
	}
	/* The tester's view is all there is at the foot: the step is its last
	 * row, and the bar is under its band. The first line and the help, over
	 * Zyper, stay */
	if (tester) {
		id[1] = -1;
		bar = SLOW_BAR_NONE;
	}
	/* Lines that go, move or change: taken away first, before the tester's
	 * band keeps what is under it */
	for (int i = 0; i < 3; i++) {
		slow_comp c;
		int x0, y0, w, h;

		if (r->id[i] < 0 || (r->id[i] == id[i] && r->by[i] == by[i] &&
		                     r->val[i][0] == val[i][0] && r->val[i][1] == val[i][1]))
			continue;
		if (slow_compose(&r->set, r->id[i], r->val[i], &c) == 0) {
			slow_put_comp(&c, buf, r->stride, r->W, r->H, r->turned, r->cx[i], r->by[i], r->ground, 0, 0, 1, 256,
			              &x0, &y0, &w, &h);
			slow_rows(r, x0, y0, w, h, lo, hi);
		}
		r->id[i] = -1;
		changed = 1;
	}
	/* The bar that goes: the ground where it was, before the tester's band
	 * keeps what is under it, as the lines are */
	if (r->bar && !bar) {
		slow_bar_put(r, buf, 0, 0, 1, 256);
		slow_bar_rows(r, 0, -1, lo, hi);
		r->bar = SLOW_BAR_NONE;
		changed = 1;
	}
	if (tester) {
		char sig[64];
		int top;

		snprintf(sig, sizeof sig, "%d:%s:%.40s", nlines, nlines ? lines[nlines - 1] + 1 : "", foot);
		if (!r->tester) {
			r->tester_y = slow_px(&r->set, SLOW_TESTER_TOP_Y);
			if (r->tester_y < 0) r->tester_y = 0;
			if (r->tester_y > (int)r->H) r->tester_y = (int)r->H;
			free(r->under);
			r->under = malloc((size_t)r->W * (r->H - (unsigned)r->tester_y) * 4);
			if (!r->under) return changed;
			for (unsigned y = (unsigned)r->tester_y; y < r->H; y++)
				for (unsigned x = 0; x < r->W; x++)
					r->under[(size_t)(y - (unsigned)r->tester_y) * r->W + x] = r->turned
						? buf[(size_t)(r->W - 1 - x) * r->stride + y] : buf[(size_t)y * r->stride + x];
			r->tester = 1;
		}
		top = r->tester_y;
		slow_tester(&r->g, lines, nlines, foot, buf, r->stride, r->W, r->H, r->turned,
		            r->band, 0xffc3c3ba, r->bright, top);
		if (strcmp(sig, r->tester_sig)) {
			snprintf(r->tester_sig, sizeof r->tester_sig, "%s", sig);
			slow_rows(r, 0, top, (int)r->W, (int)r->H - top, lo, hi);
			changed = 1;
		}
	}
	for (int i = 0; i < 3; i++) {
		slow_comp c;
		int x0, y0, w, h;

		if (id[i] < 0 || (r->keep && r->id[i] == id[i] && r->by[i] == by[i] && r->alpha[i] == alpha[i]))
			continue;
		if (slow_compose(&r->set, id[i], val[i], &c)) continue;
		slow_put_comp(&c, buf, r->stride, r->W, r->H, r->turned, cx, by[i], r->ground,
		              i == 2 ? r->dim : r->soft, r->dim, 0, alpha[i], &x0, &y0, &w, &h);
		if (r->id[i] != id[i] || r->alpha[i] != alpha[i]) {
			slow_rows(r, x0, y0, w, h, lo, hi);
			changed = 1;
		}
		r->id[i] = id[i];
		r->cx[i] = cx;
		r->by[i] = by[i];
		r->alpha[i] = alpha[i];
		r->val[i][0] = val[i][0];
		r->val[i][1] = val[i][1];
	}
	/* The check's bar, drawn whole every frame the buffer does not keep it;
	 * the rows where its accent-ink was and is now when that moved */
	if (bar) {
		slow_bar_at(r, bar, frac, t, &a, &b);
		if (!r->keep || r->bar != bar || r->bar_a != a || r->bar_b != b || r->bar_alpha != alpha[1])
			slow_bar_put(r, buf, a, b, 0, alpha[1]);
		if (r->bar != bar || r->bar_alpha != alpha[1]) {
			slow_bar_rows(r, 0, -1, lo, hi);
			changed = 1;
		} else if (r->bar_a != a || r->bar_b != b) {
			slow_bar_rows(r, r->bar_a < a ? r->bar_a : a, r->bar_b > b ? r->bar_b : b, lo, hi);
			changed = 1;
		}
		r->bar = bar;
		r->bar_a = a;
		r->bar_b = b;
		r->bar_alpha = alpha[1];
	}
	return changed;
}

/* The first start's copy, its bar still SLOW_STALL_S: the help in its line's
 * place, in the line's text-soft, over the copy's own pictures (copy_draw
 * draws them every frame, so this follows it every frame). The rows from the
 * line's top to just over the bar (the first start's 706 less a meta line,
 * to 720; the bar starts at 723)
 * are the ground first, edge to edge: nothing else is in them. Their buffer
 * rows into [*lo, *hi). */
#define SLOW_COPY_TOP 669
#define SLOW_COPY_END 720
static inline void slow_copy_stuck(slow_run *r, uint32_t *buf, int *lo, int *hi)
{
	const slow_line *l = &r->set.line[SLOW_STUCK];
	int y0 = slow_px(&r->set, SLOW_COPY_TOP), y1 = slow_px(&r->set, SLOW_COPY_END);

	if (!r->have || !l->have) return;
	slow_clear(buf, r->stride, r->W, r->H, r->turned, 0, y0, r->W, (unsigned)(y1 - y0), r->ground);
	slow_put(l, buf, r->stride, r->W, r->H, r->turned, (int)r->W / 2, slow_px(&r->set, SLOW_LINE_Y),
	         r->ground, r->soft, r->dim, 0, 256, NULL, NULL);
	slow_rows(r, 0, y0, (int)r->W, y1 - y0, lo, hi);
}

#endif

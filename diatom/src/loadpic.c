/* SPDX-License-Identifier: GPL-3.0-only */
/* The loading picture's file and its frames. See src/loadpic.h. */
#include "loadpic.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rd16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static uint32_t rd32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* `n` pixels at `*at` of the file, moved past; NULL when the file is short.
 * The pixels are the file's own bytes: 4-aligned, as the header is 44 and
 * every part after it is whole pixels, and little-endian as the devices are. */
static uint32_t *take_px(uint8_t *mem, size_t len, size_t *at, size_t n)
{
	uint32_t *p;

	/* `*at` past the end is a file too short, never a wrapped length */
	if (*at > len || n > (len - *at) / 4) return NULL;
	p = (uint32_t *)(void *)(mem + *at);
	*at += n * 4;
	return p;
}

void loadpic_free(loadpic *p)
{
	if (!p) return;
	free(p->mem);
	memset(p, 0, sizeof *p);
}

#define WHY(...) do { if (why && why_n) snprintf(why, why_n, __VA_ARGS__); } while (0)

bool loadpic_parse(uint8_t *mem, size_t n, int w, int h, uint32_t seq, loadpic *out,
                   char *why, size_t why_n)
{
	size_t at = LOADPIC_HEAD, area;
	unsigned flags;
	int i;

	memset(out, 0, sizeof *out);
	out->mem = mem;
	if (!mem || n < LOADPIC_HEAD || memcmp(mem, LOADPIC_MAGIC, 4) != 0) {
		WHY("not a loading picture");
		return false;
	}
	if (rd16(mem + 4) != LOADPIC_VERSION) {
		WHY("version %u, not %d", rd16(mem + 4), LOADPIC_VERSION);
		return false;
	}
	out->w = (int)rd16(mem + 6);
	out->h = (int)rd16(mem + 8);
	out->seq = rd32(mem + 10);
	if (out->seq != seq) {
		WHY("it answers request %u, not %u", (unsigned)out->seq, (unsigned)seq);
		return false;
	}
	if (out->w != w || out->h != h || w <= 0 || h <= 0 || w > LOADPIC_MAX_W || h > LOADPIC_MAX_H) {
		WHY("%dx%d, not the surface's %dx%d", out->w, out->h, w, h);
		return false;
	}
	flags = rd16(mem + 14);
	out->bar_x = (int)rd16(mem + 16);
	out->bar_y = (int)rd16(mem + 18);
	out->bar_w = (int)rd16(mem + 20);
	out->bar_h = (int)rd16(mem + 22);
	out->bar_color = rd32(mem + 24);
	out->sweep_ms = rd16(mem + 28);
	out->sprite_n = (int)rd16(mem + 30);
	out->sprite_x = (int)rd16(mem + 32);
	out->sprite_y = (int)rd16(mem + 34);
	out->sprite_w = (int)rd16(mem + 36);
	out->sprite_h = (int)rd16(mem + 38);
	out->sprite_fps = (int)rd16(mem + 40);
	out->words_n = (int)rd16(mem + 42);
	if (out->bar_w && (out->bar_x + out->bar_w > w || out->bar_y + out->bar_h > h || out->bar_h <= 0)) {
		WHY("its bar is off the picture");
		return false;
	}
	if (out->sprite_n > LOADPIC_SPRITES || out->words_n > LOADPIC_WORDS ||
	    (out->sprite_n && (out->sprite_w <= 0 || out->sprite_h <= 0 || out->sprite_fps <= 0 ||
	                       out->sprite_x + out->sprite_w > w || out->sprite_y + out->sprite_h > h))) {
		WHY("its sprite or its words are more than it may hold, or off the picture");
		return false;
	}
	area = (size_t)w * (size_t)h;
	if (!(out->to = take_px(mem, n, &at, area)) ||
	    ((flags & LOADPIC_FROM) && !(out->from = take_px(mem, n, &at, area))) ||
	    (out->sprite_n && !(out->sprite = take_px(mem, n, &at, (size_t)out->sprite_n *
	                                              (size_t)out->sprite_w * (size_t)out->sprite_h)))) {
		WHY("the file is short");
		return false;
	}
	for (i = 0; i < out->words_n; i++) {
		loadpic_words *wd = &out->words[i];

		/* The whole head, its padding too, before any of it is read:
		 * `at` is never past `n` (take_px holds it there) */
		if (at > n || n - at < 12) {
			WHY("the file is short");
			return false;
		}
		wd->stage = (int)rd16(mem + at);
		wd->x = (int)rd16(mem + at + 2);
		wd->y = (int)rd16(mem + at + 4);
		wd->w = (int)rd16(mem + at + 6);
		wd->h = (int)rd16(mem + at + 8);
		at += 12;
		if (wd->w <= 0 || wd->h <= 0 || wd->x + wd->w > w || wd->y + wd->h > h) {
			WHY("its words for stage %d are off the picture", wd->stage);
			return false;
		}
		/* the words' rows keep the pixels 4-aligned: 10 bytes of head and
		 * two of padding, taken above */
		if (!(wd->px = take_px(mem, n, &at, (size_t)wd->w * (size_t)wd->h))) {
			WHY("the file is short");
			return false;
		}
	}
	return true;
}

/* ---- the frame -------------------------------------------------------------- */

/* `a` toward `b` by `k` of 256 */
static inline uint32_t mix(uint32_t a, uint32_t b, unsigned k)
{
	uint32_t rb = ((a & 0xFF00FFu) * (256 - k) + (b & 0xFF00FFu) * k) >> 8;
	uint32_t g  = ((a & 0x00FF00u) * (256 - k) + (b & 0x00FF00u) * k) >> 8;

	return (rb & 0xFF00FFu) | (g & 0x00FF00u);
}

/* `src`'s color over `dst` at `alpha` of 255 */
static inline uint32_t over(uint32_t dst, uint32_t src, unsigned alpha)
{
	return alpha >= 255 ? (src & 0xFFFFFFu) : mix(dst, src, alpha + (alpha >> 7));
}

/* A picture of straight-alpha pixels over the frame at (x, y), at `share`
 * of its own alpha, 0 to 256 */
static void blit(uint32_t *out, int ow, const uint32_t *px, int x, int y, int w, int h,
                 unsigned share)
{
	int i, j;

	for (j = 0; j < h; j++) {
		uint32_t *o = out + (size_t)(y + j) * (size_t)ow + x;
		const uint32_t *s = px + (size_t)j * (size_t)w;

		for (i = 0; i < w; i++) {
			unsigned a = ((s[i] >> 24) * share) >> 8;

			if (a) o[i] = over(o[i], s[i], a);
		}
	}
}

static double turn(double t)
{
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return t * t * (3 - 2 * t);
}

void loadpic_bar_span(int w, unsigned t_ms, unsigned sweep_ms, double progress,
                      double *x0, double *x1)
{
	if (progress >= 0) {
		*x0 = 0;
		*x1 = (progress > 1 ? 1 : progress) * w;
		return;
	}
	{
		double p = sweep_ms ? fmod((double)t_ms / sweep_ms, 2.0) : 0.0;
		double left = turn(p < 1 ? p : 2 - p) * 0.75 * w;

		*x0 = left;
		*x1 = left + 0.25 * w;
	}
}

/* The bar's lit part: a capsule from x0 to x1 of the bar's line, its ends
 * round (radius half its height) and their edges anti-aliased */
static void bar(const loadpic *p, uint32_t *out, double x0, double x1, unsigned share)
{
	const double r = p->bar_h / 2.0;
	const unsigned ca = p->bar_color >> 24;
	double a0, a1;
	int x, y, from, to;

	if (x1 - x0 <= 0) return;
	/* The capsule's straight part, its ends' centers; a part shorter than
	 * the height is a dot at its middle */
	a0 = x0 + r;
	a1 = x1 - r;
	if (a1 < a0) a0 = a1 = (x0 + x1) / 2;
	from = (int)floor(x0);
	to = (int)ceil(x1);
	if (from < 0) from = 0;
	if (to > p->bar_w) to = p->bar_w;
	for (y = 0; y < p->bar_h; y++) {
		uint32_t *o = out + (size_t)(p->bar_y + y) * (size_t)p->w + p->bar_x;
		double cy = y + 0.5 - r;

		for (x = from; x < to; x++) {
			double cx = x + 0.5, dx = cx < a0 ? a0 - cx : cx > a1 ? cx - a1 : 0;
			double d = sqrt(dx * dx + cy * cy), cov = r - d + 0.5;
			unsigned a;

			if (cov <= 0) continue;
			if (cov > 1) cov = 1;
			a = (unsigned)(cov * ca * share / 256.0 + 0.5);
			if (a) o[x] = over(o[x], p->bar_color, a > 255 ? 255 : a);
		}
	}
}

void loadpic_frame(const loadpic *p, uint32_t *out, unsigned t_ms, unsigned in_ms,
                   int stage, double progress)
{
	const size_t area = (size_t)p->w * (size_t)p->h;
	unsigned share = 256;
	int i;

	if (p->from && in_ms && t_ms < in_ms) share = t_ms * 256u / in_ms;
	if (share >= 256) {
		memcpy(out, p->to, area * 4);
	} else {
		for (size_t k = 0; k < area; k++) out[k] = mix(p->from[k], p->to[k], share);
	}
	if (p->bar_w) {
		double x0, x1;

		loadpic_bar_span(p->bar_w, t_ms, p->sweep_ms, progress, &x0, &x1);
		bar(p, out, x0, x1, share);
	}
	if (p->sprite_n) {
		int f = (int)((unsigned long long)t_ms * (unsigned)p->sprite_fps / 1000u % (unsigned)p->sprite_n);

		blit(out, p->w, p->sprite + (size_t)f * (size_t)p->sprite_w * (size_t)p->sprite_h,
		     p->sprite_x, p->sprite_y, p->sprite_w, p->sprite_h, share);
	}
	for (i = 0; i < p->words_n; i++)
		if (p->words[i].stage == stage) {
			const loadpic_words *wd = &p->words[i];

			blit(out, p->w, wd->px, wd->x, wd->y, wd->w, wd->h, share);
			break;
		}
}

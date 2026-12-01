/* SPDX-License-Identifier: GPL-3.0-only */
/* The loading picture's file and frames (src/loadpic.h), offline: a file made
 * here as the launcher writes one, read back, and its frames held pixel by
 * pixel - the load-in from what the panel showed, the bar's fill and sweep,
 * the sprite's frame and the stage's words. And the files it must refuse. */
#include "loadpic.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void check(const char *what, int ok)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

typedef struct { uint8_t *p; size_t n; } buf;

static void put(buf *b, const void *src, size_t n)
{
	b->p = realloc(b->p, b->n + n);
	memcpy(b->p + b->n, src, n);
	b->n += n;
}
static void put16(buf *b, unsigned v) { uint8_t x[2] = { (uint8_t)v, (uint8_t)(v >> 8) }; put(b, x, 2); }
static void put32(buf *b, uint32_t v)
{
	uint8_t x[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
	put(b, x, 4);
}
static void fill(buf *b, size_t n, uint32_t px) { while (n--) put32(b, px); }

#define W 64
#define H 48
#define TO    0xFF102030u
#define FROM  0xFFF0E0D0u
#define BAR   0xFF80FF00u
#define WORDS 0xFFFFFFFFu
#define SPRITE_A 0xFF0000FFu
#define SPRITE_B 0xFFFF0000u

/* A picture as the launcher writes it: `from` or not, a bar 40 x 4 at 12,30,
 * a two-frame sprite 4 x 4 at 2,2 at 10 fps, the load's words for UNPACK
 * and LOAD (8 x 2 at 20,40, the LOAD's half see-through) */
static buf make(uint32_t seq, int w, int h, int with_from)
{
	buf b = { NULL, 0 };

	put(&b, "DTLD", 4);
	put16(&b, 1);
	put16(&b, (unsigned)w);
	put16(&b, (unsigned)h);
	put32(&b, seq);
	put16(&b, with_from ? LOADPIC_FROM : 0);
	put16(&b, 12); put16(&b, 30); put16(&b, 40); put16(&b, 4);
	put32(&b, BAR);
	put16(&b, 1200);
	put16(&b, 2); put16(&b, 2); put16(&b, 2); put16(&b, 4); put16(&b, 4); put16(&b, 10);
	put16(&b, 2);
	fill(&b, (size_t)w * h, TO);
	if (with_from) fill(&b, (size_t)w * h, FROM);
	fill(&b, 16, SPRITE_A);
	fill(&b, 16, SPRITE_B);
	put16(&b, LOADPIC_UNPACK); put16(&b, 20); put16(&b, 40); put16(&b, 8); put16(&b, 2); put16(&b, 0);
	fill(&b, 16, WORDS);
	put16(&b, LOADPIC_LOAD); put16(&b, 20); put16(&b, 40); put16(&b, 8); put16(&b, 2); put16(&b, 0);
	fill(&b, 16, 0x80000000u);
	return b;
}

static int near(uint32_t a, uint32_t b, int d)
{
	for (int k = 0; k < 24; k += 8)
		if (abs((int)((a >> k) & 255) - (int)((b >> k) & 255)) > d) return 0;
	return 1;
}

int main(void)
{
	static uint32_t out[W * H];
	char why[128];
	loadpic p;
	buf b;
	double x0, x1;

	printf("loadpic:\n");

	b = make(7, W, H, 1);
	check("a picture for this request and this surface is read",
	      loadpic_parse(b.p, b.n, W, H, 7, &p, why, sizeof why) &&
	      p.from && p.bar_w == 40 && p.sprite_n == 2 && p.words_n == 2);

	loadpic_frame(&p, out, 0, 200, LOADPIC_UNPACK, -1);
	check("at the load-in's start the frame is what the panel showed", near(out[0], FROM, 1));
	loadpic_frame(&p, out, 100, 200, LOADPIC_UNPACK, -1);
	check("halfway, half of each",
	      near(out[0], ((((FROM >> 16 & 255) + (TO >> 16 & 255)) / 2) << 16) |
	                   ((((FROM >> 8 & 255) + (TO >> 8 & 255)) / 2) << 8) |
	                   (((FROM & 255) + (TO & 255)) / 2), 2));
	loadpic_frame(&p, out, 200, 200, LOADPIC_UNPACK, -1);
	check("at its end the picture alone", (out[0] & 0xFFFFFF) == (TO & 0xFFFFFF));

	loadpic_frame(&p, out, 500, 200, LOADPIC_UNPACK, 0.5);
	check("a zip half done fills the bar's first half",
	      (out[(30 + 2) * W + 12 + 10] & 0xFFFFFF) == (BAR & 0xFFFFFF) &&
	      (out[(30 + 2) * W + 12 + 30] & 0xFFFFFF) == (TO & 0xFFFFFF));
	check("its ends are round: the corner pixel is not the bar's",
	      (out[30 * W + 12] & 0xFFFFFF) != (BAR & 0xFFFFFF));
	check("the stage's words are drawn", (out[40 * W + 21] & 0xFFFFFF) == 0xFFFFFF);
	loadpic_frame(&p, out, 500, 200, LOADPIC_LOAD, -1);
	check("another stage's words in their place, half see-through",
	      near(out[40 * W + 21], 0x000000 | ((TO & 0xFEFEFE) >> 1), 2));
	loadpic_frame(&p, out, 500, 200, LOADPIC_RESTORE, -1);
	check("a stage with no words draws none", (out[40 * W + 21] & 0xFFFFFF) == (TO & 0xFFFFFF));

	loadpic_frame(&p, out, 0 + 200, 200, LOADPIC_LOAD, -1);
	check("the sprite's first frame at 0.2 s (10 fps, 2 frames: frame 0)",
	      (out[2 * W + 2] & 0xFFFFFF) == (SPRITE_A & 0xFFFFFF));
	loadpic_frame(&p, out, 300, 200, LOADPIC_LOAD, -1);
	check("and its second at 0.3 s", (out[2 * W + 2] & 0xFFFFFF) == (SPRITE_B & 0xFFFFFF));

	loadpic_bar_span(400, 0, 1200, -1, &x0, &x1);
	check("the sweep starts at the bar's left, a quarter long", x0 == 0 && x1 == 100);
	loadpic_bar_span(400, 1200, 1200, -1, &x0, &x1);
	check("one crossing later it ends at the right", fabs(x1 - 400) < 1e-9);
	loadpic_bar_span(400, 2400, 1200, -1, &x0, &x1);
	check("and comes back", fabs(x0) < 1e-9);
	loadpic_bar_span(400, 600, 1200, -1, &x0, &x1);
	check("halfway across it is in the middle", fabs((x0 + x1) / 2 - 200) < 1e-9);
	loadpic_free(&p);

	b = make(7, W, H, 0);
	loadpic_parse(b.p, b.n, W, H, 7, &p, why, sizeof why);
	loadpic_frame(&p, out, 0, 200, LOADPIC_UNPACK, -1);
	check("with nothing to come in over, the picture at once", (out[0] & 0xFFFFFF) == (TO & 0xFFFFFF));
	loadpic_free(&p);

	b = make(6, W, H, 1);
	check("the last request's picture is not this one's",
	      !loadpic_parse(b.p, b.n, W, H, 7, &p, why, sizeof why) && strstr(why, "answers request"));
	loadpic_free(&p);
	b = make(7, W, H, 1);
	check("another surface's picture is refused",
	      !loadpic_parse(b.p, b.n, W + 8, H, 7, &p, why, sizeof why));
	loadpic_free(&p);
	b = make(7, W, H, 1);
	check("a file cut short is refused", !loadpic_parse(b.p, b.n - 3, W, H, 7, &p, why, sizeof why));
	loadpic_free(&p);
	/* Cut inside the second words' head, inside its padding and right at
	 * its start: each refused, nothing read past the file (the check is
	 * built with ASan and UBSan, which say so if it is) */
	{
		size_t words2 = 0, cut[] = { 4, 10, 11, 0 };
		int k;

		b = make(7, W, H, 1);
		/* the second words' head: 16 pixels from the end, then 12 bytes */
		words2 = b.n - 16 * 4 - 12;
		free(b.p);
		for (k = 0; k < 4; k++) {
			b = make(7, W, H, 1);
			check(cut[k] == 0 ? "a file ending right at a words' head is refused"
			      : cut[k] < 10 ? "a file ending inside a words' head is refused"
			                    : "a file ending inside a words' padding is refused",
			      !loadpic_parse(b.p, words2 + cut[k], W, H, 7, &p, why, sizeof why) &&
			      strstr(why, "short"));
			loadpic_free(&p);
		}
	}
	b = make(7, W, H, 1);
	b.p[0] = 'X';
	check("a file that is no picture is refused", !loadpic_parse(b.p, b.n, W, H, 7, &p, why, sizeof why));
	loadpic_free(&p);

	printf(fails ? "loadpic: %d failed\n" : "loadpic: all passed\n", fails);
	return fails != 0;
}

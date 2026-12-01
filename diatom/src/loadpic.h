/* SPDX-License-Identifier: GPL-3.0-only */
/* The loading picture's file and its frames: what src/loading.h shows while a
 * game's start or resume is still loading after the launcher's hold.
 *
 * Diatom has no font and no design, so the launcher draws the picture and
 * this carries the pixels, as the overlay does (main.c). What moves is
 * Diatom's, because the launcher may not present while a game has the
 * display: the picture coming in over what the panel showed, a bar along a
 * line the launcher placed (filled by a zip's progress, or a quarter of it
 * sweeping where the end is not known), a sprite's frames, and the words for
 * the stage the load is in, each line the launcher drew. Plain C, no SDL:
 * test/loadpic_test.c.
 *
 * The file, little-endian, written whole and renamed into place:
 *
 *   0   "DTLD"
 *   4   u16  version, 1
 *   6   u16  w, h         the surface's size, which LOADING asked for
 *   10  u32  seq          the LOADING it answers (a later one makes it stale)
 *   14  u16  flags        LOADPIC_FROM: a `from` picture follows `to`
 *   16  u16  bar x, y, w, h        the bar's line in the picture; w 0: none
 *   24  u32  bar color             0xAARRGGBB, its fill and its sweep
 *   28  u16  sweep ms              one crossing of the sweep (there and back
 *                                  is two)
 *   30  u16  sprite n, x, y, w, h, fps   n 0: none
 *   42  u16  words n
 *   44  to:     w * h pixels, 0xAARRGGBB, opaque
 *       from:   w * h pixels, when LOADPIC_FROM: what the panel showed, which
 *               `to` comes in over (the load-in)
 *       sprite: n frames of sprite w * h pixels, straight alpha
 *       words:  n times u16 stage (loadpic_stage), x, y, w, h and a u16 0
 *               (the pixels stay 4-aligned), then w * h pixels, straight
 *               alpha */
#ifndef DIATOM_LOADPIC_H
#define DIATOM_LOADPIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOADPIC_MAGIC   "DTLD"
#define LOADPIC_VERSION 1
#define LOADPIC_HEAD    44
#define LOADPIC_FROM    1u
/* The largest a picture may be: the widest surface and more */
#define LOADPIC_MAX_W   2048
#define LOADPIC_MAX_H   2048
#define LOADPIC_SPRITES 32
#define LOADPIC_WORDS   8

/* What the load is doing, which picks the words. A start goes through the
 * first three (a zip unpacked, the game loaded, its resume state put back);
 * a resume from the menu is one line the launcher chose (RESUME). */
typedef enum {
	LOADPIC_UNPACK = 1,
	LOADPIC_LOAD,
	LOADPIC_RESTORE,
	LOADPIC_RESUME,
	LOADPIC_STAGES
} loadpic_stage;

typedef struct {
	int stage, x, y, w, h;
	uint32_t *px;
} loadpic_words;

typedef struct {
	int w, h;
	uint32_t seq;
	uint32_t *to, *from;              /* from NULL: none */
	int bar_x, bar_y, bar_w, bar_h;   /* bar_w 0: none */
	uint32_t bar_color;
	unsigned sweep_ms;
	int sprite_n, sprite_x, sprite_y, sprite_w, sprite_h, sprite_fps;
	uint32_t *sprite;                 /* sprite_n frames, one after another */
	int words_n;
	loadpic_words words[LOADPIC_WORDS];
	uint8_t *mem;                     /* the file, which the pointers are into */
} loadpic;

/* The file's bytes as a picture of `w` x `h` answering `seq`: false, and
 * `why` said, for one that is not one, is another size or answers another
 * request. `mem` is taken: freed by loadpic_free whatever this returns. */
bool loadpic_parse(uint8_t *mem, size_t n, int w, int h, uint32_t seq, loadpic *out,
                   char *why, size_t why_n);
void loadpic_free(loadpic *p);

/* The frame `t_ms` after the picture came, into `out` (w * h XRGB8888):
 * `to` over `from` at the load-in's share (`in_ms` long, linear; whole at
 * once with no `from`), then the bar, the sprite's frame and the words for
 * `stage` at the same share. `progress` is how far a zip has got, 0 to 1,
 * which fills the bar from its start; below 0 the end is not known and a
 * quarter of the bar sweeps across it and back. */
void loadpic_frame(const loadpic *p, uint32_t *out, unsigned t_ms, unsigned in_ms,
                   int stage, double progress);

/* The bar's lit part `t_ms` into a sweep of `sweep_ms`, or at `progress`,
 * as the start and end x of a bar `w` long: a quarter of it, its left edge
 * going from 0 to three quarters and back on the turn curve. */
void loadpic_bar_span(int w, unsigned t_ms, unsigned sweep_ms, double progress,
                      double *x0, double *x1);

#endif

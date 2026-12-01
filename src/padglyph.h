/* SPDX-License-Identifier: GPL-3.0-only */
/* The buttons that are shapes and no letters: the PlayStation's cross,
 * circle, triangle and square; and the d-pad's arrows, below.
 *
 * Written in a string as code points of Unicode's private use area, which no
 * face here has a glyph for: ui.c draws each one as its shape wherever text
 * is drawn or measured, as it draws the word MENU as the Pixel 2's key, in
 * the text's own color, at the text's size, so it reads in either theme and
 * is as crisp as the letters beside it. A pair of them is PAD_CIRCLE "/"
 * PAD_CROSS to the pages, and the same in every language: a shape needs no
 * translating.
 *
 * Here alone and with no SDL, so src/controls.c and the checks can name them
 * (2026-11-07). */
#ifndef ZYPEROS_PADGLYPH_H
#define ZYPEROS_PADGLYPH_H

#define PAD_CROSS    "\xEE\x80\x80"   /* U+E000 */
#define PAD_CIRCLE   "\xEE\x80\x81"   /* U+E001 */
#define PAD_TRIANGLE "\xEE\x80\x82"   /* U+E002 */
#define PAD_SQUARE   "\xEE\x80\x83"   /* U+E003 */

/* And the four arrows, which are Unicode's own (U+2190 to U+2193) but which
 * no face here has either: Lexend has none, nor do the Noto cuts or Caveat.
 * Text the launcher does not write carries them, a core's words for its
 * values above all (mGBA's Game Boy palettes, "GBC Gray \u2190B", the d-pad
 * and the button held at a Game Boy Color's boot), and they were boxes. So
 * ui.c draws them as it draws the pad's shapes, in the text's color at the
 * text's size: whoever wrote them, wherever they are drawn (2026-12-01). */
#define PAD_LEFT     "\xE2\x86\x90"   /* U+2190 */
#define PAD_UP       "\xE2\x86\x91"   /* U+2191 */
#define PAD_RIGHT    "\xE2\x86\x92"   /* U+2192 */
#define PAD_DOWN     "\xE2\x86\x93"   /* U+2193 */

/* The shape at the start of `p`: 0 cross, 1 circle, 2 triangle, 3 square
 * (first byte 0xEE), 4 left, 5 up, 6 right, 7 down (first byte 0xE2), or -1
 * for none. Three bytes each. */
#define PAD_GLYPHS 8
static inline int pad_glyph_at(const char *p)
{
	const unsigned char *u = (const unsigned char *)p;

	if (u[0] == 0xEE && u[1] == 0x80 && u[2] >= 0x80 && u[2] <= 0x83) return u[2] - 0x80;
	if (u[0] == 0xE2 && u[1] == 0x86 && u[2] >= 0x90 && u[2] <= 0x93) return 4 + (u[2] - 0x90);
	return -1;
}

/* The first shape at or after `p`, or NULL */
static inline const char *pad_glyph_next(const char *p)
{
	for (; *p; p++)
		if ((*p == '\xEE' || *p == '\xE2') && pad_glyph_at(p) >= 0) return p;
	return NULL;
}

#endif

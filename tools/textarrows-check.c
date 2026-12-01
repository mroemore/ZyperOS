/* SPDX-License-Identifier: GPL-3.0-only */
/* The four arrows, ← ↑ → ↓ (U+2190 to U+2193), in text the launcher did not
 * write: drawn as shapes (src/padglyph.h, ui.c's shape marks), never boxes.
 *
 * No face ZyperOS ships has them: Lexend's two weights, the Chinese and
 * Japanese cuts and Caveat. mGBA names its Game Boy Color palettes for the
 * d-pad and the button held at the boot ("GBC Gray ←B"), and the Core
 * Settings page drew each arrow as the face's empty box (2026-11-30). So:
 *
 *   - no face has them, which is why they are shapes (a face that gains
 *     them fails here, and the shape may go);
 *   - each measures as a shape does, the PlayStation's cross's width, so a
 *     row fits and centers it;
 *   - each is drawn with ink, in the text's color, and the four differ: the
 *     left's ink leans left, the right's right, the up's up, the down's
 *     down;
 *   - a line with one measures as its letters and one shape. */
#include "../src/ui.h"
#include "../src/design.h"
#include "../src/padglyph.h"
#include <stdio.h>
#include <string.h>

static int fails;

static void ck(int ok, const char *what)
{
	if (!ok) {
		fprintf(stderr, "FAIL %s\n", what);
		fails++;
	}
}

static const char *const FACES[] = {
	DS_FONT_REGULAR, DS_FONT_SEMIBOLD, DS_FONT_CJK, DS_FONT_CJK_TITLE, DS_FONT_JA, DS_FONT_JA_TITLE, "hand.ttf",
};

/* Where the ink of `s` lies, from its box's middle: x and y, each -1 to 1 */
static bool ink_lean(TTF_Font *f, const char *s, float *lx, float *ly)
{
	SDL_Surface *t = ui_text_surface(f, s, (SDL_Color){ 255, 255, 255, 255 });
	double sx = 0, sy = 0, sum = 0;

	if (!t) return false;
	SDL_LockSurface(t);
	for (int y = 0; y < t->h; y++)
		for (int x = 0; x < t->w; x++) {
			Uint8 r, g, b, a;

			SDL_GetRGBA(((Uint32 *)((Uint8 *)t->pixels + y * t->pitch))[x], t->format, &r, &g, &b, &a);
			sx += a * (x - t->w / 2.0);
			sy += a * (y - t->h / 2.0);
			sum += a;
		}
	SDL_UnlockSurface(t);
	if (sum > 0) {
		*lx = (float)(sx / sum / (t->w / 2.0));
		*ly = (float)(sy / sum / (t->h / 2.0));
	}
	SDL_FreeSurface(t);
	return sum > 0;
}

int main(void)
{
	static const char *const ARROW[4] = { PAD_LEFT, PAD_UP, PAD_RIGHT, PAD_DOWN };
	static const char *const NAME[4] = { "left", "up", "right", "down" };
	float lx[4] = { 0 }, ly[4] = { 0 };
	SDL_Surface *surface;
	SDL_Renderer *r;
	TTF_Font *f;
	char what[160];

	if (SDL_Init(0) != 0) return 1;
	surface = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_ARGB8888);
	r = surface ? SDL_CreateSoftwareRenderer(surface) : NULL;
	if (!r || !ui_init(r, "res/fonts/menu.ttf")) {
		fprintf(stderr, "FAIL the launcher's faces would not open\n");
		return 1;
	}
	for (size_t i = 0; i < sizeof FACES / sizeof FACES[0]; i++) {
		char path[256];
		TTF_Font *g;

		snprintf(path, sizeof path, "res/fonts/%s", FACES[i]);
		if (!(g = TTF_OpenFont(path, 20))) {
			snprintf(what, sizeof what, "%s would not open", path);
			ck(0, what);
			continue;
		}
		for (Uint32 c = 0x2190; c <= 0x2193; c++) {
			snprintf(what, sizeof what, "%s has U+%04X, so the shape for it may go", FACES[i], (unsigned)c);
			ck(!TTF_GlyphIsProvided32(g, c), what);
		}
		TTF_CloseFont(g);
	}

	f = ui_font(UI_F_MENU);
	for (int k = 0; k < 4; k++) {
		snprintf(what, sizeof what, "the %s arrow measures as a shape (the cross)", NAME[k]);
		ck(ui_text_width(f, ARROW[k]) == ui_text_width(f, PAD_CROSS), what);
		snprintf(what, sizeof what, "the %s arrow is drawn, with ink", NAME[k]);
		ck(ink_lean(f, ARROW[k], &lx[k], &ly[k]), what);
	}
	ck(lx[0] < -0.03f && lx[2] > 0.03f, "the left arrow's ink leans left, the right's right");
	ck(ly[1] < ly[3] - 0.03f, "the up arrow's ink sits higher than the down's");
	{
		const char *row = "GBC Gray " PAD_LEFT "B";
		int want = ui_text_width(f, "GBC Gray ") + ui_text_width(f, PAD_CROSS) + ui_text_width(f, "B");
		int got = ui_text_width(f, row);

		snprintf(what, sizeof what, "mGBA's \"GBC Gray \xE2\x86\x90" "B\" measures as its letters and one shape: %d, want %d (+-2)",
		         got, want);
		ck(got >= want - 2 && got <= want + 2, what);
	}
	ui_quit();
	SDL_DestroyRenderer(r);
	SDL_FreeSurface(surface);
	SDL_Quit();
	if (fails) {
		fprintf(stderr, "check-textarrows: %d failed\n", fails);
		return 1;
	}
	printf("check-textarrows: the four arrows no face has are drawn as shapes, each its own way\n");
	return 0;
}

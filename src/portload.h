/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTLOAD_H
#define ZYPEROS_PORTLOAD_H

/* What the panel shows while a port loads (DESIGN.md 11.11), saved for
 * plastron's splash. Each is described in src/portload.c. */
#include "app.h"
#include "config.h"

#include <stdbool.h>

/* The screen for game `i` of the shelf, drawn; true when every line held
 * its contrast, false (said on stderr) fails --portload's shot */
bool port_loading_draw(app *a, const system_cfg *s, int i);
/* The line port_loading_draw writes: false the start's ("Starting. This can
 * take a minute."), true the one after a minute ("Still starting. Hold MENU
 * and START to go back.") */
extern bool g_port_loading_later;
/* The still for the game under the cursor, written for splash */
void port_loading_screen(app *a, const system_cfg *s);
/* The letters and the box splash draws the port's latest output with, for
 * the last screen port_loading_draw drew, written to `path`; false and no
 * file when it could not be written */
bool port_out_write(const char *path);

/* The parts a game's loading picture shares with this screen
 * (src/loadstate.c): game `i`'s cover as this screen gets it (the shelf's
 * card, else its art read now, else a card made for it; `*own` when the
 * caller must destroy it), its backdrop (the cover blurred under the
 * ground's scrim, read once and drawn over the whole target with its scrim
 * at `floor` and up; NULL draws the plain ground; free() it), the scrim's
 * opacity `y` units down, and the lowest contrast color `c` has over any
 * pixel of `q` in the target now (0 when it cannot be read) */
SDL_Texture *loading_cover(app *a, int i, int *tw, int *th, float *cb, bool *own);
void *loading_backdrop_read(app *a, SDL_Texture *cover, int tw, int th);
void loading_backdrop_draw(app *a, void *grid, float floor);
float loading_scrim_at(float y, float floor);
float loading_worst(app *a, const SDL_Rect *q, SDL_Color c);

#endif

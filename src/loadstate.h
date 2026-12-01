/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LOADSTATE_H
#define ZYPEROS_LOADSTATE_H

/* A game's loading state (DESIGN.md 11.73): what the panel shows while a
 * Diatom game's start or resume is still loading.
 *
 * Nothing changes for a start or a resume that is done within **hold-load**
 * (500 ms): the shelf's last frame stays on the panel until the game's
 * first, as it always did, and a resume's last frame is now the paused game
 * itself, never black. As the load starts Diatom asks for a picture
 * (LOADING), which this draws off the panel and writes for it
 * (diatom/src/loadpic.h) while the hold runs, stopping at once when the
 * load's RUNNING or an ERROR comes (plat_resident_load_over); past the hold Diatom shows
 * it, coming in over **load-in**: the launcher may not present while a game
 * has the display, so what moves is Diatom's.
 *
 * My picks in the loading lab (2026-11-30): after 500 ms; a start's cover
 * zooms in and stays (the lab's zoom option at its end, which is all a
 * start past the hold can show, as the zoom itself would cost every start
 * its 190 ms), on the cover's backdrop, with the game's name, a bar that
 * fills while a zip unpacks and sweeps for the rest, and a line that says
 * what the load is doing; a resume dims the paused frame under the in-game
 * menu's scrim, with Zyper's loading loop and its line. */

#include <stdbool.h>
#include <stddef.h>

#include "app.h"

/* What a resume from the in-game menu does, for its line */
typedef enum {
	LOADSTATE_CONTINUE,   /* "Resuming." */
	LOADSTATE_LOAD,       /* "Loading the save state." */
	LOADSTATE_RESET       /* "Starting again." */
} loadstate_resume_kind;

/* Where the picture is written, for RUN's and RESUMING's loading= */
const char *loadstate_path(void);
/* RUN's keys for a start's picture, added to `keys` (tab-separated, as
 * plat_resident_run_keys takes them), for the game under the shelf's
 * cursor, which the picture is drawn for if Diatom asks */
void loadstate_start(app *a, char *keys, size_t n);
/* A resume from the paused game: RESUMING, with the picture's keys, after
 * the launcher's last frame (the paused one) and before what the resume
 * does (LOAD, RESET) and RESUME. Lets the display go. */
void loadstate_resume(app *a, loadstate_resume_kind kind);
/* Diatom's LOADING (plat_resident_on_loading), as a load starts: the
 * picture for the start or resume last begun, `w` x `h`, written to `path`
 * for request `seq`; nothing written once the load has ended */
void loadstate_answer(const char *path, int w, int h, unsigned seq, const char *stage);

/* The picture as Diatom shows it once it has come in, drawn into the
 * current target in units, for --loadstate's shots: a start's for the game
 * under the cursor at `stage` ("unpack", "load", "restore"), its bar at
 * `fill` (0 to 1) or sweeping at `at_ms` (fill below 0); or a resume's
 * `kind` over `paused`. False when a line did not hold its contrast. */
bool loadstate_draw_start(app *a, const char *stage, float fill, unsigned at_ms);
bool loadstate_draw_resume(app *a, loadstate_resume_kind kind, SDL_Texture *paused, unsigned at_ms);

#endif

/* SPDX-License-Identifier: GPL-3.0-only */
/* A game's loading state: what the panel shows while a start or a resume is
 * still loading after the launcher's hold (ZyperOS's DESIGN.md 11.73).
 *
 * Until RUNNING a start's panel is the launcher's last frame, which stays
 * up while Diatom unzips and loads; a resume's is the paused frame. Most
 * loads are done well inside the hold and nothing on the panel changes for
 * them: no frame, no wait. One that is not (a Nintendo 64 zip, 3.5 to 4.2 s
 * on a Pixel 2) gets a picture, and only Diatom may draw it: the launcher
 * holds no display after RUN and presenting from both sides at once wedges
 * the panel. So as the load starts this asks the launcher for the picture
 * (LOADING, path= w= h= seq=), and the launcher draws it off the panel and
 * writes the file (src/loadpic.h) while the hold runs: it takes 170 to 340
 * ms on a Pixel 2, and asked at the hold it came that late. A load that
 * ends first tells the launcher by its RUNNING, at which the launcher stops
 * drawing. Past the hold this shows the file at a frame's turn: coming in
 * over what the panel showed, its bar moving and its words following the
 * load's stage, until the load ends. Then the game's first frame replaces
 * it.
 *
 * One thread, made at the first load and kept, asleep between loads. The
 * frame loop's thread calls every function here; the port's
 * diatom_port_loading is called only from the thread, and only between
 * begin and end, while the frame loop presents nothing. */
#ifndef DIATOM_LOADING_H
#define DIATOM_LOADING_H

#include <stdbool.h>

#include "loadpic.h"

/* A load starts: RUN's, or a resume's (RESUMING). `path` is where the
 * launcher writes the picture; NULL or "" (a launcher that sends none) shows
 * nothing. `hold_ms` after now the picture is asked for, if the load is still
 * going; it comes in over `in_ms`. `w` x `h` is the surface. */
void diatom_loading_begin(const char *path, unsigned hold_ms, unsigned in_ms, int w, int h,
                          loadpic_stage stage);
/* What the load is doing now, for the words */
void diatom_loading_stage(loadpic_stage stage);
/* How far a zip has got, 0 to 1; below 0 when its end is not known */
void diatom_loading_progress(double frac);
/* The load is over: the thread stops showing it before this returns, so the
 * caller may present. True when the picture was on the panel. Once more
 * after the first does nothing. */
bool diatom_loading_end(void);

#endif

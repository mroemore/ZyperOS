/* SPDX-License-Identifier: GPL-3.0-only */
/* The arithmetic of the launcher's own mix (src/pcm_share.h): a ring per
 * player, the sum of the rings, and the gain ramp that takes the sum to
 * silence without a click. No SDL, no ALSA, no threads, so
 * tools/pcmmix-check.c holds it on a build machine; the split src/uisound.h
 * uses. Frames are interleaved stereo S16. */
#ifndef ZYPEROS_PCMMIX_H
#define ZYPEROS_PCMMIX_H

#include <stdint.h>

/* Full gain, in 1/32768ths */
#define PCMMIX_UNITY 32768

/* A ring of `cap` frames, its frames written (`w`) and taken (`r`) counted
 * up from 0 since it was made, so w - r is what it holds; the counts wrap
 * with unsigned arithmetic and only their difference matters. */

/* As many of `frames` from `src` as there is room for, copied in after
 * what it holds: how many. */
int pcmmix_put(int16_t *ring, int cap, unsigned *w, unsigned r,
               const int16_t *src, int frames);

/* Up to `frames` of what it holds, oldest first, added into `acc` (2 per
 * frame) and taken out: how many. Fewer than asked is silence after them,
 * as `acc` already is. */
int pcmmix_take(const int16_t *ring, int cap, unsigned *r, unsigned w,
                int32_t *acc, int frames);

/* `acc`'s sum into `out`, held to the 16-bit range, at a gain moving from
 * *gain toward `target` by at most `step` a frame, so muting, unmuting and
 * a hand-over are each a ramp and not a step. *gain is left where the
 * ramp got to. */
void pcmmix_out(const int32_t *acc, int16_t *out, int frames, int *gain, int target,
                int step);

#endif

/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PCM_SHARE_H
#define ZYPEROS_PCM_SHARE_H

/* The output of each of the launcher's two players, the interface sounds
 * (src/uisound_out.c) and the menu music (src/bgm_out.c), wherever the
 * system's sound goes.
 *
 * A device the system mixes - the codec's "default", a dmix, or a DAC's
 * "usb" (aout_device_mixed) - each player opens for itself, through
 * src/pcm_out.c, as before. A Bluetooth headset it does not: bluealsa 3.1
 * gives its A2DP stream to one program at a time, so the launcher opens it
 * ONCE, here, and the two players write into a ring each that one thread of
 * its own sums onto it, 10 ms at a time (src/pcmmix.h's arithmetic). It
 * writes silence while a player is joined and quiet, so the headset's stream
 * keeps running between two presses rather than starting again for each, and
 * it lets the headset go a buffer of silence after the last player leaves.
 *
 * The headset is the launcher's only on its own screens (src/audioout.h's
 * aout_headset_holder). pcm_share_hand_over gives it up before a game or
 * MP4 opens it - release before acquire - and pcm_share_take_back lets the
 * players have it again once the other has let go (src/aout_route.c). */

#include "pcm_out.h"

#include <stdbool.h>
#include <stdint.h>

/* The player sets `out`'s first fields as for a pcm_out (its `rate` must be
 * the mix's 48 kHz); the rest is this output's own. One per player, on the
 * player's own thread. */
typedef struct {
	pcm_out   out;      /* the player's settings, and its own output on a mixed device */
	bool      joined;   /* in the launcher's mix instead */
	bool      cut;      /* ...and cut from it: the headset went (a hand-over, a failure) */
	int16_t  *ring;     /* `cap` stereo frames, out.buffer_us of them */
	int       cap;
	unsigned  r, w;     /* frames taken and written (src/pcmmix.h) */
} pcm_share;

/* The pcm_out calls, for either kind of device */
bool pcm_share_open(pcm_share *s, const char *dev);
bool pcm_share_write(pcm_share *s, const int16_t *buf, int frames);
long pcm_share_delay(pcm_share *s);
void pcm_share_close(pcm_share *s, bool drain);

/* ---- the main thread's side ------------------------------------------------ */

/* Let the headset go, for a game or MP4 to open: what plays now is let
 * finish for PCM_SHARE_FINISH_MS - A's accept, the press that starts it,
 * is 55 ms at most - and faded to silence over its last 10, a buffer of
 * that silence is written so the fade is heard whole, and the device is
 * closed. Waits for that, up to `wait_ms`; true once nothing of the
 * launcher's holds it. Until pcm_share_take_back no player joins again: an
 * open fails, and a player's next sound waits for its route to come back. */
#define PCM_SHARE_FINISH_MS 60
bool pcm_share_hand_over(unsigned wait_ms);
void pcm_share_take_back(void);
/* Whether the launcher's mix has the device open, or is opening it */
bool pcm_share_holding(void);

/* The mute switch, for the headset: the codec's mute does not reach it, so
 * the mix ramps to silence and back itself (a device the system mixes is
 * under the codec's switch already) */
void pcm_share_mute(bool on);

#endif

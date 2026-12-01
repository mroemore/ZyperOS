/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_AOUT_ROUTE_H
#define ZYPEROS_AOUT_ROUTE_H

/* Where the system's sound goes: the half of src/audioout.h that gathers -
 * the setting, the cable, the headset - and tells Diatom, MP4 and the
 * interface sounds. Each is described in src/aout_route.c. */
#include "audioout.h"
#include "eq.h"

#include <stdbool.h>

/* Audio Output, and Audio Channels: the settings, as loaded */
extern aout_policy   g_aout_policy;
extern aout_channels g_channels;
/* Inside on_game_tick: a game is running */
extern bool g_game_ticking;

aout_policy   aout_load(void);
void          aout_save(aout_policy p);
aout_channels channels_load(void);
void          channels_save(aout_channels c);

/* The connected Bluetooth sink, from launch.sh's bt_reconnect */
const char *aout_bt_sink(void);
aout_state  aout_now(void);
/* Where Diatom actually is */
aout_dest   aout_actual(const aout_state *s);

/* Route Diatom, MP4 and the interface sounds; on a change, or `force` */
void aout_apply(bool force);
/* The equalizer (src/eq.h), told with the routes: its settings changed, so
 * the next aout_apply reads them again; the Equalizer page's list heard
 * before it is chosen, the output in use on `db` (NULL: the settings
 * again); and the page open, for MP4's short queue */
void eq_route_changed(void);
void eq_route_preview(eq_out o, const int8_t *db);
void eq_route_live(bool on);
/* The interface sounds and the menu music alone, every frame of a screen
 * that does not route: on a headset once it is the launcher's */
void ui_sounds_follow(void);
/* mp4c's hook, just before a PLAY or RESUME */
void aout_before_mp4(void);
/* MP4's own screens, each frame */
void mp4_screen_poll(void);
/* Just before a game is handed over, and while it runs; a headset is the
 * game's from the launch until the shelf's next pass says aout_on_shelf
 * (src/audioout.h's aout_headset_holder) */
void aout_before_launch(void);
void aout_retry_in_game(void);
void aout_on_shelf(void);

#endif

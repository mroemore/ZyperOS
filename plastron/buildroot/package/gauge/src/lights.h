/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * What the side lights show, as pure functions: no files, no clock of its
 * own, so check.c runs every rule on the host. gauge.c reads the battery, the
 * setting and the launcher's lines, and shows what lights_frame says.
 *
 * Bits: bit 0 is battery0 (the bottom light's red), bit 1 battery1 (its
 * green), bits 2 to 4 the three green lights above it, bottom to top.
 */
#ifndef GAUGE_LIGHTS_H
#define GAUGE_LIGHTS_H

#define L_RED    (1 << 0)
#define L_GREEN  (1 << 1)
#define L_ALL    (L_GREEN | (L_GREEN << 1) | (L_GREEN << 2) | (L_GREEN << 3))

#define LOW          10     /* under this, off the cable, the red flash */
#define VERY_LOW     5      /* under this, the red flash comes twice as often */
#define IDLE_MS      30000  /* nothing moving: look at the battery this often */
#define PREVIEW_HOLD_MS 2500  /* a preview stays this long past its last line */
#define MOVE_HOLD_MS 1500   /* files moving: the wave stays this long after the
                             * last "move" line, so a sender may look once a
                             * second and the wave never stops between */

/* MENU > Side Lights: which parts show. The setting file holds one of the
 * four words older gauges know first (auto, charging, low, off: the bar and
 * the red flash), then a word for each new part, "level" to show it or
 * "-level" not to; a part the file does not name is on after "auto" and off
 * after the other three. So an older gauge reads the battery parts right, and
 * a card that never had the file, or still has today's bare "auto", gets
 * every part. Battery Level is the one part off whatever the first word: it
 * shows only once the file says "battery" (my ask after testing 1.0.6,
 * 2026-11-17), so a card that never turned it on sees what it saw before. */
struct lights_cfg {
	int bar;     /* the charging bar, on the cable */
	int low;     /* the red flash, under LOW off the cable */
	int level;   /* the volume or brightness while it changes */
	int done;    /* files and covers: the wave while files move to or from
	              * the card, a climb when files or covers finish */
	int cheer;   /* a sparkle when an achievement unlocks */
	int battery; /* the level all the time, still, as L2+R2 shows it, under
	              * everything else: off the cable, and on it with the bar
	              * off */
};

/* The patterns that come and go (lights_frame shows the newest) */
enum { LE_NONE, LE_LEVEL, LE_DONE, LE_CHEER };

/* The way files move, for the wave */
enum { MV_IN, MV_OUT };

/* MENU > Side Lights' previews: the part under the cursor */
enum { PV_NONE, PV_BAR, PV_LOW, PV_LEVEL, PV_DONE, PV_CHEER, PV_BATTERY };

struct lights_state {
	/* The battery, as gauge.c last read it */
	int  pct;
	int  plugged;
	int  held;        /* on the cable, the charger holding it at its limit */
	long bar_at;      /* when the cable came or went: the bar starts again */
	long low_at;      /* when it fell under LOW or VERY_LOW: the flash's phase */
	int  known;       /* read at least once */

	/* The launcher's: the newest pattern */
	int  ev;
	long ev_at;       /* when the pattern began */
	long ev_last;     /* LE_LEVEL: the last change, which it holds after */
	int  ev_val, ev_max, ev_vol;

	/* Files moving to and from the card ("move IN OUT"): a layer of its
	 * own, under the patterns above, for as long as the lines come */
	int  mv_on;
	unsigned long long mv_in, mv_out;   /* bytes a second each way, as last said */
	long mv_last;     /* the last line */
	long mv_next;     /* when the wave steps next */
	int  mv_step;     /* the step of the run showing, 0 to 7 */
	int  mv_way;      /* MV_IN or MV_OUT: the run's, chosen as it begins */

	/* MENU > Side Lights: the row under the cursor, its part in a loop */
	int  pv_part;     /* PV_*, PV_NONE for none */
	long pv_at;       /* when it began: the loop's phase */
	long pv_last;     /* its last line */

	long asked_at;    /* L2+R2 (SIGUSR1), or -1 */
};

void lights_parse(struct lights_cfg *c, const char *text);
void lights_init(struct lights_state *s);

/* The battery now. Moves the bar's start when the cable comes or goes, and
 * the red flash's when the level falls under LOW or VERY_LOW. */
void lights_battery(struct lights_state *s, int pct, int plugged, int held, long now);

/* One line from the launcher, without its newline:
 *   "level volume V MAX", "level brightness V MAX"   while it changes
 *   "done"                                           files or covers finished
 *   "cheer"                                          an achievement unlocked
 *   "move IN OUT"                                    files moving to (IN) and
 *                                                    from (OUT) the card, bytes
 *                                                    a second each way, while
 *                                                    they move; "move 0 0" when
 *                                                    they stop
 *   "preview bar|low|level|done|cheer|battery"       MENU > Side Lights' row
 *                                                    under the cursor: that
 *                                                    part in a loop, On or Off,
 *                                                    over everything but L2+R2,
 *                                                    until PREVIEW_HOLD_MS past
 *                                                    the last line or "preview
 *                                                    off"; the same part said
 *                                                    again goes on, not over
 * Anything else is left alone, so a newer launcher can say more. A part the
 * setting turns off is not shown, and not kept for later. */
void lights_line(struct lights_state *s, const struct lights_cfg *c, const char *line, long now);

/* L2+R2: the level, flashed, over everything */
void lights_ask(struct lights_state *s, long now);

/* The lights at `now`, and in *wait the ms until they could change (IDLE_MS
 * when nothing moves). Clears a pattern that is over. */
int lights_frame(const struct lights_cfg *c, struct lights_state *s, long now, int *wait);

/* The level as lights, for L2+R2 */
int lights_level_bits(int pct);

/*
 * A board's own facts, from its /etc/default/gauge (gauge.c, BOARD): KEY=value
 * lines, a value in quotes or not. `key`'s value into out (n bytes, always
 * ended): 1 when the line is there with a value, else 0 and out "". So the
 * Pixel 2 needs no file, and the TrimUI Brick names its own battery, charger,
 * setting and LEDs (board/brick/rootfs-overlay/etc/default/gauge).
 */
int lights_default(const char *text, const char *key, char *out, unsigned long n);

/*
 * The four lights on a board whose LEDs are one chain of RGB LEDs written as
 * a frame (the TrimUI Brick's 23, /sys/class/led/frame from its kernel patch
 * 0046: a word "RRGGBB" an LED, LED 0 first): which LEDs are each light,
 * bottom to top, and how bright a lit channel is. The bits above become
 * colours: the bottom light red (bit 0), green (bit 1) or amber (both), the
 * three above it green.
 */
#define FRAME_LEDS_MAX 64
#define FRAME_NONE     0xff

struct lights_map {
	int count;                           /* the LEDs in the chain */
	unsigned char light[FRAME_LEDS_MAX]; /* each LED's light, 0 to 3, or FRAME_NONE */
	int level;                           /* a lit channel, 1 to 255 */
};

/* `groups` is four groups of LEDs, bottom to top, a space between them, each
 * "A-B" or "A" or "A,B,C" ("0-5 6-11 12-17 18-22"); `count` the LEDs in the
 * chain (1 to FRAME_LEDS_MAX), `level` a lit channel's value. 0, and the map
 * all dark, when the groups are not four, name an LED past the chain, or one
 * LED twice. */
int lights_map_parse(struct lights_map *m, const char *groups, int count, int level);

/* `bits` (lights_frame's) as the frame's text, every LED's word and a
 * newline, into out (cap bytes, ended): its length, or 0 when it does not
 * fit */
unsigned long lights_frame_text(const struct lights_map *m, int bits, char *out, unsigned long cap);

#endif

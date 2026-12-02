/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LID_H
#define ZYPEROS_LID_H

#include <stdbool.h>
#include <stddef.h>

/* A clamshell's lid: the switch, and what closing it does.
 *
 * WHAT EACH STATE DOES (the maintainer's decision, 2026-12-02):
 *
 *   MP4 playing   the screen locks and the sound goes on. It is MP4's own
 *                 lock (src/mp4lock.h), the one SELECT+START opens; a
 *                 closed lid must not cut a book or an album off.
 *   a game        the save is flushed (the resident's `FLUSH`, which Diatom
 *                 answers only once the SRAM is on the card), the game is
 *                 stopped where it is, the screen goes dark, and the
 *                 handheld suspends. Opening the lid continues the game.
 *   a menu, the
 *   shelf, idle   the screen goes dark and the handheld suspends.
 *
 * POWER IS NOT THE LID'S. MENU > Power Button still says what a press or a
 * hold of it does, in a game as everywhere (src/powerhold.h, and the
 * resident's STOP when a game is up); this file never looks at POWER.
 *
 * THE SUSPEND IS A REAL ONE: `mem` into /sys/power/state, with mem_sleep at
 * `deep` first (suspend-to-RAM), which is what ROCKNIX does. It used to
 * write `deep` to /sys/power/state, which takes only `freeze`, `standby`,
 * `mem` and `disk`: the kernel answered EINVAL and every close fell back to
 * screen-off with the SoC awake. The fallback said nothing a reader could
 * find, so nobody knew. Now a refusal names the kernel's errno, and a
 * suspend that really happened says so with the kernel's own count
 * (/sys/power/suspend_stats/success, where the tree carries it).
 *
 * The bounce lives in the device tree now: gpio-keys debounces the switch
 * itself (`debounce-interval` on the RG35XX SP's lid key), so this file
 * holds no guard against a switch that chatters. A lid that appears after
 * the launcher started is the platform file's to find, by polling.
 *
 * The rules here have no SDL and no device, so tools/lid-check.c holds them.
 * The switch is a `plat_` hook (src/platform.h): plat_lid_present,
 * plat_lid_event and plat_lid_suspend, the RG35XX SP's in
 * src/device/rg35xxsp.c and "no lid" everywhere else (platform_default.c). */

/* plat_lid_event's answers, and the device's contract: 1 closed, 0 open,
 * -1 no switch (this handheld has none, or its kernel has not made one yet). */
enum { LID_NO_LID = -1, LID_OPEN = 0, LID_CLOSED = 1 };

/* Where the lid is closed from: what the launcher is doing, which is the
 * whole of the decision above. */
typedef enum {
	LID_AT_MENU,   /* a screen of the launcher's, the shelf, the saver: suspend */
	LID_AT_MP4,    /* MP4 is playing: lock MP4's screen, the sound goes on */
	LID_AT_GAME,   /* a game has the pad: save, stop it, suspend */
} lid_place;

/* What a lid event asks its caller to do, once. */
typedef enum {
	LID_ACT_NONE,
	LID_ACT_SLEEP,  /* run the sleep steps (lid_sleep_steps) */
	LID_ACT_WAKE,   /* the screen is out and the sleep is over, or refused */
	LID_ACT_LOCK,   /* MP4's lock, at once */
} lid_act;

typedef struct {
	int  last;      /* the last answer plat_lid_event gave */
	bool asleep;    /* a close put the screen out */
	bool fallback;  /* ...and the suspend did not take: it stays out */
	bool locked;    /* ...or MP4's screen locked instead */
} lid_state;

/* One frame: `lid` is plat_lid_event. A close at LID_AT_MENU or LID_AT_GAME
 * asks for LID_ACT_SLEEP, at LID_AT_MP4 for LID_ACT_LOCK; an open after
 * either asks for LID_ACT_WAKE. A switch that is not there is nothing,
 * whatever the place. One event acts once: the same answer on the next frame
 * is LID_ACT_NONE. */
lid_act lid_frame(lid_state *s, int lid, lid_place place);

/* The sleep really took: the steps have lit the screen again, and the open
 * that woke the kernel must not run the wake a second time. */
void lid_note_wake(lid_state *s);

/* What the sleep path does when the lid says so: a real sleep (LID_SLEPT,
 * the kernel suspended and came back) or the screen-off fallback
 * (LID_FELL_BACK, no suspend was taken). */
typedef enum { LID_SLEPT, LID_FELL_BACK } lid_sleep;

/* The sleep path's steps, in order, so the order itself is tested: flush the
 * save, stop the game where it is, the screen out, the suspend; and on a real
 * sleep, continue the game and light the screen again. A NULL step is
 * skipped, so the shelf's sleep is the same path with nothing to flush or
 * stop. A fallback leaves the screen out and the game stopped: opening the
 * lid runs lid_wake_steps. */
typedef struct {
	bool      (*flush)(void);    /* the save on the card; false when it did not answer */
	void      (*stop)(void);
	void      (*resume)(void);
	void      (*screen)(bool on);
	lid_sleep (*suspend)(void);
} lid_sleep_ops;

lid_sleep lid_sleep_steps(const lid_sleep_ops *ops);
void      lid_wake_steps(const lid_sleep_ops *ops);

/* ---- the suspend, as the kernel wants it ---------------------------------- */

/* Where Linux's suspend states live. `state` takes one of freeze, standby,
 * mem and disk - not `deep`, which is a mem_sleep choice - and mem_sleep
 * says which mem means: "s2idle" or "deep" (suspend-to-RAM). What the SP's
 * kernel is built with: plastron's linux-rg35xxsp.config, CONFIG_SUSPEND and
 * CONFIG_PM_SLEEP, and plastron's 0161/0162/0163/0210 patches for the panel,
 * the pins and the codec across it. */
#define LID_POWER_DIR        "/sys/power"
#define LID_STATE_FILE       "state"
#define LID_MEM_SLEEP_FILE   "mem_sleep"
#define LID_SUSPEND_MEM      "mem"
#define LID_MEM_SLEEP_DEEP   "deep"
/* The kernel's own count of the suspends it took and came back from. Absent
 * on a tree built without it, where the clock is all there is. */
#define LID_STATS_DIR        "suspend_stats"
#define LID_STATS_SUCCESS    "success"

/* The clock's rule where the kernel keeps no count: a write that took and
 * came back in under this did not leave the handheld asleep. Two seconds:
 * long enough that a return this soon is not a sleep the player asked for. A
 * count that did not move is the proof instead, where there is one. */
#define LID_SLEEP_MIN_MS 2000u

typedef struct {
	bool     wrote;        /* /sys/power/state took `mem` */
	int      err;          /* why it did not, an errno; 0 when it did */
	int      sleep_err;    /* why mem_sleep would not take `deep` (an errno;
	                        * ENOENT when the tree has no such file) */
	unsigned elapsed_ms;   /* CLOCK_BOOTTIME across the write, which counts
	                        * the sleep: CLOCK_MONOTONIC does not */
	int      success_before, success_after;  /* the kernel's count; -1 unknown */
} lid_suspend_result;

/* Ask the kernel to suspend and wait for it to come back: mem_sleep =
 * "deep", then `mem` into state, both under `dir` (LID_POWER_DIR, or a test
 * tree). `r` says what happened and why. True when the request was written
 * and read back as written; false only when the kernel would not take it. */
bool lid_suspend(const char *dir, lid_suspend_result *r);

/* Whether the kernel really suspended. Its count is the proof when the tree
 * carries one; without it, a write that took and a return after
 * LID_SLEEP_MIN_MS is what the clock can say. */
bool lid_slept(const lid_suspend_result *r);

/* What a taken request leaves the handheld in. A write the kernel refused is
 * LID_FELL_BACK. So is any return with the switch still closed (`lid` is
 * plat_lid_event after the write): a handheld whose lid is shut must not be
 * left awake behind a dark screen. A return with the lid open is the wake
 * the player asked for, however long the write took. */
lid_sleep lid_decide(const lid_suspend_result *r, int lid);

#endif

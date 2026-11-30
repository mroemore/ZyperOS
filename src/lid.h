/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LID_H
#define ZYPEROS_LID_H

#include <stdbool.h>

/* The lid: the RG35XX SP's gpio-keys-lid (SW_LID, wakeup-source), read by the
 * device's plat_lid_event (src/device/rg35xxsp.c) and acted on here. Closing
 * it sleeps the handheld; opening it wakes it.
 *
 * THE SLEEP IS A DEEP SUSPEND. The screen goes dark, the game is quieted and
 * stopped where it is, menu music is held, and then "deep" is written to
 * /sys/power/state. That write blocks until the handheld wakes. ROCKNIX's
 * display, pinctrl and codec suspend patches (0161-0163, 0210 in plastron's
 * patch stack) are what bring the panel and the sound back with it.
 *
 * THE FALLBACK IS SCREEN-OFF SLEEP, and it is the safe state, not a silent
 * change. A kernel that refuses the write, or one whose write returns in less
 * than LID_SLEEP_MIN_MS because a wakeup fired before it went down, has not
 * slept; and a suspend that comes back with the lid still closed stays here
 * too, rather than leaving the handheld awake behind a dark screen. The
 * screen stays off, the game stays stopped and the music stays held, and
 * opening the lid is the only way back. Every attempt and every fallback is
 * logged (lid_do_sleep, lid_do_fallback in src/platform.c), so a unit that
 * never really sleeps says so in its log. What only the unit can prove is
 * that the panel really blanks and the power really drops; the policy here
 * proves only that the attempt is made and the fallback taken.
 *
 * THE LID IS NEVER A BUTTON. It is read on a descriptor of its own, EV_SW /
 * SW_LID only, and never handed to the input engine (src/inengine.h); no key
 * it sends is in a profile's table. The unit's tree marks the switch
 * wakeup-source with its event action deasserted: opening it is the wake,
 * closing it is not (gpio-keys-lid, PE7).
 *
 * This file has no SDL and no device, so tools/lid-check.c holds it. */

/* plat_lid_event's answers, and the device's contract: 1 closed, 0 open,
 * -1 no lid. */
enum { LID_NO_LID = -1, LID_OPEN = 0, LID_CLOSED = 1 };

/* What the sleep path did when the lid closed. */
typedef enum {
	LID_SLEPT = 0,      /* the kernel slept and the handheld woke again */
	LID_FELL_BACK = 1,  /* the suspend did not take: the screen stays off */
} lid_sleep;

/* What the sleep path does, and its reverse. */
typedef struct {
	/* Screen off, mute, stop the game, write deep, wait for the resume.
	 * Called with the lid closed; returns once the handheld is running
	 * again, and says whether it slept. */
	lid_sleep (*sleep)(void);
	/* Unmute, continue the game, screen on. */
	void (*wake)(void);
	/* The suspend did not take: say so, once, and stay in screen-off
	 * sleep until the lid opens. */
	void (*fallback)(void);
} lid_ops;

typedef struct {
	int  last;       /* the last answer plat_lid_event gave */
	bool asleep;     /* the lid closed and the sleep path ran */
	bool fallback;   /* ...and the suspend did not take */
} lid_state;

/* A write to /sys/power/state that returns in under this, with the lid still
 * closed, has not left the handheld asleep: the kernel refused it, or a
 * wakeup fired before it went down. Two seconds: long enough that a return
 * this soon is not a sleep the player asked for, and short enough that the
 * log says which happened. A return with the lid already open is a wake
 * however long the write took; lid_do_sleep checks the switch before it
 * consults this. */
#define LID_SLEEP_MIN_MS 2000u

/* What a suspend attempt says: `wrote` is whether the write to
 * /sys/power/state succeeded, `elapsed_ms` how long it blocked, measured on
 * CLOCK_BOOTTIME, which counts suspend time (CLOCK_MONOTONIC does not). */
bool lid_slept(unsigned elapsed_ms, bool wrote);

/* What the attempt leaves the handheld in. `lid` is plat_lid_event's answer
 * after the write returned: a write that went through with the lid open is
 * LID_SLEPT; a failed write, or any return with the lid still closed, is
 * LID_FELL_BACK (screen-off sleep), because a handheld whose lid is shut must
 * not be left awake behind a dark screen. */
lid_sleep lid_decide(unsigned elapsed_ms, bool wrote, int lid);

/* One frame, once a frame from every screen's poll and from a game's wait:
 * plat_lid_event() is read here. A close runs ops->sleep; an open after a
 * sleep runs ops->wake. True when this frame did one of them. */
bool lid_frame(lid_state *s, const lid_ops *ops);

/* The device's reader (src/device/rg35xxsp.c), with the no-lid default in
 * src/platform.c for every handheld without a switch. */
int plat_lid_event(void);

#endif

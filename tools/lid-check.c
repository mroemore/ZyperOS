/* SPDX-License-Identifier: GPL-3.0-only */
/* The lid's policy (src/lid.h): a closed lid runs the sleep path, an open one
 * the wake path, a suspend that does not take falls back to screen-off sleep,
 * and a handheld with no lid does nothing. plat_lid_event, the device's
 * reader, is stubbed here; the sleep path's three operations are too. */
#include <stdio.h>

#include "../src/lid.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

/* The switch, scripted by the check */
static int g_event = LID_NO_LID;

int plat_lid_event(void) { return g_event; }

/* The sleep path, counted */
static int sleeps, wakes, fallbacks;
static lid_sleep g_sleep_result = LID_SLEPT;

static lid_sleep fake_sleep(void) { sleeps++; return g_sleep_result; }
static void fake_wake(void) { wakes++; }
static void fake_fallback(void) { fallbacks++; }

static const lid_ops ops = { fake_sleep, fake_wake, fake_fallback };

static void reset(void)
{
	sleeps = wakes = fallbacks = 0;
	g_sleep_result = LID_SLEPT;
	g_event = LID_NO_LID;
}

int main(void)
{
	lid_state s = { 0 };

	/* The interface the device and the platform agree on */
	ck(LID_NO_LID == -1 && LID_OPEN == 0 && LID_CLOSED == 1,
	   "the answers are 1 closed, 0 open, -1 no lid");

	/* No lid: a frame does nothing, however often */
	reset();
	ck(!lid_frame(&s, &ops), "no lid: a frame does nothing");
	ck(!lid_frame(&s, &ops), "no lid: and again");
	ck(sleeps == 0 && wakes == 0 && fallbacks == 0, "no lid: no sleep path");
	ck(s.last == LID_NO_LID, "no lid: remembered");

	/* Closed: the sleep path once, and not again while it stays closed */
	reset();
	g_event = LID_CLOSED;
	ck(lid_frame(&s, &ops), "closed: the frame sleeps");
	ck(sleeps == 1 && wakes == 0 && fallbacks == 0, "closed: one sleep, nothing else");
	ck(s.asleep && !s.fallback, "closed: asleep, not fallen back");
	ck(!lid_frame(&s, &ops), "closed: the next frame does nothing");
	ck(sleeps == 1, "closed: still one sleep");

	/* Open: the wake path once */
	reset();
	g_event = LID_OPEN;
	ck(lid_frame(&s, &ops), "open: the frame wakes");
	ck(wakes == 1 && sleeps == 0 && fallbacks == 0, "open: one wake, nothing else");
	ck(!s.asleep, "open: awake");
	ck(!lid_frame(&s, &ops) && wakes == 1, "open: the next frame does nothing");

	/* An open with no close before it is not a wake */
	reset();
	s = (lid_state){ 0 };
	ck(!lid_frame(&s, &ops), "open first: nothing to wake");
	ck(wakes == 0, "open first: no wake path");

	/* A refused suspend: the fallback is taken, and said once */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_CLOSED;
	g_sleep_result = LID_FELL_BACK;
	ck(lid_frame(&s, &ops), "refused: the frame sleeps");
	ck(sleeps == 1 && fallbacks == 1 && wakes == 0, "refused: the fallback is taken");
	ck(s.asleep && s.fallback, "refused: asleep in the fallback");
	ck(!lid_frame(&s, &ops) && fallbacks == 1, "refused: said once");
	g_event = LID_OPEN;
	ck(lid_frame(&s, &ops) && wakes == 1, "refused: the lid opens and wakes");
	ck(!s.asleep && !s.fallback, "refused: the fallback is over");

	/* Close, open, close again: a sleep and a wake each time */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_CLOSED;
	lid_frame(&s, &ops);
	g_event = LID_OPEN;
	lid_frame(&s, &ops);
	g_event = LID_CLOSED;
	lid_frame(&s, &ops);
	ck(sleeps == 2 && wakes == 1, "twice: two sleeps, one wake");
	g_event = LID_OPEN;
	lid_frame(&s, &ops);
	ck(wakes == 2 && !s.asleep, "twice: the second open wakes");

	/* The two-second rule: a write that returns sooner did not sleep */
	ck(LID_SLEEP_MIN_MS == 2000, "the threshold is two seconds");
	ck(!lid_slept(0, true), "0 ms: not asleep");
	ck(!lid_slept(LID_SLEEP_MIN_MS - 1, true), "1999 ms: not asleep");
	ck(lid_slept(LID_SLEEP_MIN_MS, true), "2000 ms: asleep");
	ck(lid_slept(600000, true), "ten minutes: asleep");
	ck(!lid_slept(600000, false), "a failed write: not asleep, however long");
	ck(!lid_slept(0, false), "a failed write at once: not asleep");

	/* What the attempt leaves the handheld in: a wake only when the write
	 * went through and the lid is open; a failed write, or any return with
	 * the lid still closed, is screen-off sleep. */
	ck(lid_decide(2500, true, LID_OPEN) == LID_SLEPT,
	   "decide: wrote, lid open, awake");
	ck(lid_decide(300, true, LID_OPEN) == LID_SLEPT,
	   "decide: a quick open is still a wake");
	ck(lid_decide(2500, true, LID_CLOSED) == LID_FELL_BACK,
	   "decide: woke with the lid closed, screen-off sleep");
	ck(lid_decide(300, true, LID_CLOSED) == LID_FELL_BACK,
	   "decide: too soon, screen-off sleep");
	ck(lid_decide(2500, false, LID_OPEN) == LID_FELL_BACK,
	   "decide: the write refused, screen-off sleep");
	ck(lid_decide(0, false, LID_CLOSED) == LID_FELL_BACK,
	   "decide: refused at once with the lid closed, screen-off sleep");

	printf("lid: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}

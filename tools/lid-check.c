/* SPDX-License-Identifier: GPL-3.0-only */
/* The lid's policy (src/lid.h): a closed lid runs the sleep path, an open one
 * the wake path, a suspend that does not take falls back to screen-off sleep,
 * a lid that is not there does nothing, the two-second rule, a bounce that
 * does not toggle twice, the real sleep path's order (flush, pause, screen
 * off, suspend), and POWER's sleep/wake. plat_lid_event, the device's reader,
 * is stubbed here; the sleep path's steps are counted. */
#include <stdio.h>
#include <string.h>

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

/* The real sleep path's steps, in the order they run */
static char g_seq[32];
static size_t g_seq_n;
static void step(char c)
{
	if (g_seq_n + 1 < sizeof g_seq) { g_seq[g_seq_n++] = c; g_seq[g_seq_n] = '\0'; }
}
static bool step_flush(void) { step('F'); return true; }
static void step_pause(void) { step('P'); }
static void step_resume(void) { step('R'); }
static void step_screen(bool on) { step(on ? 'L' : 'O'); }
static lid_sleep step_suspend(void) { step('D'); return g_sleep_result; }

static const lid_sleep_ops sleep_ops = {
	step_flush, step_pause, step_resume, step_screen, step_suspend
};

static void reset(void)
{
	sleeps = wakes = fallbacks = 0;
	g_sleep_result = LID_SLEPT;
	g_event = LID_NO_LID;
	g_seq_n = 0;
	g_seq[0] = '\0';
}

int main(void)
{
	lid_state s = { 0 };

	/* The interface the device and the platform agree on */
	ck(LID_NO_LID == -1 && LID_OPEN == 0 && LID_CLOSED == 1,
	   "the answers are 1 closed, 0 open, -1 no lid");

	/* No lid: a frame does nothing, however often */
	reset();
	ck(!lid_frame(&s, 1000, &ops), "no lid: a frame does nothing");
	ck(!lid_frame(&s, 1100, &ops), "no lid: and again");
	ck(sleeps == 0 && wakes == 0 && fallbacks == 0, "no lid: no sleep path");
	ck(s.last == LID_NO_LID, "no lid: remembered");

	/* Closed: the sleep path once, and not again while it stays closed */
	reset();
	g_event = LID_CLOSED;
	ck(lid_frame(&s, 1000, &ops), "closed: the frame sleeps");
	ck(sleeps == 1 && wakes == 0 && fallbacks == 0, "closed: one sleep, nothing else");
	ck(s.asleep && !s.fallback, "closed: asleep, not fallen back");
	ck(!lid_frame(&s, 1100, &ops), "closed: the next frame does nothing");
	ck(sleeps == 1, "closed: still one sleep");

	/* Open: the wake path once */
	reset();
	g_event = LID_OPEN;
	ck(lid_frame(&s, 2000, &ops), "open: the frame wakes");
	ck(wakes == 1 && sleeps == 0 && fallbacks == 0, "open: one wake, nothing else");
	ck(!s.asleep, "open: awake");
	ck(!lid_frame(&s, 2100, &ops) && wakes == 1, "open: the next frame does nothing");

	/* An open with no close before it is not a wake, even when the switch
	 * was not open the last time it was read */
	reset();
	s = (lid_state){ .last = LID_CLOSED };
	g_event = LID_OPEN;
	ck(!lid_frame(&s, 1000, &ops), "open first: nothing to wake");
	ck(wakes == 0, "open first: no wake path");
	ck(s.last == LID_OPEN, "open first: the switch was read");

	/* A refused suspend: the fallback is taken, and said once */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_CLOSED;
	g_sleep_result = LID_FELL_BACK;
	ck(lid_frame(&s, 1000, &ops), "refused: the frame sleeps");
	ck(sleeps == 1 && fallbacks == 1 && wakes == 0, "refused: the fallback is taken");
	ck(s.asleep && s.fallback, "refused: asleep in the fallback");
	ck(!lid_frame(&s, 1100, &ops) && fallbacks == 1, "refused: said once");
	g_event = LID_OPEN;
	ck(lid_frame(&s, 2000, &ops) && wakes == 1, "refused: the lid opens and wakes");
	ck(!s.asleep && !s.fallback, "refused: the fallback is over");

	/* Close, open, close again: a sleep and a wake each time */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_CLOSED;
	lid_frame(&s, 1000, &ops);
	g_event = LID_OPEN;
	lid_frame(&s, 2000, &ops);
	g_event = LID_CLOSED;
	lid_frame(&s, 3000, &ops);
	ck(sleeps == 2 && wakes == 1, "twice: two sleeps, one wake");
	g_event = LID_OPEN;
	lid_frame(&s, 4000, &ops);
	ck(wakes == 2 && !s.asleep, "twice: the second open wakes");

	/* A bounce: a close within LID_BOUNCE_MS of the wake does not sleep
	 * again; the same close once the guard is over does. */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_CLOSED;
	lid_frame(&s, 1000, &ops);          /* sleep */
	g_event = LID_OPEN;
	lid_frame(&s, 1100, &ops);          /* wake */
	g_event = LID_CLOSED;
	ck(!lid_frame(&s, 1200, &ops), "bounce: a close 100 ms after the wake is ignored");
	ck(sleeps == 1, "bounce: no second sleep yet");
	ck(lid_frame(&s, 1400, &ops), "bounce: the close is honoured once the guard is over");
	ck(sleeps == 2, "bounce: the second sleep happens");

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
	ck(lid_decide(true, LID_OPEN) == LID_SLEPT,
	   "decide: wrote, lid open, awake");
	ck(lid_decide(true, LID_CLOSED) == LID_FELL_BACK,
	   "decide: woke with the lid closed, screen-off sleep");
	ck(lid_decide(false, LID_OPEN) == LID_FELL_BACK,
	   "decide: the write refused, screen-off sleep");
	ck(lid_decide(false, LID_CLOSED) == LID_FELL_BACK,
	   "decide: refused at once with the lid closed, screen-off sleep");

	/* The real sleep path, in order: flush the save, pause, screen off,
	 * suspend; and on a real sleep, resume and light the screen again. The
	 * flush is before the pause (a save in the last second is not lost). */
	reset();
	g_sleep_result = LID_SLEPT;
	ck(lid_sleep_steps(&sleep_ops) == LID_SLEPT, "steps: a real sleep");
	ck(!strcmp(g_seq, "FPODRL"), "steps: flush, pause, screen off, deep, resume, light");
	ck(strchr(g_seq, 'F') < strchr(g_seq, 'P'), "steps: the flush is before the pause");

	reset();
	g_sleep_result = LID_FELL_BACK;
	ck(lid_sleep_steps(&sleep_ops) == LID_FELL_BACK, "steps: a fallback");
	ck(!strcmp(g_seq, "FPOD"), "steps: a fallback leaves the screen off and the game paused");

	reset();
	lid_wake_steps(&sleep_ops);
	ck(!strcmp(g_seq, "RL"), "steps: a wake resumes, then lights the screen");

	/* POWER during a game: one tap sleeps, the next wakes; a closed lid
	 * gets nothing, and a lid close during a power sleep hands the sleep
	 * back to the lid. */
	reset();
	s = (lid_state){ 0 };
	ck(lid_power(&s, LID_OPEN, 1000) == LID_POWER_SLEEP, "power: awake, open, sleeps");
	ck(s.asleep && s.by_power, "power: asleep by POWER");
	ck(lid_power(&s, LID_OPEN, 2000) == LID_POWER_WAKE, "power: the next tap wakes");
	ck(!s.asleep && !s.by_power, "power: awake again");

	reset();
	s = (lid_state){ 0 };
	ck(lid_power(&s, LID_CLOSED, 1000) == LID_POWER_NONE, "power: a closed lid gets nothing");
	ck(!s.asleep, "power: and nothing sleeps");

	reset();
	s = (lid_state){ .asleep = true };
	ck(lid_power(&s, LID_CLOSED, 1000) == LID_POWER_NONE, "power: a bag press while asleep does nothing");
	ck(s.asleep, "power: still asleep");
	ck(lid_power(&s, LID_OPEN, 2000) == LID_POWER_WAKE, "power: an open lid wakes it");

	/* A power sleep with the lid open is not undone by the next frame's
	 * open-lid event; closing the lid hands the sleep to the lid. */
	reset();
	s = (lid_state){ 0 };
	g_event = LID_OPEN;
	ck(lid_power(&s, LID_OPEN, 1000) == LID_POWER_SLEEP, "power: sleeps with the lid open");
	ck(s.by_power, "power: still a power sleep");
	ck(!lid_frame(&s, 1100, &ops) && wakes == 0, "power: the open lid does not wake it");
	ck(s.by_power && s.asleep, "power: still a power sleep after the frame");
	g_event = LID_CLOSED;
	ck(!lid_frame(&s, 2000, &ops), "power: the lid closes while asleep");
	ck(!s.by_power, "power: the lid owns the sleep now");
	g_event = LID_OPEN;
	ck(lid_frame(&s, 3000, &ops) && wakes == 1, "power: opening the lid wakes it");

	/* The power sleep really woke: the state is forgotten and the switch is
	 * read afresh. */
	reset();
	s = (lid_state){ .asleep = true, .by_power = true, .fallback = true, .last = LID_CLOSED };
	g_event = LID_OPEN;
	lid_note_wake(&s, 4000);
	ck(!s.asleep && !s.by_power && !s.fallback, "note wake: the sleep state is gone");
	ck(s.last == LID_OPEN && s.changed_at == 4000, "note wake: the switch read afresh");

	printf("lid: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}

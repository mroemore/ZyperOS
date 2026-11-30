/* SPDX-License-Identifier: GPL-3.0-only */
/* See lid.h. */
#include "lid.h"

bool lid_slept(unsigned elapsed_ms, bool wrote)
{
	return wrote && elapsed_ms >= LID_SLEEP_MIN_MS;
}

lid_sleep lid_decide(bool wrote, int lid)
{
	if (!wrote) return LID_FELL_BACK;
	/* A return with the lid open is the wake the player asked for, however
	 * long the write took. With the lid still closed the handheld must not
	 * be left awake behind a dark screen, whether the write was refused, a
	 * wakeup fired too soon, or it slept and woke with the lid shut. */
	return lid == LID_OPEN ? LID_SLEPT : LID_FELL_BACK;
}

lid_sleep lid_sleep_steps(const lid_sleep_ops *ops)
{
	lid_sleep r;

	/* The save first: the pause stops the game where it is, and a save it
	 * made in the last second must not wait for the next autosave. */
	if (ops->flush) ops->flush();
	if (ops->pause) ops->pause();
	if (ops->screen) ops->screen(false);
	r = ops->suspend ? ops->suspend() : LID_FELL_BACK;
	if (r == LID_SLEPT) {
		if (ops->resume) ops->resume();
		if (ops->screen) ops->screen(true);
	}
	return r;
}

void lid_wake_steps(const lid_sleep_ops *ops)
{
	if (ops->resume) ops->resume();
	if (ops->screen) ops->screen(true);
}

bool lid_frame(lid_state *s, unsigned now_ms, const lid_ops *ops)
{
	int event = plat_lid_event();

	if (event == LID_NO_LID) {
		s->last = LID_NO_LID;
		return false;
	}
	if (event == s->last) return false;
	if (event == LID_CLOSED) {
		/* Already asleep: a power sleep's open lid is the lid's now, so an
		 * open wakes it even though the power key asked for the sleep. */
		if (s->asleep) {
			s->by_power = false;
			s->last = event;
			return false;
		}
		/* A bounce: leave `last` alone so the close is honoured once the
		 * guard is over, or ignored if the switch opens again first. */
		if (s->changed_at && now_ms - s->changed_at < LID_BOUNCE_MS) return false;
		s->last = event;
		s->asleep = true;
		s->by_power = false;
		s->changed_at = now_ms;
		s->fallback = ops->sleep() == LID_FELL_BACK;
		if (s->fallback && ops->fallback) ops->fallback();
		return true;
	}
	/* Open */
	s->last = event;
	if (s->asleep && !s->by_power) {
		ops->wake();
		s->asleep = false;
		s->fallback = false;
		s->changed_at = now_ms;
		return true;
	}
	return false;
}

lid_power_act lid_power(lid_state *s, int lid, unsigned now_ms)
{
	if (lid == LID_NO_LID) return LID_POWER_NONE;
	if (s->asleep) {
		/* A bag press with the lid shut wakes nothing; opening it does. */
		if (lid == LID_CLOSED) return LID_POWER_NONE;
		s->asleep = false;
		s->fallback = false;
		s->by_power = false;
		s->changed_at = now_ms;
		return LID_POWER_WAKE;
	}
	/* The lid's own job, and a closed lid has no power to give. */
	if (lid == LID_CLOSED) return LID_POWER_NONE;
	s->asleep = true;
	s->by_power = true;
	s->changed_at = now_ms;
	return LID_POWER_SLEEP;
}

void lid_note_wake(lid_state *s, unsigned now_ms)
{
	s->asleep = false;
	s->fallback = false;
	s->by_power = false;
	s->changed_at = now_ms;
	s->last = plat_lid_event();
}

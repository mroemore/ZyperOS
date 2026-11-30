/* SPDX-License-Identifier: GPL-3.0-only */
/* See lid.h. */
#include "lid.h"

bool lid_slept(unsigned elapsed_ms, bool wrote)
{
	return wrote && elapsed_ms >= LID_SLEEP_MIN_MS;
}

lid_sleep lid_decide(unsigned elapsed_ms, bool wrote, int lid)
{
	(void)elapsed_ms;
	if (!wrote) return LID_FELL_BACK;
	/* A return with the lid open is the wake the player asked for, however
	 * long the write took. With the lid still closed the handheld must not
	 * be left awake behind a dark screen, whether the write was refused, a
	 * wakeup fired too soon, or it slept and woke with the lid shut. */
	return lid == LID_OPEN ? LID_SLEPT : LID_FELL_BACK;
}

bool lid_frame(lid_state *s, const lid_ops *ops)
{
	int event = plat_lid_event();

	if (event == LID_NO_LID) {
		s->last = LID_NO_LID;
		return false;
	}
	if (event == s->last) return false;
	s->last = event;
	if (event == LID_CLOSED) {
		s->asleep = true;
		s->fallback = ops->sleep() == LID_FELL_BACK;
		if (s->fallback && ops->fallback) ops->fallback();
		return true;
	}
	/* Open, and it was the lid that put the handheld to sleep. An open
	 * without a close before it is not a wake: nothing is asleep. */
	if (s->asleep) {
		ops->wake();
		s->asleep = false;
		s->fallback = false;
		return true;
	}
	return false;
}

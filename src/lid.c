/* SPDX-License-Identifier: GPL-3.0-only */
/* See lid.h: the policy, and the kernel's suspend request. No SDL and no
 * device, so tools/lid-check.c holds all of it. */
#include "lid.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

lid_act lid_frame(lid_state *s, int lid, lid_place place)
{
	if (lid == LID_NO_LID) {
		s->last = LID_NO_LID;
		return LID_ACT_NONE;
	}
	if (lid == s->last) return LID_ACT_NONE;
	s->last = lid;

	if (lid == LID_CLOSED) {
		/* Already out, by this same close or by the lock: nothing new. */
		if (s->asleep || s->locked) return LID_ACT_NONE;
		if (place == LID_AT_MP4) {
			s->locked = true;
			return LID_ACT_LOCK;
		}
		s->asleep = true;
		s->fallback = false;
		return LID_ACT_SLEEP;
	}

	/* Open. The lock is MP4's and ends with its own unlock; the lid only
	 * notes that it is no longer the reason. */
	s->locked = false;
	if (s->asleep) {
		s->asleep = false;
		s->fallback = false;
		return LID_ACT_WAKE;
	}
	return LID_ACT_NONE;
}

void lid_note_wake(lid_state *s)
{
	s->asleep = false;
	s->fallback = false;
}

lid_sleep lid_sleep_steps(const lid_sleep_ops *ops)
{
	lid_sleep r;

	/* The save first: the stop freezes the game where it is, and a save it
	 * made in the last second must not wait for the next autosave. */
	if (ops->flush) ops->flush();
	if (ops->stop) ops->stop();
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

/* ---- the suspend, as the kernel wants it ---------------------------------- */

/* CLOCK_BOOTTIME counts the time the system spends suspended. CLOCK_MONOTONIC
 * stops while it sleeps, so a write timed on the launcher's clock would read
 * as instant whether the handheld slept or was refused. */
static unsigned boot_ms(void)
{
#ifdef CLOCK_BOOTTIME
	struct timespec ts;

	if (clock_gettime(CLOCK_BOOTTIME, &ts) == 0)
		return (unsigned)((long)ts.tv_sec * 1000L + ts.tv_nsec / 1000000L);
#endif
	return 0;
}

/* One word into one file under `dir`. sysfs takes the word itself; a failing
 * open or write leaves its errno in *err. */
static bool write_word(const char *dir, const char *file, const char *word, int *err)
{
	char path[128];
	size_t n = strlen(word);
	ssize_t w;
	int fd;

	snprintf(path, sizeof path, "%s/%s", dir, file);
	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0) {
		*err = errno;
		return false;
	}
	w = write(fd, word, n);
	*err = w == (ssize_t)n ? 0 : (w < 0 ? errno : EIO);
	close(fd);
	return w == (ssize_t)n;
}

/* A number from one file under `dir`, or -1 when it is not there. */
static int read_number(const char *dir, const char *file)
{
	char path[128], buf[32];
	ssize_t n;
	int fd;

	snprintf(path, sizeof path, "%s/%s", dir, file);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return -1;
	n = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n <= 0) return -1;
	buf[n] = '\0';
	return atoi(buf);
}

bool lid_suspend(const char *dir, lid_suspend_result *r)
{
	int err = 0;

	memset(r, 0, sizeof *r);
	r->success_before = r->success_after = -1;

	/* Deep first: the state `mem` comes to is this choice, and s2idle leaves
	 * the SoC awake, which is the failure this whole path exists to stop. A
	 * tree without the file still takes `mem` at whatever its default is, so
	 * that is said (ENOENT) and the suspend goes on. */
	if (!write_word(dir, LID_MEM_SLEEP_FILE, LID_MEM_SLEEP_DEEP, &err))
		r->sleep_err = err;

	r->success_before = read_number(dir, LID_STATS_DIR "/" LID_STATS_SUCCESS);
	{
		unsigned t0 = boot_ms();

		r->wrote = write_word(dir, LID_STATE_FILE, LID_SUSPEND_MEM, &r->err);
		r->elapsed_ms = boot_ms() - t0;
	}
	if (r->success_before >= 0)
		r->success_after = read_number(dir, LID_STATS_DIR "/" LID_STATS_SUCCESS);
	return r->wrote;
}

bool lid_slept(const lid_suspend_result *r)
{
	if (!r->wrote) return false;
	/* The kernel's own count is the proof, both ways: a count that did not
	 * move is a suspend that did not happen, however long the write took. */
	if (r->success_before >= 0 && r->success_after >= 0)
		return r->success_after > r->success_before;
	return r->elapsed_ms >= LID_SLEEP_MIN_MS;
}

lid_sleep lid_decide(const lid_suspend_result *r, int lid)
{
	if (!r->wrote) return LID_FELL_BACK;
	/* A return with the switch open is the wake the player asked for,
	 * however long the write took. With it still closed the handheld must
	 * not be left awake behind a dark screen, whether the kernel refused the
	 * write, a wakeup fired before it went down, or it slept and something
	 * woke it with the lid shut. */
	return lid == LID_OPEN ? LID_SLEPT : LID_FELL_BACK;
}

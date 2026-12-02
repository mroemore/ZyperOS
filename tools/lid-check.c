/* SPDX-License-Identifier: GPL-3.0-only */
/* The lid's policy (src/lid.h), with no device and no SDL.
 *
 * What the maintainer decided each state does: MP4 playing locks its screen
 * and the sound goes on; a game saves and suspends; a menu or the shelf
 * suspends; POWER is not the lid's business at all. The states a handheld
 * meets: no lid, closed, open, a sleep that really took, a suspend the
 * kernel refused (screen-off sleep), the lock, and a lid whose switch
 * appears after the launcher started.
 *
 * And the suspend request itself, against a fake /sys/power: `mem` into
 * `state` and `deep` into `mem_sleep`, which is the one thing this check
 * exists for - the old path wrote `deep` to `state`, the kernel answered
 * EINVAL every time, and the screen-off fallback hid it. A state file that
 * receives anything but `mem` fails here.
 *
 * The device's own switch reader (polling for a node that appears later) and
 * a real suspend are the unit's to prove; docs/devices/rg35xxsp.md says how.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

static void ck_eq_int(int got, int want, const char *what)
{
	checks++;
	if (got != want) {
		failures++;
		fprintf(stderr, "FAIL: %s: got %d, want %d\n", what, got, want);
	}
}

static void ck_eq_str(const char *got, const char *want, const char *what)
{
	checks++;
	if (!got || strcmp(got, want)) {
		failures++;
		fprintf(stderr, "FAIL: %s: got \"%s\", want \"%s\"\n", what,
		        got ? got : "(null)", want);
	}
}

/* ---- the sleep path's steps, in the order they run ------------------------ */

static char g_seq[32];
static size_t g_seq_n;

static void step(char c)
{
	if (g_seq_n + 1 < sizeof g_seq) {
		g_seq[g_seq_n++] = c;
		g_seq[g_seq_n] = '\0';
	}
}

static bool step_flush(void) { step('F'); return true; }
static void step_stop(void) { step('S'); }
static void step_resume(void) { step('R'); }
static void step_screen(bool on) { step(on ? 'L' : 'O'); }
static lid_sleep g_sleep = LID_SLEPT;
static lid_sleep step_suspend(void) { step('D'); return g_sleep; }

static const lid_sleep_ops g_ops = {
	step_flush, step_stop, step_resume, step_screen, step_suspend
};

static void steps_reset(void)
{
	g_seq_n = 0;
	g_seq[0] = '\0';
	g_sleep = LID_SLEPT;
}

/* ---- a fake /sys/power ---------------------------------------------------- */

static char g_dir[224];
static char g_state[320], g_mem_sleep[320], g_success[384];

static bool write_text(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	ssize_t n;

	if (fd < 0) return false;
	n = write(fd, text, strlen(text));
	close(fd);
	return n == (ssize_t)strlen(text);
}

static bool read_text(const char *path, char *out, size_t n)
{
	ssize_t got;
	int fd;

	if ((fd = open(path, O_RDONLY)) < 0) return false;
	got = read(fd, out, n - 1);
	close(fd);
	if (got < 0) return false;
	out[got] = '\0';
	while (got > 0 && (out[got - 1] == '\n' || out[got - 1] == '\r')) out[--got] = '\0';
	return true;
}

/* A power tree under build-native: `state` as a file (empty), mem_sleep when
 * `deep` is true, the kernel's count when `stats` is set, and a `state` that
 * cannot be opened when `refuse` is set. */
static bool fake_power(bool mem_sleep, bool stats, bool refuse)
{
	char stats_dir[320];

	snprintf(g_dir, sizeof g_dir, "build-native/lid-check.XXXXXX");
	if (!mkdtemp(g_dir)) {
		fprintf(stderr, "mkdtemp: %s\n", strerror(errno));
		return false;
	}
	snprintf(g_state, sizeof g_state, "%s/state", g_dir);
	snprintf(g_mem_sleep, sizeof g_mem_sleep, "%s/mem_sleep", g_dir);
	if (refuse) {
		if (mkdir(g_state, 0755) != 0) return false;
	} else if (!write_text(g_state, "")) {
		return false;
	}
	if (mem_sleep && !write_text(g_mem_sleep, "")) return false;
	if (stats) {
		snprintf(stats_dir, sizeof stats_dir, "%s/suspend_stats", g_dir);
		if (mkdir(stats_dir, 0755) != 0) return false;
		snprintf(g_success, sizeof g_success, "%s/success", stats_dir);
		if (!write_text(g_success, "7\n")) return false;
	}
	return true;
}

static void fake_power_cleanup(void)
{
	char path[360];

	snprintf(path, sizeof path, "%s/suspend_stats/success", g_dir);
	unlink(path);
	snprintf(path, sizeof path, "%s/suspend_stats", g_dir);
	rmdir(path);
	unlink(g_state);
	unlink(g_mem_sleep);
	rmdir(g_dir);
}

/* ---- the policy ---------------------------------------------------------- */

static void ck_place_does_nothing(lid_place place, const char *name)
{
	lid_state s = { 0 };

	ck_eq_int(lid_frame(&s, LID_NO_LID, place), LID_ACT_NONE, name);
	ck_eq_int(lid_frame(&s, LID_NO_LID, place), LID_ACT_NONE, name);
	ck(!s.asleep && !s.locked, name);
}

int main(void)
{
	lid_state s;
	lid_suspend_result r;
	char text[64];

	/* The interface the device and the policy agree on */
	ck(LID_NO_LID == -1, "the answers: -1 no lid");
	ck(LID_OPEN == 0, "the answers: 0 open");
	ck(LID_CLOSED == 1, "the answers: 1 closed");

	/* An open lid asks for nothing, whatever the place: the lid acts on an
	 * edge, and nothing else. POWER never reaches this file, so its press
	 * and hold stay the resident's and src/powerhold.h's. */
	{
		lid_place places[] = { LID_AT_MENU, LID_AT_MP4, LID_AT_GAME };
		size_t i;

		s = (lid_state){ 0 };
		for (i = 0; i < sizeof places / sizeof places[0]; i++)
			ck_eq_int(lid_frame(&s, LID_OPEN, places[i]), LID_ACT_NONE,
			          "an open lid asks for nothing");
		ck(!s.asleep && !s.locked, "an open lid leaves the state alone");
	}

	/* No lid: every place does nothing, however often */
	ck_place_does_nothing(LID_AT_MENU, "no lid: a menu frame does nothing");
	ck_place_does_nothing(LID_AT_MP4, "no lid: an MP4 frame does nothing");
	ck_place_does_nothing(LID_AT_GAME, "no lid: a game frame does nothing");

	/* A menu: a close suspends once, an open wakes it, and a close suspends
	 * again. The screen is out from the close until the open. */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "menu: the close sleeps");
	ck(s.asleep && !s.locked, "menu: asleep");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_NONE, "menu: the next frame does nothing");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MENU), LID_ACT_WAKE, "menu: the open wakes");
	ck(!s.asleep, "menu: awake");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MENU), LID_ACT_NONE, "menu: the next open frame does nothing");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "menu: the second close sleeps");

	/* MP4 playing: the screen locks, the sound goes on, and the open is not a
	 * wake (the lock has its own SELECT+START). */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MP4), LID_ACT_LOCK, "MP4: the close locks");
	ck(s.locked && !s.asleep, "MP4: locked, not asleep");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MP4), LID_ACT_NONE, "MP4: the next frame does nothing");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MP4), LID_ACT_NONE, "MP4: the open is not a wake");
	ck(!s.locked && !s.asleep, "MP4: unlocked by the open");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MP4), LID_ACT_LOCK, "MP4: the second close locks");

	/* A game: the same close and open, with the game's own steps (below) */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_GAME), LID_ACT_SLEEP, "game: the close sleeps");
	ck(s.asleep, "game: asleep");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_GAME), LID_ACT_WAKE, "game: the open wakes");

	/* A lid whose switch appears after the launcher started: nothing at all
	 * until it is there, then a close works like any other. */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_NO_LID, LID_AT_MENU), LID_ACT_NONE, "late lid: nothing before it");
	ck_eq_int(lid_frame(&s, LID_NO_LID, LID_AT_MENU), LID_ACT_NONE, "late lid: still nothing");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "late lid: the close sleeps");

	/* A suspend that took: the steps light the screen, lid_note_wake forgets
	 * the sleep, and the open that woke the kernel is not a second wake. */
	s = (lid_state){ 0 };
	lid_frame(&s, LID_CLOSED, LID_AT_MENU);
	ck(s.asleep, "took: asleep before the steps");
	lid_note_wake(&s);
	ck(!s.asleep, "took: awake after the steps");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MENU), LID_ACT_NONE, "took: the open is not a second wake");

	/* A suspend the kernel refused: the screen stays out, the game stopped,
	 * until the open, which runs the wake steps; then a close sleeps again. */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "refused: the close sleeps");
	ck(s.asleep, "refused: still asleep after the fallback");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_NONE, "refused: nothing while it stays shut");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MENU), LID_ACT_WAKE, "refused: the open wakes");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "refused: and the next close sleeps");

	/* No bounce guard: the device tree's gpio-keys debounces the switch, so a
	 * close, an open and a close a moment later is two sleeps. The old code
	 * held 300 ms here; that value is in the SP's tree now. */
	s = (lid_state){ 0 };
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "debounce: the first close");
	ck_eq_int(lid_frame(&s, LID_OPEN, LID_AT_MENU), LID_ACT_WAKE, "debounce: the open");
	ck_eq_int(lid_frame(&s, LID_CLOSED, LID_AT_MENU), LID_ACT_SLEEP, "debounce: a close at once sleeps again");

	/* The sleep path, in order: flush the save, stop the game, the screen
	 * out, suspend; and on a real sleep, continue the game and light the
	 * screen. The flush is before the stop (a save in the last second is not
	 * lost). */
	steps_reset();
	ck_eq_int(lid_sleep_steps(&g_ops), LID_SLEPT, "steps: a real sleep");
	ck_eq_str(g_seq, "FSODRL", "steps: flush, stop, screen out, mem, resume, light");
	steps_reset();
	g_sleep = LID_FELL_BACK;
	ck_eq_int(lid_sleep_steps(&g_ops), LID_FELL_BACK, "steps: a fallback");
	ck_eq_str(g_seq, "FSOD", "steps: a fallback leaves the screen out and the game stopped");
	steps_reset();
	lid_wake_steps(&g_ops);
	ck_eq_str(g_seq, "RL", "steps: a wake continues the game, then lights the screen");

	/* The shelf's sleep is the same path with nothing to flush or stop */
	{
		const lid_sleep_ops shelf = { NULL, NULL, NULL, step_screen, step_suspend };

		steps_reset();
		lid_sleep_steps(&shelf);
		ck_eq_str(g_seq, "ODL", "steps: the shelf flushes and stops nothing");
	}

	/* ---- the suspend request, against a fake /sys/power ------------------ */

	ck_eq_str(LID_SUSPEND_MEM, "mem", "the state is mem");
	ck_eq_str(LID_MEM_SLEEP_DEEP, "deep", "mem_sleep is deep");
	ck(strcmp(LID_SUSPEND_MEM, LID_MEM_SLEEP_DEEP) != 0,
	   "the state is not `deep`: /sys/power/state takes freeze, standby, mem and disk");

	if (fake_power(true, true, false)) {
		memset(&r, 0, sizeof r);
		ck(lid_suspend(g_dir, &r), "request: the write took");
		ck(r.wrote && r.err == 0, "request: wrote, no errno");
		ck(r.success_before == 7, "request: the count read before");
		ck(read_text(g_state, text, sizeof text), "request: the state file reads back");
		ck_eq_str(text, "mem", "request: `mem` went into state (NOT `deep`)");
		ck(read_text(g_mem_sleep, text, sizeof text), "request: mem_sleep reads back");
		ck_eq_str(text, "deep", "request: `deep` went into mem_sleep");
		ck(r.sleep_err == 0, "request: mem_sleep took it");

		/* The count did not move (the fake does not suspend), so the count is
		 * what says no: the clock alone must not claim a sleep. */
		ck(!lid_slept(&r), "lid_slept: the count did not move, so no");
		/* The policy still calls a taken write with the lid open a sleep
		 * (the screen is back), and a shut lid a fallback whatever the
		 * write did. */
		ck_eq_int(lid_decide(&r, LID_OPEN), LID_SLEPT, "decide: wrote, lid open");
		ck_eq_int(lid_decide(&r, LID_CLOSED), LID_FELL_BACK, "decide: wrote, lid shut");
		ck_eq_int(lid_decide(&r, LID_NO_LID), LID_FELL_BACK, "decide: wrote, no switch to read");
		fake_power_cleanup();
	} else {
		ck(0, "a fake /sys/power could not be made");
	}

	/* The kernel's count is the proof when it moves, however short the time;
	 * and a count that stays is a refusal however long. */
	{
		lid_suspend_result moved = { .wrote = true, .elapsed_ms = 0,
		                             .success_before = 7, .success_after = 8 };
		lid_suspend_result still = { .wrote = true, .elapsed_ms = 600000,
		                             .success_before = 7, .success_after = 7 };

		ck(lid_slept(&moved), "lid_slept: the count moved, a real sleep in 0 ms");
		ck(!lid_slept(&still), "lid_slept: the count stayed, so no sleep in ten minutes");
	}

	/* Without the count, the clock decides: two seconds or more */
	{
		lid_suspend_result r0 = { .wrote = true, .elapsed_ms = 0,
		                          .success_before = -1, .success_after = -1 };
		lid_suspend_result r1 = { .wrote = true, .elapsed_ms = LID_SLEEP_MIN_MS - 1,
		                          .success_before = -1, .success_after = -1 };
		lid_suspend_result r2 = { .wrote = true, .elapsed_ms = LID_SLEEP_MIN_MS,
		                          .success_before = -1, .success_after = -1 };
		lid_suspend_result rf = { .wrote = false, .err = EINVAL, .elapsed_ms = 600000,
		                          .success_before = -1, .success_after = -1 };

		ck(!lid_slept(&r0), "clock: 0 ms is not a sleep");
		ck(!lid_slept(&r1), "clock: 1999 ms is not a sleep");
		ck(lid_slept(&r2), "clock: 2000 ms is a sleep");
		ck(!lid_slept(&rf), "clock: a refused write is not a sleep, however long");
	}

	/* A kernel that refuses: the errno is what is said, and the state is the
	 * screen-off fallback. */
	if (fake_power(true, false, true)) {
		memset(&r, 0, sizeof r);
		ck(!lid_suspend(g_dir, &r), "refused: the write did not take");
		ck(!r.wrote && r.err == EISDIR, "refused: EISDIR, the kernel's reason");
		ck_eq_int(lid_decide(&r, LID_OPEN), LID_FELL_BACK, "refused: the fallback, even with the lid open");
		ck_eq_int(lid_decide(&r, LID_CLOSED), LID_FELL_BACK, "refused: the fallback with it shut");
		fake_power_cleanup();
	} else {
		ck(0, "a refusing fake /sys/power could not be made");
	}

	/* A tree without mem_sleep: `mem` still goes, and the default depth is
	 * said (ENOENT), not hidden. */
	if (fake_power(false, false, false)) {
		memset(&r, 0, sizeof r);
		ck(lid_suspend(g_dir, &r), "no mem_sleep: the state still took the write");
		ck_eq_int(r.sleep_err, ENOENT, "no mem_sleep: said as ENOENT");
		ck(read_text(g_state, text, sizeof text), "no mem_sleep: the state reads back");
		ck_eq_str(text, "mem", "no mem_sleep: still `mem`");
		fake_power_cleanup();
	} else {
		ck(0, "a fake /sys/power without mem_sleep could not be made");
	}

	printf("lid: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}

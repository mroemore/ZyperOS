/* SPDX-License-Identifier: GPL-3.0-only */
/* A game's loading state. See src/loading.h. */
#include "loading.h"

#include "diatom.h"
#include "diatom_port.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* A frame of the picture every this many microseconds: 30 a second, half the
 * panel's rate. The bar's sweep reads as smooth at it, Zyper's loop is 12,
 * and every frame is a copy of the whole surface the load shares the CPU
 * with. Before the picture has come, the turn is when the file is looked
 * for. */
#define LOADING_FRAME_US 33333u

static struct {
	pthread_mutex_t mx;
	pthread_cond_t  wake;      /* the thread: a load, or its end */
	pthread_cond_t  idle;      /* the frame loop: the thread is asleep again */
	bool            made;      /* the thread is there */
	bool            on;        /* a load is in flight (begin to end) */
	unsigned        gen;       /* which load: one more at each begin */
	bool            showing;   /* past the hold: the thread asks and draws */
	char            path[1024];
	unsigned        hold_ms, in_ms;
	int             w, h;
	uint64_t        t0_us;     /* when the load was asked for */
	loadpic_stage   stage;
	double          progress;
	uint32_t        seq;       /* the last LOADING's */
	bool            shown;     /* this load's picture reached the panel */
} L;

/* The lock and the two conditions, made once before the first load */
static pthread_once_t L_once = PTHREAD_ONCE_INIT;

static void L_init(void)
{
	pthread_mutex_init(&L.mx, NULL);
	pthread_cond_init(&L.wake, NULL);
	pthread_cond_init(&L.idle, NULL);
}

static const char *const STAGE_NAME[LOADPIC_STAGES] = {
	"", "unpack", "load", "restore", "resume"
};

/* Load `gen` is still the one in flight */
static bool going(unsigned gen) { return L.on && L.gen == gen; }

/* Asleep until `at_us` on the port's clock, or until load `gen` ends: false
 * when it ended. Under L.mx. pthread_cond_timedwait takes the wall clock
 * (macOS has no other for it), so the deadline is put on it afresh each
 * turn and the port's monotonic clock decides. */
static bool sleep_until(uint64_t at_us, unsigned gen)
{
	while (going(gen)) {
		uint64_t now = diatom_port_now_us(), d;
		struct timespec ts;

		if (now >= at_us) return true;
		d = at_us - now;
		clock_gettime(CLOCK_REALTIME, &ts);
		ts.tv_sec += (time_t)(d / 1000000u);
		ts.tv_nsec += (long)(d % 1000000u) * 1000L;
		if (ts.tv_nsec >= 1000000000L) {
			ts.tv_sec++;
			ts.tv_nsec -= 1000000000L;
		}
		pthread_cond_timedwait(&L.wake, &L.mx, &ts);
	}
	return false;
}

/* The picture, when the launcher has written it for request `seq`: false
 * while it is not there yet, or is the last request's. Said once when it is
 * there and is no picture. */
static bool read_pic(const char *path, int w, int h, uint32_t seq, loadpic *out, bool *said)
{
	struct stat st;
	uint8_t *mem;
	char why[128];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = 0;

	if (fd < 0) return false;
	if (fstat(fd, &st) != 0 || st.st_size < LOADPIC_HEAD || !(mem = malloc((size_t)st.st_size))) {
		close(fd);
		return false;
	}
	while (got < st.st_size) {
		ssize_t r = read(fd, mem + got, (size_t)(st.st_size - got));

		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) break;
		got += r;
	}
	close(fd);
	if (got != st.st_size) {
		free(mem);
		return false;
	}
	if (loadpic_parse(mem, (size_t)got, w, h, seq, out, why, sizeof why)) return true;
	loadpic_free(out);
	/* The last load's picture is there until the launcher writes this one:
	 * not worth a word. Anything else is. */
	if (!*said && !strstr(why, "answers request")) {
		fprintf(stderr, "diatom: loading: %s is no picture to show: %s\n", path, why);
		*said = true;
	}
	return false;
}

/* One load, `gen`: the hold, then the request and a frame at each turn
 * until it ends. Under L.mx, which it lets go while it reads and draws. */
static void show(unsigned gen)
{
	char path[sizeof L.path];
	uint32_t *frame = NULL, *shown = NULL, seq;
	uint64_t t0, asked, came = 0;
	unsigned in_ms, frames = 0;
	int w, h;
	loadpic_stage stage0;
	loadpic pic;
	bool have = false, said = false;
	struct timespec c0, c1;

	memset(&pic, 0, sizeof pic);
	/* The picture is asked for as the load starts, so it is ready by the
	 * hold: the launcher takes 170 to 340 ms to draw and write it on a
	 * Pixel 2, and asked at the hold it came that late (rc.7, 2026-11-30).
	 * Asked under the lock, which the end takes: LOADING is on the socket
	 * before RUNNING whatever the end's timing, and a load that ends first
	 * tells the launcher to stop by its RUNNING. The last load's file is
	 * gone before: one there after is this request's, or a late answer to
	 * an earlier one, which its seq refuses. */
	seq = ++L.seq;
	snprintf(path, sizeof path, "%s", L.path);
	w = L.w;
	h = L.h;
	in_ms = L.in_ms;
	t0 = L.t0_us;
	stage0 = L.stage;
	if (unlink(path) != 0 && errno != ENOENT)
		fprintf(stderr, "diatom: loading: could not remove %s: %s\n", path, strerror(errno));
	diatom_proto_send("LOADING\tpath=%s\tw=%d\th=%d\tseq=%u\tstage=%s", path, w, h,
	                  (unsigned)seq, STAGE_NAME[stage0]);
	asked = diatom_port_now_us();
	/* Shown only if still loading at the hold: from there the end waits for
	 * this thread, which may be drawing */
	if (!sleep_until(t0 + (uint64_t)L.hold_ms * 1000u, gen)) return;
	L.showing = true;
	pthread_mutex_unlock(&L.mx);

	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c0);
	frame = malloc((size_t)w * (size_t)h * 4);
	/* What the panel shows, for the picture to come in over, where the
	 * launcher cannot hand it over and the port can read it (the Brick's
	 * framebuffer): read while the launcher draws */
	shown = malloc((size_t)w * (size_t)h * 4);
	if (shown && !diatom_port_shown(shown, w, h)) {
		free(shown);
		shown = NULL;
	}

	pthread_mutex_lock(&L.mx);
	while (going(gen)) {
		loadpic_stage stage = L.stage;
		double progress = L.progress;
		uint64_t now;

		pthread_mutex_unlock(&L.mx);
		now = diatom_port_now_us();
		if (!have && frame && (have = read_pic(path, w, h, seq, &pic, &said))) {
			came = now;
			if (!pic.from) pic.from = shown;
			fprintf(stderr, "diatom: loading: still loading %u ms in; its picture shown %u ms "
			        "after it was asked for\n", (unsigned)((now - t0) / 1000u),
			        (unsigned)((came - asked) / 1000u));
		}
		if (have) {
			loadpic_frame(&pic, frame, (unsigned)((now - came) / 1000u), in_ms, stage, progress);
			diatom_port_loading(frame, w, h);
			frames++;
		}
		pthread_mutex_lock(&L.mx);
		if (have) L.shown = true;
		sleep_until(now + LOADING_FRAME_US, gen);
	}
	pthread_mutex_unlock(&L.mx);

	/* What it cost: the thread's own CPU, which the load shared */
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c1);
	{
		double cpu = (double)(c1.tv_sec - c0.tv_sec) * 1e3 + (double)(c1.tv_nsec - c0.tv_nsec) / 1e6;

		if (have)
			fprintf(stderr, "diatom: loading: its picture up %u ms, %u frames, %.1f ms of CPU "
			        "(%.2f ms a frame)\n", (unsigned)((diatom_port_now_us() - came) / 1000u),
			        frames, cpu, frames ? cpu / frames : 0.0);
		else
			fprintf(stderr, "diatom: loading: the load ended %u ms after the picture was "
			        "asked for, before it came\n",
			        (unsigned)((diatom_port_now_us() - asked) / 1000u));
	}
	free(frame);
	free(shown);
	loadpic_free(&pic);
	pthread_mutex_lock(&L.mx);
}

static void *loading_thread(void *arg)
{
	unsigned done = 0;

	pthread_mutex_lock(&L.mx);
	for (;;) {
		while (!L.on || L.gen == done) pthread_cond_wait(&L.wake, &L.mx);
		done = L.gen;
		show(done);
		if (L.showing) {
			L.showing = false;
			pthread_cond_broadcast(&L.idle);
		}
	}
	return arg;
}

void diatom_loading_begin(const char *path, unsigned hold_ms, unsigned in_ms, int w, int h,
                          loadpic_stage stage)
{
	pthread_t th;

	pthread_once(&L_once, L_init);
	diatom_loading_end();
	if (!path || !*path || w <= 0 || h <= 0) return;
	pthread_mutex_lock(&L.mx);
	if (!L.made) {
		if (pthread_create(&th, NULL, loading_thread, NULL) != 0) {
			pthread_mutex_unlock(&L.mx);
			fprintf(stderr, "diatom: loading: no thread for the loading picture: %s\n",
			        strerror(errno));
			return;
		}
		pthread_detach(th);
		L.made = true;
		/* Requests numbered from the process's own start, so a file a
		 * Diatom before this one left is never taken for this one's */
		L.seq = (uint32_t)getpid() << 16;
	}
	snprintf(L.path, sizeof L.path, "%s", path);
	L.hold_ms = hold_ms;
	L.in_ms = in_ms;
	L.w = w;
	L.h = h;
	L.t0_us = diatom_port_now_us();
	L.stage = stage;
	L.progress = -1;
	L.shown = false;
	L.gen++;
	L.on = true;
	pthread_cond_broadcast(&L.wake);
	pthread_mutex_unlock(&L.mx);
}

void diatom_loading_stage(loadpic_stage stage)
{
	pthread_once(&L_once, L_init);
	pthread_mutex_lock(&L.mx);
	if (L.stage != stage) {
		L.stage = stage;
		L.progress = -1;
	}
	pthread_mutex_unlock(&L.mx);
}

void diatom_loading_progress(double frac)
{
	pthread_once(&L_once, L_init);
	pthread_mutex_lock(&L.mx);
	L.progress = frac;
	pthread_mutex_unlock(&L.mx);
}

/* A load that ended inside the hold costs a signal: the thread, asleep in
 * the hold, finds it over when it wakes, and nothing here waits for it. One
 * past the hold is waited for, as the thread may be drawing. */
bool diatom_loading_end(void)
{
	bool shown;

	pthread_once(&L_once, L_init);
	pthread_mutex_lock(&L.mx);
	if (!L.on) {
		pthread_mutex_unlock(&L.mx);
		return false;
	}
	L.on = false;
	pthread_cond_broadcast(&L.wake);
	while (L.showing) pthread_cond_wait(&L.idle, &L.mx);
	shown = L.shown;
	L.shown = false;
	pthread_mutex_unlock(&L.mx);
	return shown;
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's own mix, the arithmetic (src/pcmmix.h): what a Bluetooth
 * headset hears of the interface sounds and the menu music together, its
 * stream being one program's at a time (src/pcm_share.h). A ring that wraps
 * and never gives more than it holds, a sum held to 16 bits, and a ramp that
 * reaches silence, and full again, without a step bigger than its own.
 *
 * Links src/pcmmix.c and NOT SDL or ALSA. */
#include "../src/pcmmix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

#define CAP 8

static void ring(void)
{
	int16_t r[2 * CAP], in[2 * 12], got[2 * 12];
	int32_t acc[2 * 12];
	unsigned w = 0, t = 0;
	int k, n;

	printf("the ring:\n");
	for (k = 0; k < 2 * 12; k++) in[k] = (int16_t)(k + 1);
	ck(pcmmix_put(r, CAP, &w, t, in, 12) == CAP, "a write longer than the room: the room");
	ck(w - t == CAP, "...and it holds that");
	ck(pcmmix_put(r, CAP, &w, t, in, 1) == 0, "full: nothing more");

	memset(acc, 0, sizeof acc);
	ck(pcmmix_take(r, CAP, &t, w, acc, 5) == 5, "five taken");
	ck(acc[0] == 1 && acc[1] == 2 && acc[8] == 9 && acc[9] == 10, "oldest first, both sides");
	ck(pcmmix_put(r, CAP, &w, t, in + 2 * CAP, 4) == 4, "four more, across the end");
	memset(acc, 0, sizeof acc);
	n = pcmmix_take(r, CAP, &t, w, acc, 12);
	ck(n == 7, "all it holds, and no more: seven");
	for (k = 0; k < 2 * n; k++) got[k] = (int16_t)acc[k];
	ck(got[0] == 11 && got[5] == 16, "the three left from the first write");
	ck(got[6] == 17 && got[13] == 24, "then the four after the wrap, in order");
	ck(acc[2 * 7] == 0 && acc[2 * 11 + 1] == 0, "past what it held: silence");
	ck(w == t, "empty again");
	ck(pcmmix_take(r, CAP, &t, w, acc, 4) == 0, "empty: nothing taken");

	/* The counts wrap; only their difference matters */
	w = t = 0xfffffffeu;
	ck(pcmmix_put(r, CAP, &w, t, in, 4) == 4 && w - t == 4, "counts past the top of unsigned");
	memset(acc, 0, sizeof acc);
	ck(pcmmix_take(r, CAP, &t, w, acc, 4) == 4 && acc[0] == 1 && acc[7] == 8,
	   "...read back whole");
}

static void sum(void)
{
	int32_t acc[2 * 2] = { 0 };
	int16_t a[2 * 2] = { 30000, -30000, 1000, -1000 }, b[2 * 2] = { 10000, -10000, 2000, -2000 };
	int16_t ra[2 * 4], rb[2 * 4], out[2 * 2];
	unsigned wa = 0, ta = 0, wb = 0, tb = 0;
	int g = PCMMIX_UNITY;

	printf("the sum:\n");
	pcmmix_put(ra, 4, &wa, ta, a, 2);
	pcmmix_put(rb, 4, &wb, tb, b, 2);
	pcmmix_take(ra, 4, &ta, wa, acc, 2);
	pcmmix_take(rb, 4, &tb, wb, acc, 2);
	pcmmix_out(acc, out, 2, &g, PCMMIX_UNITY, 1);
	ck(out[0] == 32767 && out[1] == -32768, "two loud sounds held to the 16-bit range");
	ck(out[2] == 3000 && out[3] == -3000, "two quiet ones simply added");
}

/* A frame of full scale through a ramp: the steps it moves by */
static void ramp(void)
{
	enum { N = 960, STEP = (PCMMIX_UNITY + 479) / 480 };
	int32_t *acc = malloc(sizeof *acc * 2 * N);
	int16_t *out = malloc(sizeof *out * 2 * N);
	int g = PCMMIX_UNITY, f, worst = 0;

	printf("the ramp:\n");
	for (f = 0; f < 2 * N; f++) acc[f] = 30000;
	pcmmix_out(acc, out, N, &g, 0, STEP);
	ck(g == 0, "muted: the gain reaches nothing");
	ck(out[0] < 30000 && out[0] > 29000, "...from where it was, not from nothing");
	for (f = 1; f < N; f++) {
		int d = abs(out[2 * f] - out[2 * (f - 1)]);

		if (d > worst) worst = d;
	}
	ck(worst <= 30000 * STEP / PCMMIX_UNITY + 1, "no step larger than the ramp's own: no click");
	ck(out[2 * 480] == 0 && out[2 * (N - 1) + 1] == 0, "silent from the ramp's end");
	pcmmix_out(acc, out, N, &g, PCMMIX_UNITY, STEP);
	ck(g == PCMMIX_UNITY, "unmuted: back to full");
	ck(out[0] > 0 && out[0] < 100, "...rising from silence");
	ck(out[2 * (N - 1)] == 30000, "...and the sound as it was");
	g = PCMMIX_UNITY;
	pcmmix_out(acc, out, 4, &g, PCMMIX_UNITY, STEP);
	ck(out[0] == 30000 && out[7] == 30000, "at full, nothing changes");
	free(acc);
	free(out);
}

int main(void)
{
	ring();
	sum();
	ramp();
	if (fails) { printf("\n%d launcher mix check(s) failed\n", fails); return 1; }
	printf("\nok: the launcher's mix rings, sums and ramps as it should\n");
	return 0;
}

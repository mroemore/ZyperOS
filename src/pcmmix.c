/* SPDX-License-Identifier: GPL-3.0-only */
/* See src/pcmmix.h. No SDL, no ALSA, no threads: tools/pcmmix-check.c links
 * this alone. */
#include "pcmmix.h"

#include <string.h>

int pcmmix_put(int16_t *ring, int cap, unsigned *w, unsigned r,
               const int16_t *src, int frames)
{
	int room = cap - (int)(*w - r), n, at, first;

	if (frames > room) frames = room;
	if (frames <= 0) return 0;
	at = (int)(*w % (unsigned)cap);
	first = cap - at < frames ? cap - at : frames;
	memcpy(ring + 2 * at, src, (size_t)first * 2 * sizeof *ring);
	n = frames - first;
	if (n) memcpy(ring, src + 2 * first, (size_t)n * 2 * sizeof *ring);
	*w += (unsigned)frames;
	return frames;
}

int pcmmix_take(const int16_t *ring, int cap, unsigned *r, unsigned w,
                int32_t *acc, int frames)
{
	int have = (int)(w - *r), k;

	if (frames > have) frames = have;
	for (k = 0; k < frames; k++) {
		int at = (int)((*r + (unsigned)k) % (unsigned)cap);

		acc[2 * k]     += ring[2 * at];
		acc[2 * k + 1] += ring[2 * at + 1];
	}
	if (frames > 0) *r += (unsigned)frames;
	return frames > 0 ? frames : 0;
}

void pcmmix_out(const int32_t *acc, int16_t *out, int frames, int *gain, int target,
                int step)
{
	int g = *gain, f, c;

	for (f = 0; f < frames; f++) {
		if (g < target) g = target - g > step ? g + step : target;
		else if (g > target) g = g - target > step ? g - step : target;
		for (c = 0; c < 2; c++) {
			int64_t v = (int64_t)acc[2 * f + c] * g / PCMMIX_UNITY;

			if (v > 32767) v = 32767;
			if (v < -32768) v = -32768;
			out[2 * f + c] = (int16_t)v;
		}
	}
	*gain = g;
}

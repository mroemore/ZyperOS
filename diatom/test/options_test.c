/* SPDX-License-Identifier: MPL-2.0 */
/* OPTIONS lines (src/options.c, diatom_options_emit): a list longer than one
 * line carries on in OPTMORE lines, whole values only.
 *
 *   - Gambatte's Internal Palette (gambatte_gb_internal_palette) is 55
 *     values and some 640 bytes. They went into 512 bytes and stopped where
 *     that ran out: the list ended in "Sp", half a value, and a launcher
 *     that offered it got ERROR code=bad_option back. Its TWB64 packs are
 *     100 values each, some 2,900 bytes.
 *   - libretro allows 128 values an option, and labels for each; every one
 *     arrives, whole and in order, with its own label, and no line is longer
 *     than proto.c sends (1022 characters).
 *   - A value Diatom could not take back in SETOPT (128 bytes or more, or
 *     with a pipe in it) is not offered, and its label goes with it.
 *
 * Offline and instant: it links src/options.c alone, with the protocol's
 * send and the log stubbed here.
 *
 * Build and run:  make check-options
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diatom.h"

static int g_fail, g_pass;

static void check(int ok, const char *what)
{
	if (ok) g_pass++;
	else { g_fail++; printf("FAIL: %s\n", what); }
}

/* What went out, a line each */
#define LINES 256
static char g_line[LINES][1100];
static int  g_n, g_long;

void diatom_proto_send(const char *fmt, ...)
{
	char buf[4096];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	if (n > 1022) g_long++;
	if (g_n < LINES) snprintf(g_line[g_n++], sizeof g_line[0], "%s", buf);
}

void diatom_port_log(diatom_log_level lvl, const char *msg) { (void)lvl; (void)msg; }

/* `name`'s field on `line`, up to the next tab, into `out` */
static const char *field(const char *line, const char *name, char *out, size_t n)
{
	char key[32];
	const char *p;
	size_t i = 0;

	snprintf(key, sizeof key, "\t%s=", name);
	out[0] = '\0';
	p = strstr(line, key);
	if (!p) return NULL;
	for (p += strlen(key); *p && *p != '\t' && i + 1 < n; p++) out[i++] = *p;
	out[i] = '\0';
	return out;
}

/* Every value and label of `key`, as a launcher puts them back together:
 * its OPTION line's, then its OPTMORE lines', "|" between */
static int gather(const char *key, char *vals, char *labs, size_t n, int *more)
{
	char want[128], f[1100];
	int i, lines = 0;

	snprintf(want, sizeof want, "\tkey=%s\t", key);
	vals[0] = labs[0] = '\0';
	*more = -1;
	for (i = 0; i < g_n; i++) {
		char probe[1200];

		snprintf(probe, sizeof probe, "%s\t", g_line[i]);
		if (!strstr(probe, want)) continue;
		if (!strncmp(g_line[i], "OPTION\t", 7))
			*more = field(g_line[i], "more", f, sizeof f) ? atoi(f) : 0;
		else if (strncmp(g_line[i], "OPTMORE\t", 8)) continue;
		lines++;
		if (field(g_line[i], "values", f, sizeof f)) {
			if (vals[0]) strncat(vals, "|", n - strlen(vals) - 1);
			strncat(vals, f, n - strlen(vals) - 1);
		}
		if (field(g_line[i], "labels", f, sizeof f)) {
			if (labs[0]) strncat(labs, "|", n - strlen(labs) - 1);
			strncat(labs, f, n - strlen(labs) - 1);
		}
	}
	return lines;
}

/* Gambatte's Internal Palette, as the shipped core (vendor/cores) declares
 * it under Diatom, 2026-12-01: 55 values, 709 characters on its line */
static const char *const gambatte_pal[] = {
	"GB - DMG", "GB - Pocket", "GB - Light", "GBC - Blue", "GBC - Brown", "GBC - Dark Blue",
	"GBC - Dark Brown", "GBC - Dark Green", "GBC - Grayscale", "GBC - Green", "GBC - Inverted",
	"GBC - Orange", "GBC - Pastel Mix", "GBC - Red", "GBC - Yellow",
	"SGB - 1A", "SGB - 1B", "SGB - 1C", "SGB - 1D", "SGB - 1E", "SGB - 1F", "SGB - 1G", "SGB - 1H",
	"SGB - 2A", "SGB - 2B", "SGB - 2C", "SGB - 2D", "SGB - 2E", "SGB - 2F", "SGB - 2G", "SGB - 2H",
	"SGB - 3A", "SGB - 3B", "SGB - 3C", "SGB - 3D", "SGB - 3E", "SGB - 3F", "SGB - 3G", "SGB - 3H",
	"SGB - 4A", "SGB - 4B", "SGB - 4C", "SGB - 4D", "SGB - 4E", "SGB - 4F", "SGB - 4G", "SGB - 4H",
	"Special 1", "Special 2", "Special 3", "Special 4 (TI-83 Legacy)",
	"TWB64 - Pack 1", "TWB64 - Pack 2", "TWB64 - Pack 3", "PixelShift - Pack 1", NULL,
};

static struct retro_core_option_v2_definition defs[8];
static struct retro_core_options_v2 opts = { NULL, defs };
static char big_v[RETRO_NUM_CORE_OPTION_VALUES_MAX][48], big_l[RETRO_NUM_CORE_OPTION_VALUES_MAX][64];
static char too_long[200], long_label[200], long_desc[1400];

static void declare(void)
{
	int i;

	memset(defs, 0, sizeof defs);
	defs[0].key = "gambatte_gb_internal_palette";
	defs[0].desc = "Internal Palette";
	for (i = 0; gambatte_pal[i]; i++) defs[0].values[i].value = gambatte_pal[i];
	defs[0].default_value = "GB - DMG";

	/* libretro's most: 128 values, each with words of its own */
	defs[1].key = "big";
	defs[1].desc = "Big";
	for (i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX - 1; i++) {
		snprintf(big_v[i], sizeof big_v[i], "TWB64 %03d - Value Number %d", i + 1, i + 1);
		snprintf(big_l[i], sizeof big_l[i], "TWB64 %03d - The Words For Number %d", i + 1, i + 1);
		defs[1].values[i].value = big_v[i];
		defs[1].values[i].label = big_l[i];
	}
	defs[1].default_value = big_v[0];

	/* What could not come back: left out, its label with it */
	memset(too_long, 'x', 128);
	too_long[128] = '\0';
	memset(long_label, 'y', 150);
	long_label[150] = '\0';
	defs[2].key = "odd";
	defs[2].desc = "Odd";
	defs[2].values[0].value = "a";      defs[2].values[0].label = "Alpha";
	defs[2].values[1].value = too_long; defs[2].values[1].label = "Too Long";
	defs[2].values[2].value = "b|c";    defs[2].values[2].label = "Pipe";
	defs[2].values[3].value = "d";      defs[2].values[3].label = long_label;
	defs[2].values[4].value = "e";      defs[2].values[4].label = "Echo";
	defs[2].default_value = "a";

	defs[3].key = "short";
	defs[3].desc = "Short";
	defs[3].values[0].value = "disabled";
	defs[3].values[1].value = "enabled";
	defs[3].default_value = "disabled";

	/* A description longer than a line, ending in two-byte characters */
	for (i = 0; i < 1300; i += 2) memcpy(long_desc + i, "\xc3\xa9", 2);
	long_desc[1300] = '\0';
	defs[4].key = "wordy";
	defs[4].desc = long_desc;
	defs[4].values[0].value = "one";
	defs[4].values[1].value = "two";
	defs[4].default_value = "one";
	opts.definitions = defs;
}

int main(void)
{
	static char vals[20000], labs[20000], want[20000];
	char f[1100];
	int i, more, lines, utf8_ok = 1;
	const char *p;

	declare();
	diatom_options_bind(&opts);
	diatom_options_define_v2(&opts);
	diatom_options_emit();

	check(g_long == 0, "no line is longer than proto.c sends (1022 characters)");
	check(!strcmp(g_line[0], "OPTIONS\tcount=5"), "OPTIONS counts the options, not the lines");

	/* Gambatte's palette: every name, "Special 3" too */
	lines = gather("gambatte_gb_internal_palette", vals, labs, sizeof vals, &more);
	want[0] = '\0';
	for (i = 0; gambatte_pal[i]; i++) {
		if (i) strcat(want, "|");
		strcat(want, gambatte_pal[i]);
	}
	check(!strcmp(vals, want), "Gambatte's Internal Palette arrives whole, Special 3 and the packs too");
	check(more == lines - 1 && more >= 0, "its OPTION line's more= counts the OPTMORE lines after it");
	check(!labs[0], "and with no labels=, as its values have no words of their own");

	/* 128 values, labels and all */
	lines = gather("big", vals, labs, sizeof vals, &more);
	want[0] = '\0';
	for (i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX - 1; i++) {
		if (i) strcat(want, "|");
		strcat(want, big_v[i]);
	}
	check(!strcmp(vals, want), "libretro's most values arrive, whole and in order");
	want[0] = '\0';
	for (i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX - 1; i++) {
		if (i) strcat(want, "|");
		strcat(want, big_l[i]);
	}
	check(!strcmp(labs, want), "each with its own label, on the line its value is on");
	check(more == lines - 1 && more > 3, "over several lines, as more= says");
	for (i = 0; i < g_n; i++) {
		char v[1100], l[1100];
		int nv = 0, nl = 0;

		if (!strstr(g_line[i], "\tkey=big\t") && !strstr(g_line[i], "\tkey=big")) continue;
		if (!field(g_line[i], "values", v, sizeof v) || !field(g_line[i], "labels", l, sizeof l)) continue;
		for (p = v; *p; p++) nv += *p == '|';
		for (p = l; *p; p++) nl += *p == '|';
		check(nv == nl, "a line's labels are its own values' labels");
	}

	/* Left out what could not come back */
	gather("odd", vals, labs, sizeof vals, &more);
	check(!strcmp(vals, "a|d|e"), "a value of 128 bytes or with a pipe is not offered");
	check(!strcmp(labs, "Alpha|d|Echo"), "nor its label; a label too long to keep is the value's");
	check(more == 0, "a short list is one line");

	/* A short option is the line it always was */
	for (i = 0; i < g_n; i++)
		if (!strncmp(g_line[i], "OPTION\tkey=short\t", 17)) break;
	check(i < g_n && !strcmp(g_line[i], "OPTION\tkey=short\tvalue=disabled\tdefault=disabled"
	                                    "\tvalues=disabled|enabled\tdesc=Short"),
	      "a short option's line has no more= and no labels=");

	/* The long description: cut, at a character's start, and the values still there */
	gather("wordy", vals, labs, sizeof vals, &more);
	check(!strcmp(vals, "one|two") && more == 0, "a long description leaves room for the values");
	for (i = 0; i < g_n; i++)
		if (!strncmp(g_line[i], "OPTION\tkey=wordy\t", 17)) break;
	if (i < g_n && field(g_line[i], "desc", f, sizeof f)) {
		size_t n = strlen(f);

		utf8_ok = n > 100 && n % 2 == 0 && (unsigned char)f[n - 1] == 0xa9;
	} else utf8_ok = 0;
	check(utf8_ok, "and is cut between two characters, not inside one");

	/* Nothing past the last option's lines */
	check(!strncmp(g_line[g_n - 1], "OPTION\tkey=wordy\t", 17), "and the lines end with the last option");

	printf("options: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}

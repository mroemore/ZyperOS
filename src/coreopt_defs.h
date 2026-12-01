/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_COREOPT_DEFS_H
#define ZYPEROS_COREOPT_DEFS_H

/* Core option definitions for the Core Settings page: what a core offers
 * (key, description, default, allowed values), from Diatom's OPTIONS lines
 * or a cache under the player's userdata. The optional whitelist
 * (config/coreopts-show.cfg) can later hide keys; an absent file or an empty
 * section for a core shows every definition. No SDL. */

#include <stdbool.h>
#include <stddef.h>

#define CODEFS_MAX       96
#define CODEFS_KEY_MAX   80
#define CODEFS_VAL_MAX   128
#define CODEFS_DESC_MAX  160
/* libretro's most values for one option (RETRO_NUM_CORE_OPTION_VALUES_MAX):
 * Gambatte's TWB64 packs have 100 */
#define CODEFS_VALUES_MAX 128
/* Diatom's lines are at most 1022 characters, a list longer than that
 * carried on in OPTMORE lines, so values= and labels= are each under that */
#define CODEFS_PIPE_MAX  1024
#define CODEFS_LABELS_MAX 1024

typedef struct {
	char key[CODEFS_KEY_MAX];
	char desc[CODEFS_DESC_MAX];
	char deflt[CODEFS_VAL_MAX];
	char value[CODEFS_VAL_MAX];   /* last known / current when from OPTIONS */
	/* One heap string of the values (each cut at CODEFS_VAL_MAX), joined by
	 * NULs; vals[] points into it. Free with codef_clear / codefs_clear. */
	char *blob;
	const char *vals[CODEFS_VALUES_MAX];
	int  nvals;
	/* The core's words for each value, as labels= brings them ("MVS
	 * Europe/Asia (English)" for FBNeo's MVS_EUR), in one heap string of
	 * their own; labels[i] is NULL where none came, and the value is shown
	 * then. codef_label says which to show. */
	char *lblob;
	const char *labels[CODEFS_VALUES_MAX];
	/* OPTMORE lines still to come for this option (its OPTION line's
	 * more=), each adding values with codef_parse_more */
	int  more;
	/* Which of the values= fields each value was: one Diatom could not
	 * take back is left out, so labels= is matched by this */
	unsigned char src[CODEFS_VALUES_MAX];
} codef;

typedef struct {
	codef opt[CODEFS_MAX];
	int   n;
} codefs;

/* Free `o->blob` and `o->lblob` and zero the rest. */
void codef_clear(codef *o);

/* Free every option's blob and set `n` to 0. */
void codefs_clear(codefs *s);

/* Parse one Diatom OPTION line into `o`. False if it is not an OPTION line
 * or lacks a key. On success `o` owns a blob; clear it when done. */
bool codef_parse_line(const char *line, codef *o);

/* One OPTMORE line ("OPTMORE\tkey=<key>\tvalues=...\tlabels=..."): its
 * values, and their labels, after `o`'s. False, and `o` as it was, for a line
 * that is not one or is another option's. A long list comes as an OPTION
 * line saying more=N and N of these right after it, every value whole. */
bool codef_parse_more(const char *line, codef *o);

/* Split `pipe` ("a|b|c") into a heap blob and `o->vals` / `o->nvals`. A
 * value of CODEFS_VAL_MAX bytes or more is left out, not cut: a cut value
 * is one the core does not offer. */
void codef_set_values(codef *o, const char *pipe);

/* Split `pipe` ("MVS Europe/Asia (English)|AES Japan (Japanese)") into
 * `o->labels`, one a value in the values' order. Call after the values. */
void codef_set_labels(codef *o, const char *pipe);

/* What the page shows for value `i`: the core's label, else the value
 * itself. "" for an `i` that is not a value. */
const char *codef_label(const codef *o, int i);

/* Read a cache file of OPTION lines into `out` (cleared first). */
bool codefs_load_file(codefs *out, const char *path);

/* Write `in` as OPTION lines through atomic_open/commit. Tabs and newlines
 * in fields are escaped so a description cannot split the line. */
bool codefs_save_file(const codefs *in, const char *path);

/* Path `$userdata/coreopt-defs/<core>.txt` into `out`. Empty when `core`
 * is not a single safe path component (contains /, \\, .., or starts with .). */
void codefs_cache_path(const char *userdata, const char *core,
                       char *out, size_t n);

/* Drop every cached defs file under `$userdata/coreopt-defs/`: MENU >
 * Language changed, and the OPTION lines' desc were for the old tongue. */
void codefs_cache_clear(const char *userdata);

/* Optional baked-in defs when Diatom and the cache are both empty. Always
 * false for now (no core seeds); kept so the gather path can grow one again. */
bool codefs_seed(codefs *out, const char *core);

/* Whitelist: keys listed under `core=<name>` in the show file. `n_allow` 0
 * means show every definition (absent file, unknown core, or empty section). */
#define CODEFS_ALLOW_MAX 64
int codefs_load_allow(const char *path, const char *core,
                      char allow[][CODEFS_KEY_MAX], int max);

/* Keep only defs the whitelist names, in place. `n_allow` 0 leaves every
 * one; dropped options free their blob. */
void codefs_filter(codefs *io,
                   const char allow[][CODEFS_KEY_MAX], int n_allow);

/* Index of `value` in `o->vals`, or -1. */
int codef_value_index(const codef *o, const char *value);

/* Step `cur` by `dir` (+1 / -1) round the values; returns the new index. */
int codef_value_step(const codef *o, int cur, int dir);

/* Database key "coreopt.<tag>.<option>" into `out`. */
void codef_db_key(const char *tag, const char *option, char *out, size_t n);

#endif

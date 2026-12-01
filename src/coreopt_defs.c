/* SPDX-License-Identifier: GPL-3.0-only */
/* See src/coreopt_defs.h. */
#include "coreopt_defs.h"

#include "atomic.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void codef_clear(codef *o)
{
	if (!o) return;
	free(o->blob);
	free(o->lblob);
	memset(o, 0, sizeof *o);
}

void codefs_clear(codefs *s)
{
	int i;

	if (!s) return;
	for (i = 0; i < s->n; i++) codef_clear(&s->opt[i]);
	s->n = 0;
}

static const char *field(const char *line, const char *name)
{
	char key[48];
	const char *p;

	snprintf(key, sizeof key, "%s=", name);
	/* Diatom's first field sits right after OPTION\t */
	if (!strncmp(line, "OPTION\t", 7) && !strncmp(line + 7, key, strlen(key)))
		return line + 7 + strlen(key);
	snprintf(key, sizeof key, "\t%s=", name);
	p = strstr(line, key);
	return p ? p + strlen(key) : NULL;
}

/* One OPTION field into `out`. Cache files escape \, tab, newline and return
 * as \\ \t \n \r (same idea as savedlib); live Diatom lines have none of
 * those, so a bare backslash that is not one of those four stays as itself. */
static void copy_field(char *out, size_t n, const char *line, const char *name)
{
	const char *p = field(line, name);
	size_t i = 0;

	out[0] = '\0';
	if (!p || n == 0) return;
	while (*p && *p != '\t' && *p != '\r' && *p != '\n' && i + 1 < n) {
		char c = *p++;

		if (c == '\\' && *p) {
			char e = *p++;

			c = e == '\\' ? '\\' : e == 't' ? '\t' : e == 'n' ? '\n' :
			    e == 'r' ? '\r' : 0;
			if (!c) {
				if (i + 2 >= n) break;
				out[i++] = '\\';
				c = e;
			}
		}
		out[i++] = c;
	}
	out[i] = '\0';
}

/* Write one field so a tab or newline in a description cannot split the line. */
static void put_field(FILE *f, const char *s)
{
	if (!s) return;
	for (; *s; s++) {
		switch (*s) {
		case '\\': fputs("\\\\", f); break;
		case '\t': fputs("\\t", f); break;
		case '\n': fputs("\\n", f); break;
		case '\r': fputs("\\r", f); break;
		default:   fputc(*s, f); break;
		}
	}
}

/* `pipe`'s fields, split in *buf (its copy on the heap, NULL for none; free
 * it): at most `max` into `out`, an empty one kept as "". The count. */
static int split(char **buf, const char *pipe, const char **out, int max)
{
	char *p;
	int k = 0;

	*buf = NULL;
	if (!pipe || !pipe[0] || !(*buf = strdup(pipe))) return 0;
	p = *buf;
	while (k < max) {
		char *bar = strchr(p, '|');

		out[k++] = p;
		if (!bar) break;
		*bar = '\0';
		p = bar + 1;
	}
	return k;
}

/* `o`'s values and labels made again from `v` and `l` (`n` of each, a label
 * NULL or "" for none), each in one heap string; `src` as given */
static void rebuild(codef *o, const char *const *v, const char *const *l,
                    const unsigned char *src, int n)
{
	size_t need = 0, lneed = 0;
	char *blob = NULL, *lblob = NULL, *d, *ld;
	bool any = false;
	int k;

	for (k = 0; k < n; k++) {
		need += strlen(v[k]) + 1;
		lneed += (l[k] ? strlen(l[k]) : 0) + 1;
		any = any || (l[k] && l[k][0]);
	}
	/* No labels, no label blob: each value is its own */
	if (n > 0 && !(blob = malloc(need))) n = 0;
	if (n > 0 && any && !(lblob = malloc(lneed))) {
		free(blob);
		blob = NULL;
		n = 0;
	}
	d = blob;
	ld = lblob;
	for (k = 0; k < n; k++) {
		size_t a = strlen(v[k]) + 1, b = (l[k] ? strlen(l[k]) : 0) + 1;

		memcpy(d, v[k], a);
		o->vals[k] = d;
		o->labels[k] = NULL;
		if (lblob) {
			memcpy(ld, l[k] ? l[k] : "", b);
			if (ld[0]) o->labels[k] = ld;
			ld += b;
		}
		o->src[k] = src[k];
		d += a;
	}
	for (; k < CODEFS_VALUES_MAX; k++) {
		o->vals[k] = o->labels[k] = NULL;
		o->src[k] = 0;
	}
	free(o->blob);
	free(o->lblob);
	o->blob = blob;
	o->lblob = lblob;
	o->nvals = n;
}

/* A label kept, or NULL: one as long as a value cannot be shows the value */
static const char *keep_label(const char *l)
{
	return l && l[0] && strlen(l) < CODEFS_VAL_MAX ? l : NULL;
}

/* `vpipe`'s values (and `lpipe`'s labels, by place) after the first `base`
 * of `o`'s, leaving out a value that is empty or too long to keep whole */
static void put_values(codef *o, int base, const char *vpipe, const char *lpipe)
{
	char *vb, *lb;
	const char *fv[CODEFS_VALUES_MAX], *fl[CODEFS_VALUES_MAX];
	const char *v[CODEFS_VALUES_MAX], *l[CODEFS_VALUES_MAX];
	unsigned char src[CODEFS_VALUES_MAX];
	int nv, nl, k, n;

	nv = split(&vb, vpipe, fv, CODEFS_VALUES_MAX);
	nl = split(&lb, lpipe, fl, CODEFS_VALUES_MAX);
	for (n = 0; n < base && n < o->nvals; n++) {
		v[n] = o->vals[n];
		l[n] = o->labels[n];
		src[n] = o->src[n];
	}
	for (k = 0; k < nv && n < CODEFS_VALUES_MAX; k++) {
		if (!fv[k][0] || strlen(fv[k]) >= CODEFS_VAL_MAX) continue;
		v[n] = fv[k];
		l[n] = k < nl ? keep_label(fl[k]) : NULL;
		src[n] = (unsigned char)k;
		n++;
	}
	rebuild(o, v, l, src, n);
	free(vb);
	free(lb);
}

void codef_set_values(codef *o, const char *pipe)
{
	if (!o) return;
	put_values(o, 0, pipe, NULL);
}

void codef_set_labels(codef *o, const char *pipe)
{
	char *lb;
	const char *fl[CODEFS_VALUES_MAX], *l[CODEFS_VALUES_MAX];
	int nl, k;

	if (!o || o->nvals <= 0) return;
	/* As the values, but an empty field keeps its place: the labels go
	 * with the values by position, and an empty one is the value's */
	nl = split(&lb, pipe, fl, CODEFS_VALUES_MAX);
	for (k = 0; k < o->nvals; k++) l[k] = o->src[k] < nl ? keep_label(fl[o->src[k]]) : NULL;
	rebuild(o, o->vals, l, o->src, o->nvals);
	free(lb);
}

const char *codef_label(const codef *o, int i)
{
	if (!o || i < 0 || i >= o->nvals || !o->vals[i]) return "";
	return o->labels[i] ? o->labels[i] : o->vals[i];
}

bool codef_parse_line(const char *line, codef *o)
{
	char vals[CODEFS_PIPE_MAX], labels[CODEFS_LABELS_MAX];

	if (!line || !o) return false;
	if (strncmp(line, "OPTION\t", 7) != 0) return false;
	memset(o, 0, sizeof *o);
	copy_field(o->key, sizeof o->key, line, "key");
	if (!o->key[0]) return false;
	copy_field(o->value, sizeof o->value, line, "value");
	copy_field(o->deflt, sizeof o->deflt, line, "default");
	copy_field(o->desc, sizeof o->desc, line, "desc");
	copy_field(vals, sizeof vals, line, "values");
	codef_set_values(o, vals);
	copy_field(labels, sizeof labels, line, "labels");
	codef_set_labels(o, labels);
	copy_field(vals, sizeof vals, line, "more");
	o->more = atoi(vals);
	if (o->more < 0) o->more = 0;
	return true;
}

bool codef_parse_more(const char *line, codef *o)
{
	char key[CODEFS_KEY_MAX], vals[CODEFS_PIPE_MAX], labels[CODEFS_LABELS_MAX];

	if (!line || !o || strncmp(line, "OPTMORE\t", 8) != 0) return false;
	copy_field(key, sizeof key, line, "key");
	if (!key[0] || strcmp(key, o->key)) return false;
	copy_field(vals, sizeof vals, line, "values");
	copy_field(labels, sizeof labels, line, "labels");
	put_values(o, o->nvals, vals, labels);
	if (o->more > 0) o->more--;
	return true;
}

bool codefs_load_file(codefs *out, const char *path)
{
	FILE *f;
	char line[1024];

	if (!out) return false;
	codefs_clear(out);
	if (!path || !path[0]) return false;
	f = fopen(path, "r");
	if (!f) return false;
	while (fgets(line, sizeof line, f)) {
		codef o;

		line[strcspn(line, "\r\n")] = '\0';
		if (out->n > 0 && codef_parse_more(line, &out->opt[out->n - 1])) continue;
		if (!codef_parse_line(line, &o)) continue;
		if (out->n >= CODEFS_MAX) {
			codef_clear(&o);
			break;
		}
		out->opt[out->n++] = o;
	}
	fclose(f);
	return out->n > 0;
}

/* What put_field writes for `s`, in characters */
static size_t esc_len(const char *s)
{
	size_t n = 0;

	for (; s && *s; s++) n += strchr("\\\t\n\r", *s) ? 2 : 1;
	return n;
}

/* Where the values from `from` that fit `room` characters as "\tvalues=..."
 * (and "\tlabels=..." when `lab`) end */
static int chunk_end(const codef *o, int from, size_t room, bool lab)
{
	size_t used = 8 + (lab ? 8 : 0);
	int k;

	for (k = from; k < o->nvals; k++) {
		size_t need = esc_len(o->vals[k]) + (k > from) +
		              (lab ? esc_len(o->labels[k]) + (k > from) : 0);

		if (used + need > room) break;
		used += need;
	}
	return k;
}

static void put_run(FILE *f, const codef *o, int from, int to, bool labels)
{
	int k;

	fputs(labels ? "\tlabels=" : "\tvalues=", f);
	for (k = from; k < to; k++) {
		if (k > from) fputc('|', f);
		put_field(f, labels ? (o->labels[k] ? o->labels[k] : "") : o->vals[k]);
	}
}

/* A cache line is read in 1024 bytes (codefs_load_file); a list longer than
 * that goes on in OPTMORE lines, as Diatom sends one */
#define SAVE_LINE 1000

bool codefs_save_file(const codefs *in, const char *path)
{
	FILE *f;
	int i, k;

	if (!in || !path || !path[0]) return false;
	f = atomic_open(path, 0644);
	if (!f) return false;
	for (i = 0; i < in->n; i++) {
		const codef *o = &in->opt[i];
		size_t head, room;
		bool lab;
		int end, at, more = 0;

		for (k = 0; k < o->nvals; k++)
			if (o->labels[k]) break;
		lab = k < o->nvals;
		head = strlen("OPTION\tkey=\tvalue=\tdefault=\tdesc=\tmore=128") + esc_len(o->key) +
		       esc_len(o->value) + esc_len(o->deflt) + esc_len(o->desc);
		room = head < SAVE_LINE ? SAVE_LINE - head : 0;
		end = chunk_end(o, 0, room, lab);
		for (at = end; at < o->nvals; more++) {
			int e = chunk_end(o, at, SAVE_LINE - strlen("OPTMORE\tkey=") - esc_len(o->key), lab);

			if (e == at) break;
			at = e;
		}

		fputs("OPTION\tkey=", f);
		put_field(f, o->key);
		fputs("\tvalue=", f);
		put_field(f, o->value);
		fputs("\tdefault=", f);
		put_field(f, o->deflt);
		put_run(f, o, 0, end, false);
		fputs("\tdesc=", f);
		put_field(f, o->desc);
		if (more) fprintf(f, "\tmore=%d", more);
		if (lab && end > 0) put_run(f, o, 0, end, true);
		fputc('\n', f);
		for (at = end; at < o->nvals; at = end) {
			end = chunk_end(o, at, SAVE_LINE - strlen("OPTMORE\tkey=") - esc_len(o->key), lab);
			if (end == at) break;
			fputs("OPTMORE\tkey=", f);
			put_field(f, o->key);
			put_run(f, o, at, end, false);
			if (lab) put_run(f, o, at, end, true);
			fputc('\n', f);
		}
	}
	if (ferror(f)) {
		atomic_abort(f, path);
		return false;
	}
	return atomic_commit(f, path);
}

void codefs_cache_path(const char *userdata, const char *core,
                       char *out, size_t n)
{
	if (!out || n == 0) return;
	out[0] = '\0';
	if (!userdata || !core || !core[0]) return;
	/* One path component under coreopt-defs/ only. A "run:" core or a
	 * comma list from systems.cfg can carry / or ..; leave out empty so
	 * save/load skip the cache rather than write outside that dir. */
	if (strchr(core, '/') || strchr(core, '\\') ||
	    strstr(core, "..") || core[0] == '.')
		return;
	snprintf(out, n, "%s/coreopt-defs/%s.txt", userdata, core);
}

void codefs_cache_clear(const char *userdata)
{
	char dir[512], path[512];
	DIR *d;
	struct dirent *e;

	if (!userdata || !userdata[0]) return;
	snprintf(dir, sizeof dir, "%s/coreopt-defs", userdata);
	d = opendir(dir);
	if (!d) return;
	while ((e = readdir(d))) {
		size_t n = strlen(e->d_name);

		if (n < 5 || strcmp(e->d_name + n - 4, ".txt") != 0) continue;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		unlink(path);
	}
	closedir(d);
}

bool codefs_seed(codefs *out, const char *core)
{
	/* No baked-in defs: Core Settings uses Diatom's OPTIONS or the
	 * userdata cache only. A blueMSX seed lived here so MSX mapper /
	 * machine type were editable from the shelf before a first launch;
	 * removed to check whether that path matters in practice. */
	(void)core;
	codefs_clear(out);
	return false;
}

int codefs_load_allow(const char *path, const char *core,
                      char allow[][CODEFS_KEY_MAX], int max)
{
	FILE *f;
	char line[256];
	char cur[64];
	int n = 0;
	bool ours = false, saw = false;

	if (!allow || max <= 0 || !core || !core[0]) return 0;
	if (!path || !path[0]) return 0;
	f = fopen(path, "r");
	if (!f) return 0;
	cur[0] = '\0';
	while (fgets(line, sizeof line, f)) {
		char *p = line;

		line[strcspn(line, "\r\n")] = '\0';
		while (*p == ' ' || *p == '\t') p++;
		if (!*p || *p == '#') continue;
		if (!strncmp(p, "core=", 5)) {
			snprintf(cur, sizeof cur, "%s", p + 5);
			ours = strcmp(cur, core) == 0;
			if (ours) saw = true;
			continue;
		}
		if (!ours || strncmp(p, "key=", 4) != 0) continue;
		if (n >= max) break;
		snprintf(allow[n], CODEFS_KEY_MAX, "%s", p + 4);
		if (allow[n][0]) n++;
	}
	fclose(f);
	(void)saw;
	return n;
}

void codefs_filter(codefs *io,
                   const char allow[][CODEFS_KEY_MAX], int n_allow)
{
	int i, k, w = 0;

	if (!io || n_allow <= 0) return;
	for (i = 0; i < io->n; i++) {
		bool ok = false;

		for (k = 0; k < n_allow; k++)
			if (!strcmp(io->opt[i].key, allow[k])) { ok = true; break; }
		if (!ok) {
			codef_clear(&io->opt[i]);
			continue;
		}
		if (w != i) {
			io->opt[w] = io->opt[i];
			memset(&io->opt[i], 0, sizeof io->opt[i]);
		}
		w++;
	}
	io->n = w;
}

int codef_value_index(const codef *o, const char *value)
{
	int i;

	if (!o || !value) return -1;
	for (i = 0; i < o->nvals; i++)
		if (o->vals[i] && !strcmp(o->vals[i], value)) return i;
	return -1;
}

int codef_value_step(const codef *o, int cur, int dir)
{
	int n;

	if (!o || o->nvals <= 0) return 0;
	n = o->nvals;
	if (cur < 0 || cur >= n) cur = 0;
	return (cur + (dir < 0 ? -1 : 1) + n) % n;
}

void codef_db_key(const char *tag, const char *option, char *out, size_t n)
{
	if (!out || n == 0) return;
	out[0] = '\0';
	if (!tag || !option) return;
	snprintf(out, n, "coreopt.%s.%s", tag, option);
}

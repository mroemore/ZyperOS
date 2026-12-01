/* SPDX-License-Identifier: GPL-3.0-only */
/* The update channel's pick from GitHub's list of releases (docs/updates.md,
 * "Channels"). The Test channel needs the newest release candidate, which
 * releases/latest never is: GitHub makes no pre-release the latest. Its
 * release list (api.github.com/repos/<repo>/releases) says each release's
 * tag, whether it is a draft or a pre-release, and its files; that is all
 * this reads, so a few hundred lines of JSON parser would be too many. What
 * it picks is only an address: the list found there is checked as every
 * list is (signature, device, kind, version, min-system).
 *
 * A release candidate is a published pre-release tagged v<a.b.c>-rc.<n>
 * with this device's list among its files. Not a draft, a test card
 * (test/v...), a kit (-kit.N), a cores release, or a candidate published
 * without System Update's files (the ones put up by hand before
 * tools/release.sh --rc). */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "update.h"

typedef struct {
	const char *p, *end;
	int depth;
} js;

#define JS_DEPTH 32

static void ws(js *j)
{
	while (j->p < j->end && (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t')) j->p++;
}

/* A string, its text into out (n bytes); a string longer than out leaves
 * out empty, so a cut tag or name never matches anything */
static bool str(js *j, char *out, size_t n)
{
	size_t k = 0;
	bool cut = false;

	if (j->p >= j->end || *j->p != '"') return false;
	j->p++;
	while (j->p < j->end && *j->p != '"') {
		char c = *j->p++;
		if ((unsigned char)c < 0x20) return false;
		if (c == '\\') {
			if (j->p >= j->end) return false;
			c = *j->p++;
			if (c == 'u') {
				/* Not in a tag or a file name this looks for: a
				 * character none of them has */
				if (j->end - j->p < 4) return false;
				j->p += 4;
				c = '\x7f';
			} else if (c == 'n') c = '\n';
			else if (c == 't') c = '\t';
			else if (c == 'r') c = '\r';
			else if (c == 'b') c = '\b';
			else if (c == 'f') c = '\f';
			else if (c != '"' && c != '\\' && c != '/') return false;
		}
		if (!out) continue;
		if (k + 1 < n) out[k++] = c;
		else cut = true;
	}
	if (j->p >= j->end) return false;
	j->p++;
	if (out && n) out[cut ? 0 : k] = 0;
	return true;
}

static bool lit(js *j, const char *word)
{
	size_t n = strlen(word);
	if ((size_t)(j->end - j->p) < n || strncmp(j->p, word, n)) return false;
	j->p += n;
	return true;
}

/* true or false; anything else (null) is false and read past */
static bool boolean(js *j, bool *out);
static bool skip(js *j);

static bool boolean(js *j, bool *out)
{
	*out = false;
	if (lit(j, "true")) { *out = true; return true; }
	if (lit(j, "false")) return true;
	return skip(j);
}

/* Any value, read past */
static bool skip(js *j)
{
	ws(j);
	if (j->p >= j->end) return false;
	if (*j->p == '"') return str(j, NULL, 0);
	if (*j->p == '{' || *j->p == '[') {
		char close = *j->p == '{' ? '}' : ']';
		bool obj = *j->p == '{', first = true;

		if (++j->depth > JS_DEPTH) return false;
		j->p++;
		for (;;) {
			ws(j);
			if (j->p < j->end && *j->p == close) { j->p++; break; }
			if (!first) {
				if (j->p >= j->end || *j->p != ',') return false;
				j->p++;
				ws(j);
			}
			first = false;
			if (obj) {
				if (!str(j, NULL, 0)) return false;
				ws(j);
				if (j->p >= j->end || *j->p != ':') return false;
				j->p++;
			}
			if (!skip(j)) return false;
		}
		j->depth--;
		return true;
	}
	if (lit(j, "true") || lit(j, "false") || lit(j, "null")) return true;
	if (*j->p == '-' || (*j->p >= '0' && *j->p <= '9')) {
		while (j->p < j->end && strchr("+-.eE0123456789", *j->p)) j->p++;
		return true;
	}
	return false;
}

/* An object's members, one call of `member` each with the key; `member`
 * reads the value (or skips it). False on JSON this cannot read. */
typedef bool (*member_fn)(js *j, const char *key, void *u);

static bool object(js *j, member_fn member, void *u)
{
	bool first = true;

	ws(j);
	if (j->p >= j->end || *j->p != '{') return skip(j);
	if (++j->depth > JS_DEPTH) return false;
	j->p++;
	for (;;) {
		char key[32];

		ws(j);
		if (j->p < j->end && *j->p == '}') { j->p++; break; }
		if (!first) {
			if (j->p >= j->end || *j->p != ',') return false;
			j->p++;
			ws(j);
		}
		first = false;
		if (!str(j, key, sizeof key)) return false;
		ws(j);
		if (j->p >= j->end || *j->p != ':') return false;
		j->p++;
		ws(j);
		if (j->p >= j->end || !member(j, key, u)) return false;
	}
	j->depth--;
	return true;
}

typedef bool (*item_fn)(js *j, void *u);

static bool array(js *j, item_fn item, void *u)
{
	bool first = true;

	ws(j);
	if (j->p >= j->end || *j->p != '[') return skip(j);
	if (++j->depth > JS_DEPTH) return false;
	j->p++;
	for (;;) {
		ws(j);
		if (j->p < j->end && *j->p == ']') { j->p++; break; }
		if (!first) {
			if (j->p >= j->end || *j->p != ',') return false;
			j->p++;
		}
		first = false;
		if (!item(j, u)) return false;
	}
	j->depth--;
	return true;
}

/* ---- one release ---------------------------------------------------------- */

typedef struct {
	const char *asset;
	char tag[64];
	bool draft, pre, has;
} release;

static bool asset_member(js *j, const char *key, void *u)
{
	release *r = u;
	char name[160];

	if (strcmp(key, "name")) return skip(j);
	if (*j->p != '"') return skip(j);
	if (!str(j, name, sizeof name)) return false;
	if (!strcmp(name, r->asset)) r->has = true;
	return true;
}

static bool asset_item(js *j, void *u) { return object(j, asset_member, u); }

static bool release_member(js *j, const char *key, void *u)
{
	release *r = u;

	if (!strcmp(key, "tag_name")) {
		if (*j->p != '"') return skip(j);
		return str(j, r->tag, sizeof r->tag);
	}
	if (!strcmp(key, "draft")) return boolean(j, &r->draft);
	if (!strcmp(key, "prerelease")) return boolean(j, &r->pre);
	if (!strcmp(key, "assets")) return array(j, asset_item, u);
	return skip(j);
}

/* Digits, at least one; the end of them */
static const char *digits(const char *s)
{
	const char *e = s;
	while (*e >= '0' && *e <= '9') e++;
	return e > s ? e : NULL;
}

/* v<a.b.c>: 1 a stable release's tag; v<a.b.c>-rc.<n>: 2 a release
 * candidate's; anything else 0 (test/v..., v1.0.7-kit.1, cores-...) */
int up_tag_kind(const char *tag)
{
	const char *s = tag;
	int i;

	if (*s++ != 'v') return 0;
	for (i = 0; i < 3; i++) {
		if (!(s = digits(s))) return 0;
		if (i < 2 && *s++ != '.') return 0;
	}
	if (!*s) return 1;
	if (strncmp(s, "-rc.", 4)) return 0;
	s = digits(s + 4);
	return s && !*s ? 2 : 0;
}

typedef struct {
	const char *asset;
	up_pick *out;
} pick_ctx;

static bool release_item(js *j, void *u)
{
	pick_ctx *c = u;
	release r;
	int kind;

	memset(&r, 0, sizeof r);
	r.asset = c->asset;
	if (!object(j, release_member, &r)) return false;
	c->out->releases++;
	kind = up_tag_kind(r.tag);
	/* A draft (GitHub shows one only to its writers), a release without
	 * this device's list, and a tag whose kind and pre-release flag
	 * disagree are passed by */
	if (!kind || r.draft || !r.has || (kind == 2) != r.pre) return true;
	if (kind == 2) {
		if (!c->out->rc[0] || up_version_cmp(r.tag + 1, c->out->rc + 1) > 0)
			snprintf(c->out->rc, sizeof c->out->rc, "%s", r.tag);
	} else if (!c->out->stable[0] || up_version_cmp(r.tag + 1, c->out->stable + 1) > 0) {
		snprintf(c->out->stable, sizeof c->out->stable, "%s", r.tag);
	}
	return true;
}

bool up_releases_pick(const char *json, size_t len, const char *asset, up_pick *out, char *err, size_t errn)
{
	js j = { json, json + len, 0 };
	pick_ctx c = { asset, out };

	memset(out, 0, sizeof *out);
	ws(&j);
	if (j.p >= j.end || *j.p != '[') {
		snprintf(err, errn, "the release list is not a list");
		return false;
	}
	if (!array(&j, release_item, &c)) {
		snprintf(err, errn, "the release list cannot be read (at byte %ld)", (long)(j.p - json));
		memset(out, 0, sizeof *out);
		return false;
	}
	return true;
}

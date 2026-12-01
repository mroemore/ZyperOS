/* SPDX-License-Identifier: GPL-3.0-only */
/* Where the card's boot partition is mounted, from /proc/mounts' text: for
 * the two writers of it, the launcher's boot theme (plat_boot_theme, src/
 * device/pixel2.c) and System Update (update/slots.c, up_boot_open).
 *
 * Both write at ten seconds into a start (src/shelf_draw.c: the boot theme
 * and zyperos-update confirm). On my R36S (test.6, 2026-11-29) confirm found
 * the launcher's mount of the partition in /proc/mounts, took it as the
 * Brick's /boot, wrote there and made it read-only at its close: the
 * launcher's umount was "Device or resource busy" while confirm worked in
 * it, the mount stayed, read-only, and every later boot theme write that
 * start failed. So a writer reuses another's mount only when it is
 * read-only (the Brick's /boot, mounted for good), and mounts its own
 * otherwise; and the launcher lets go of its own if it is still there.
 * And the two take turns besides (src/bootlock.h, /run/zyperos-boot.lock,
 * which plastron's crashlog takes too): this rule is what still holds when
 * a writer gives up waiting for the lock. The Brick's own boot theme
 * (src/device/brick.c) makes /boot writable and read-only again only when it
 * found it read-only, as confirm does.
 *
 * Pure, header only: make check-boottheme holds it. */
#ifndef ZYPEROS_BOOTMOUNT_H
#define ZYPEROS_BOOTMOUNT_H

#include <stddef.h>
#include <string.h>

/* The first mount in mounts (/proc/mounts' lines: device, point, type,
 * options, ...) of dev at dir: either NULL for any. True when one is; its
 * point into out (n bytes, ended; out may be NULL), and *ro (when not NULL)
 * 1 when its options say "ro". */
static inline int bootmount_find(const char *mounts, const char *dev, const char *dir,
                                 char *out, size_t n, int *ro)
{
	for (const char *l = mounts; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
		const char *f[4];
		size_t len[4];
		const char *p = l;
		int k;

		for (k = 0; k < 4; k++) {
			while (*p == ' ') p++;
			if (!*p || *p == '\n') break;
			f[k] = p;
			while (*p && *p != ' ' && *p != '\n') p++;
			len[k] = (size_t)(p - f[k]);
		}
		if (k < 4) continue;
		if (dev && (strlen(dev) != len[0] || strncmp(f[0], dev, len[0]))) continue;
		if (dir && (strlen(dir) != len[1] || strncmp(f[1], dir, len[1]))) continue;
		if (out && n) {
			size_t c = len[1] < n - 1 ? len[1] : n - 1;

			memcpy(out, f[1], c);
			out[c] = '\0';
		}
		if (ro) {
			const char *o = f[3], *end = f[3] + len[3];

			*ro = 0;
			while (o < end) {
				const char *comma = memchr(o, ',', (size_t)(end - o));
				size_t w = comma ? (size_t)(comma - o) : (size_t)(end - o);

				if (w == 2 && !strncmp(o, "ro", 2)) *ro = 1;
				o += w + 1;
			}
		}
		return 1;
	}
	return 0;
}

#endif

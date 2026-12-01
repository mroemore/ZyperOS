/* SPDX-License-Identifier: GPL-3.0-only */
/* One writer of the card's boot partition at a time, across processes: an
 * flock(2) on BOOTLOCK_PATH, held from the partition made writable to its
 * let-go.
 *
 * On the TrimUI Brick (and the Smart Pro, on the Brick's system) the boot
 * partition is mounted read-only at /boot for good (plastron's init.d/brick),
 * and a writer remounts it read-write, writes, and remounts it read-only. Two
 * at once break each other: the launcher's boot theme (plat_boot_theme,
 * src/device/brick.c) and zyperos-update confirm (update/slots.c,
 * up_boot_open) both write at ten seconds into a start (src/shelf_draw.c),
 * and the first to finish made /boot read-only under the other's write. The
 * Pixel 2's and the R36S's boot theme (src/device/pixel2.c) take it too, and
 * plastron's crashlog with busybox's flock on the same file. A writer that
 * gives up waiting still never makes another's mount read-only
 * (src/bootmount.h: only a mount found read-only is reused).
 *
 * The lock file is in /run (tmpfs, one start's), made on first use, never
 * removed: removing it would let a second writer lock another file.
 *
 * Header only: no file but its own, so update/ and the launcher share it. */
#ifndef ZYPEROS_BOOTLOCK_H
#define ZYPEROS_BOOTLOCK_H

#include <errno.h>
#ifdef __linux__
#include <fcntl.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#endif

#define BOOTLOCK_PATH "/run/zyperos-boot.lock"
/* How long a writer waits for the other: a bootstate.txt or a theme.txt and
 * a sync take well under a second; a slot's files are written by confirm's
 * caller only after a start, with nobody else waiting */
#define BOOTLOCK_WAIT_MS 3000

/* The lock, waited for up to wait_ms: its descriptor (>= 0) for
 * bootlock_drop, or -1 when it could not be had (errno EWOULDBLOCK after the
 * wait, or the file's own error). Not on a computer: always -1, ENOSYS. */
static inline int bootlock_take(unsigned wait_ms)
{
#ifdef __linux__
	int fd = open(BOOTLOCK_PATH, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	unsigned waited = 0;

	if (fd < 0) return -1;
	for (;;) {
		struct timespec step = { 0, 20 * 1000000L };

		if (!flock(fd, LOCK_EX | LOCK_NB)) return fd;
		if (errno != EWOULDBLOCK && errno != EINTR) break;
		if (waited >= wait_ms) {
			errno = EWOULDBLOCK;
			break;
		}
		nanosleep(&step, NULL);
		waited += 20;
	}
	{
		int e = errno;

		close(fd);
		errno = e;
	}
	return -1;
#else
	(void)wait_ms;
	errno = ENOSYS;
	return -1;
#endif
}

/* Let go of a lock bootlock_take gave (nothing for -1) */
static inline void bootlock_drop(int fd)
{
#ifdef __linux__
	if (fd < 0) return;
	flock(fd, LOCK_UN);
	close(fd);
#else
	(void)fd;
#endif
}

#endif

/* rootswitch: the initramfs's whole program: the TrimUI Brick's /rdinit, and
 * the RG35XX SP's, built from this file by package/rg35xxsp-rootswitch.
 *
 * The boot script (board/<board>/boot-slot.cmd) loads the slot's
 * initramfs.cpio.gz and runs /rdinit; this is that /rdinit. It mounts the root
 * partition the boot script names for the slot it boots
 * (zyperos.root=/dev/mmcblk0p2 or p4), or, on a line without it, the card's
 * partition named plastron-root, squashfs, read-only, and hands over to its
 * /sbin/init, which runs plastron's system from there. No shell and no
 * BusyBox: built static, packed by the board's post-image.sh.
 *
 * A new root comes the same way: put on the games partition as
 * .dev/root-update.squashfs, with a file named root-update on the boot
 * partition for the boot script to see, which then adds rootupdate=1 to the
 * kernel's command line, when slot a boots. This writes it over the root
 * partition first, checks it, and removes both. A write cut short leaves
 * both, to start over at the next boot.
 *
 * Two things belong to the Brick's card and not to every card, and the SP's
 * build leaves them out (ROOTSWITCH_NAMED_PARTS and ROOTSWITCH_ROOT_UPDATE
 * below): the names its partitions carry (GPT; an MBR card has none, and the
 * SP's is MBR), and the games partition a root update is put on (the SP's has
 * none until its first boot's datapart makes one, and its updates are the
 * slots themselves). The mount and the hand-over are one implementation, so
 * they cannot drift between the two boards, which is why this is one file
 * with two builds and not two files.
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cmdline.h"

/* A partition found by the name its table gives it: a GPT's (the Brick's). An
 * MBR card has no such name (the RG35XX SP's), and its boot script always
 * names the root on the kernel's line, so the SP's build has no lookup. */
#ifndef ROOTSWITCH_NAMED_PARTS
#define ROOTSWITCH_NAMED_PARTS 1
#endif

/* The developer's new root in the games partition, the Brick's card: its boot
 * partition is found by name too, and written back to. */
#ifndef ROOTSWITCH_ROOT_UPDATE
#define ROOTSWITCH_ROOT_UPDATE 1
#endif
#if ROOTSWITCH_ROOT_UPDATE && !ROOTSWITCH_NAMED_PARTS
#error ROOTSWITCH_ROOT_UPDATE looks the games and boot partitions up by name: it needs ROOTSWITCH_NAMED_PARTS
#endif

#if ROOTSWITCH_NAMED_PARTS
#include <dirent.h>
#endif
#if ROOTSWITCH_ROOT_UPDATE
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif

#if ROOTSWITCH_NAMED_PARTS
#define ROOT_LABEL "plastron-root"
#endif
#if ROOTSWITCH_ROOT_UPDATE
#define GAMES_LABEL "zyperos"
#define BOOT_LABEL "boot"
#define UPDATE "/games/.dev/root-update.squashfs"
#define MARKER "/boot/root-update"
#define CHUNK (1024 * 1024)
#endif

static void say(const char *message)
{
	int fd = open("/dev/kmsg", O_WRONLY);

	if (fd >= 0) {
		dprintf(fd, "rootswitch: %s\n", message);
		close(fd);
	}
}

#if ROOTSWITCH_NAMED_PARTS
/* The partition's device name, from its uevent's PARTNAME (GPT names) */
static int find_partition(const char *label, char *device, size_t size)
{
	DIR *dir = opendir("/sys/class/block");
	struct dirent *entry;
	int found = 0;

	if (!dir)
		return 0;
	while (!found && (entry = readdir(dir))) {
		char path[300], line[128];
		FILE *uevent;

		snprintf(path, sizeof path, "/sys/class/block/%s/uevent", entry->d_name);
		uevent = fopen(path, "r");
		if (!uevent)
			continue;
		while (fgets(line, sizeof line, uevent)) {
			if (strncmp(line, "PARTNAME=", 9) == 0 &&
			    strncmp(line + 9, label, strlen(label)) == 0 &&
			    strcmp(line + 9 + strlen(label), "\n") == 0) {
				snprintf(device, size, "/dev/%s", entry->d_name);
				found = 1;
				break;
			}
		}
		fclose(uevent);
	}
	closedir(dir);
	return found;
}
#endif

#if ROOTSWITCH_ROOT_UPDATE
static unsigned char file_chunk[CHUNK], card_chunk[CHUNK];

/* Writes the update over the root partition and reads it back from the card.
 * 0 when the root partition now holds it */
static int write_root(int update, off_t length, const char *device)
{
	off_t done;
	int root = open(device, O_RDWR);

	if (root < 0)
		return -1;
	for (done = 0; done < length; done += CHUNK) {
		size_t n = length - done < CHUNK ? length - done : CHUNK;

		if (pread(update, file_chunk, n, done) != (ssize_t)n ||
		    pwrite(root, file_chunk, n, done) != (ssize_t)n)
			goto fail;
	}
	/* What's read back has to come from the card, not the page cache */
	if (fsync(root) != 0 || ioctl(root, BLKFLSBUF, 0) != 0)
		goto fail;
	for (done = 0; done < length; done += CHUNK) {
		size_t n = length - done < CHUNK ? length - done : CHUNK;

		if (pread(update, file_chunk, n, done) != (ssize_t)n ||
		    pread(root, card_chunk, n, done) != (ssize_t)n ||
		    memcmp(file_chunk, card_chunk, n) != 0)
			goto fail;
	}
	close(root);
	return 0;
fail:
	close(root);
	return -1;
}

/* The new root, if one is waiting: checked as a squashfs that fits the root
 * partition, written, read back, then removed with the boot partition's
 * marker */
static void root_update(const char *device)
{
	char games[300], boot[300], path[300], line[64], message[200];
	unsigned char super[48];
	unsigned long long sectors = 0, used = 0;
	struct stat info;
	FILE *size;
	int update, i, ok = 0;

	if (!find_partition(GAMES_LABEL, games, sizeof games) ||
	    !find_partition(BOOT_LABEL, boot, sizeof boot)) {
		say("root update: no games or boot partition");
		return;
	}
	mkdir("/games", 0755);
	mkdir("/boot", 0755);
	if (mount(games, "/games", "exfat", 0, NULL) != 0) {
		say("root update: can't mount the games partition");
		return;
	}
	snprintf(path, sizeof path, "/sys/class/block/%s/size", strrchr(device, '/') + 1);
	size = fopen(path, "r");
	if (size) {
		if (fgets(line, sizeof line, size))
			sectors = strtoull(line, NULL, 10);
		fclose(size);
	}

	update = open(UPDATE, O_RDONLY);
	if (update < 0) {
		say("root update: no " UPDATE);
	} else if (fstat(update, &info) != 0 ||
		   pread(update, super, sizeof super, 0) != sizeof super ||
		   memcmp(super, "hsqs", 4) != 0) {
		say("root update: not a squashfs, left as it is");
	} else {
		/* bytes_used, little-endian at 40 in the superblock */
		for (i = 7; i >= 0; i--)
			used = used << 8 | super[40 + i];
		if (used > (unsigned long long)info.st_size ||
		    (unsigned long long)info.st_size > sectors * 512) {
			say("root update: doesn't fit the root partition, left as it is");
		} else if (write_root(update, info.st_size, device) != 0) {
			say("root update: write failed, trying again next boot");
			close(update);
			umount("/games");
			return;
		} else {
			snprintf(message, sizeof message, "root update: %lld bytes written and checked",
				 (long long)info.st_size);
			say(message);
			ok = 1;
		}
		close(update);
	}
	if (ok)
		unlink(UPDATE);
	umount("/games");

	/* The marker goes either way, done or nothing to do, so the boot script
	 * stops asking */
	if (mount(boot, "/boot", "vfat", 0, NULL) == 0) {
		unlink(MARKER);
		umount("/boot");
	}
	sync();
}
#endif

/* The kernel's command line into line, "" when it can't be read */
static void read_cmdline(char *line, size_t size)
{
	ssize_t n = -1;
	int fd;

	line[0] = 0;
	mkdir("/proc", 0755);
	if (mount("proc", "/proc", "proc", 0, NULL) != 0)
		return;
	fd = open("/proc/cmdline", O_RDONLY);
	if (fd >= 0) {
		n = read(fd, line, size - 1);
		close(fd);
	}
	umount("/proc");
	if (n > 0)
		line[n] = 0;
}

int main(void)
{
	static char cmdline[2048];
	char device[300];
	struct stat info;
	int i, fd, named;

	mkdir("/dev", 0755);
	mkdir("/sys", 0755);
	mkdir("/root", 0755);
	mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
	mount("sysfs", "/sys", "sysfs", 0, NULL);
	fd = open("/dev/console", O_RDWR);
	if (fd >= 0) {
		dup2(fd, 0);
		dup2(fd, 1);
		dup2(fd, 2);
		if (fd > 2)
			close(fd);
	}

	read_cmdline(cmdline, sizeof cmdline);
	named = root_from_cmdline(cmdline, device, sizeof device);
#if !ROOTSWITCH_NAMED_PARTS
	/* No name to look one up by: the line has to say where the root is */
	if (!named) {
		say("the kernel's line names no root (zyperos.root=)");
		for (;;)
			pause();
	}
#endif
	/* The card is probed alongside the rest of the boot: up to 3 s */
	for (i = 0; i < 600; i++) {
#if ROOTSWITCH_NAMED_PARTS
		if (named ? stat(device, &info) == 0 : find_partition(ROOT_LABEL, device, sizeof device))
			break;
#else
		if (stat(device, &info) == 0)
			break;
#endif
		usleep(5000);
	}
	if (i == 600) {
#if ROOTSWITCH_NAMED_PARTS
		say(named ? "no root partition where the boot script says" : "no partition named " ROOT_LABEL);
#else
		say("no root partition where the boot script says");
#endif
		for (;;)
			pause();
	}
#if ROOTSWITCH_ROOT_UPDATE
	if (update_from_cmdline(cmdline))
		root_update(device);
#endif
	umount("/sys");
	/* squashfs, read-only: half the bytes to read, the boot's files packed
	 * together at its front (board/brick/squashfs-sort.txt) */
	if (mount(device, "/root", "squashfs", MS_RDONLY, NULL) != 0) {
		say("can't mount the root partition");
		for (;;)
			pause();
	}

	/* /dev comes along; then the new root takes the place of this one */
	mount("/dev", "/root/dev", NULL, MS_MOVE, NULL);
	if (chdir("/root") != 0 || mount(".", "/", NULL, MS_MOVE, NULL) != 0 ||
	    chroot(".") != 0 || chdir("/") != 0) {
		say("can't switch to the root partition");
		for (;;)
			pause();
	}
	execl("/sbin/init", "init", (char *)NULL);
	say("no /sbin/init on the root partition");
	for (;;)
		pause();
}

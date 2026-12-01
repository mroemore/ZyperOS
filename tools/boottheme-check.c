/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-boottheme: the words the boot screen's theme and language travel
 * in (src/boottheme.h), as boot.scr and the splash read them. */
#include "../src/boottheme.h"
#include "../src/bootmount.h"

#include <stdio.h>
#include <string.h>

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } \
} while (0)

/* Where the boot partition is mounted (src/bootmount.h): test.6's R36S at
 * the ten seconds, the launcher's own mount of it read-write, which
 * zyperos-update confirm must not take as the Brick's /boot; the Brick's
 * read-only /boot, which it must; and the launcher's point found by its
 * name, to let go of when a failed umount left it */
static void mounts(void)
{
	static const char r36s[] =
		"/dev/root / squashfs ro,relatime,errors=continue 0 0\n"
		"devtmpfs /dev devtmpfs rw,relatime,size=482500k,mode=755 0 0\n"
		"/dev/mmcblk0p3 /mnt/SDCARD exfat rw,noatime,fmask=0000,dmask=0000 0 0\n"
		"/dev/mmcblk0p1 /run/zyperos-boot-theme vfat rw,nosuid,nodev,noexec,noatime,fmask=0022 0 0\n";
	static const char brick[] =
		"/dev/mmcblk0p3 /mnt/SDCARD vfat rw,relatime 0 0\n"
		"/dev/mmcblk0p1 /boot vfat ro,relatime,fmask=0022,errors=remount-ro 0 0\n";
	char dir[64] = "x";
	int ro = -1;

	CHECK(bootmount_find(r36s, "/dev/mmcblk0p1", NULL, dir, sizeof dir, &ro) &&
	      !strcmp(dir, "/run/zyperos-boot-theme") && ro == 0,
	      "the launcher's boot theme mount found, read-write: confirm mounts its own beside it");
	CHECK(bootmount_find(brick, "/dev/mmcblk0p1", NULL, dir, sizeof dir, &ro) && !strcmp(dir, "/boot") && ro == 1,
	      "the Brick's /boot found, read-only: confirm makes it writable for its write");
	CHECK(bootmount_find(r36s, NULL, "/run/zyperos-boot-theme", NULL, 0, NULL),
	      "the launcher's point found by its name, a failed umount's left-over");
	CHECK(!bootmount_find(brick, NULL, "/run/zyperos-boot-theme", NULL, 0, NULL) &&
	      !bootmount_find(r36s, "/dev/mmcblk0p", NULL, NULL, 0, NULL) &&
	      !bootmount_find(r36s, NULL, "/run/zyperos-boot", NULL, 0, NULL),
	      "no mount, and a name's start is no name");
	CHECK(bootmount_find(r36s, "/dev/root", NULL, NULL, 0, &ro) && ro == 1 &&
	      bootmount_find("/dev/x /y vfat rw,errors=remount-ro 0 0", NULL, "/y", NULL, 0, &ro) && ro == 0,
	      "ro the option alone, not inside another");
	CHECK(bootmount_find(r36s, "/dev/mmcblk0p1", NULL, dir, 5, NULL) && !strcmp(dir, "/run"), "cut to its room, ended");
	CHECK(!bootmount_find("", NULL, NULL, NULL, 0, NULL) && !bootmount_find("/dev/x /y\n", NULL, NULL, NULL, 0, NULL),
	      "nothing, or a line cut short, is no mount");
}

int main(void)
{
	char line[BOOTTHEME_MAX], file[BOOTTHEME_MAX], said[BOOTTHEME_MAX];

	printf("check-boottheme:\n");
	mounts();
	boottheme_words("auto", 1260, 420, "America/Sao_Paulo", "pt-BR", 74, line, sizeof line, file, sizeof file);
	CHECK(!strcmp(line, "zytheme=auto-1260-420 zyzone=America/Sao_Paulo zylang=pt-BR zybright=74"),
	      "auto with its Night Hours, a zone, a language and a brightness, as the kernel line has them");
	CHECK(!strcmp(file, "zytheme=auto-1260-420\nzyzone=America/Sao_Paulo\nzylang=pt-BR\nzybright=74\n"), "  ...and as theme.txt, a line each");
	boottheme_words("dark", 1260, 420, "Etc/GMT+3", "zh-Hans", -1, line, sizeof line, NULL, 0);
	CHECK(!strcmp(line, "zytheme=dark zyzone=Etc/GMT+3 zylang=zh-Hans zybright=-"),
	      "dark, a zone with a +, Chinese, no brightness kept: -");
	boottheme_words("sepia", 1260, 420, "UTC", NULL, 0, line, sizeof line, NULL, 0);
	CHECK(!strcmp(line, "zytheme=light zyzone=UTC zylang=en zybright=-"),
	      "a word the launcher does not know is light, as it reads it; no language is en; 0 is no light, so none");
	boottheme_words(NULL, 1260, 420, "Bad Zone", "pt BR", 255, line, sizeof line, NULL, 0);
	CHECK(!strcmp(line, "zytheme=light zyzone=- zylang=en zybright=255"), "a zone or a language with a space is - or en: one word on the line");
	boottheme_words("light", 1260, 420, "x\nzytheme=dark", "fr\nzytheme=dark", 17, line, sizeof line, file, sizeof file);
	CHECK(!strcmp(file, "zytheme=light\nzyzone=-\nzylang=en\nzybright=17\n"), "a zone or a language cannot add a line to theme.txt");
	boottheme_words("light", 1260, 420, "America/Argentina/ComodRivadavia", "zh-Hans", 255, line, sizeof line, file, sizeof file);
	CHECK(strlen(line) < sizeof line - 1 && strstr(line, " zybright=255") && strstr(file, "zybright=255\n"),
	      "the longest zone and language still leave room for the brightness");

	boottheme_from_cmdline("root=/dev/mmcblk0p2 ro zyperos.slot=a zyperos.trial=0 zytheme=auto-1260-420 zyzone=America/Sao_Paulo zylang=fr",
	                       said, sizeof said);
	CHECK(!strcmp(said, "zytheme=auto-1260-420 zyzone=America/Sao_Paulo zylang=fr"), "the words back from a boot.scr from before the brightness");
	boottheme_words("auto", 1260, 420, "America/Sao_Paulo", "fr", 74, line, sizeof line, NULL, 0);
	CHECK(boottheme_same(line, said), "  ...the brightness is not a difference it could carry: nothing to write");
	boottheme_words("auto", 1260, 420, "America/Sao_Paulo", "es", 74, line, sizeof line, NULL, 0);
	CHECK(!boottheme_same(line, said), "  ...another language is a write");

	boottheme_from_cmdline("root=/dev/mmcblk0p2 zytheme=auto-1260-420 zyzone=UTC zylang=fr zybright=74 quiet", said, sizeof said);
	CHECK(!strcmp(said, "zytheme=auto-1260-420 zyzone=UTC zylang=fr zybright=74"), "the four words back from this boot.scr's line");
	boottheme_words("auto", 1260, 420, "UTC", "fr", 74, line, sizeof line, NULL, 0);
	CHECK(boottheme_same(line, said), "  ...the same brightness: nothing to write");
	boottheme_words("auto", 1260, 420, "UTC", "fr", 36, line, sizeof line, NULL, 0);
	CHECK(!boottheme_same(line, said), "  ...another brightness is a write");
	boottheme_from_cmdline("root=/dev/mmcblk0p2 zytheme=auto-1260-420 zyzone=UTC zylang=fr zybright=-", said, sizeof said);
	CHECK(!boottheme_same(line, said), "  ...and none kept yet (-) is a write, so the next start has it");
	boottheme_words("auto", 1260, 420, "America/Sao_Paulo", "es", 74, line, sizeof line, NULL, 0);
	boottheme_from_cmdline("root=/dev/mmcblk0p2 zytheme=auto-1260-420 zyzone=America/Sao_Paulo", said, sizeof said);
	CHECK(!strcmp(said, "zytheme=auto-1260-420 zyzone=America/Sao_Paulo"), "a boot.scr from before the language: its two words");
	CHECK(boottheme_same(line, said), "  ...and the language and the brightness are no difference it could carry: nothing to write");
	boottheme_words("dark", 1260, 420, "America/Sao_Paulo", "es", 74, line, sizeof line, NULL, 0);
	CHECK(!boottheme_same(line, said), "  ...but the theme still is");
	boottheme_from_cmdline("root=/dev/mmcblk0p2 zytheme=auto zyzone=UTC zylang=fr zybright=74", said, sizeof said);
	boottheme_words("auto", 1260, 420, "UTC", "fr", 74, line, sizeof line, NULL, 0);
	CHECK(!boottheme_same(line, said), "plain auto, a 1.0.5 launcher's theme.txt: a write, so the splash has the Night Hours");
	boottheme_from_cmdline("root=/dev/mmcblk0p2 zytheme=auto-1260-420 zyzone=UTC zylang=fr zybright=74", said, sizeof said);
	boottheme_words("auto", 1290, 420, "UTC", "fr", 74, line, sizeof line, NULL, 0);
	CHECK(!boottheme_same(line, said), "  ...and Night From moved half an hour is a write too");
	boottheme_from_cmdline("root=/dev/mmcblk0p2 zyperos.slot=a\n", said, sizeof said);
	CHECK(!said[0], "a line without them (an older boot.scr): \"\"");
	boottheme_from_cmdline("root=/dev/vda2 zyperos.slot=a zytheme=- zyzone=- zylang=- zybright=-", said, sizeof said);
	CHECK(!strcmp(said, "zytheme=- zyzone=- zylang=- zybright=-"), "a boot.scr that found no theme.txt says -: not the settings, so it is written");
	CHECK(!boottheme_same(line, said), "  ...a write");
	boottheme_from_cmdline("xzytheme=dark zytheme=light zyzone=- xzylang=fr", said, sizeof said);
	CHECK(!strcmp(said, "zytheme=light zyzone=-"), "a word inside another is not it");

	if (fails) { printf("check-boottheme: %d failed\n", fails); return 1; }
	printf("check-boottheme: all passed\n");
	return 0;
}

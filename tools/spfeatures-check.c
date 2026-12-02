/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's own numbers and files, where they can be held on a build
 * machine: the default brightness against the design's 10% ceiling, the
 * H616 codec's control and its window, the sunxi gamma path, the headphone
 * switch deleted from its codec node, its own asound.conf, and the packages
 * its audio and Wi-Fi need named in its board config.
 *
 * The launcher's gamma path is checked on its PREPROCESSED source, not its
 * text: Makefile's check-spfeatures passes build-native/spfeatures-launcher.i
 * (src/device/rg35xxsp.c with the device's defines) and
 * build-native/spfeatures-profile.i (src/profile.c), so a comment or a dead
 * #if cannot satisfy the check. The Diatom half is the same idea in
 * tools/diatom-ports-check.py, run by check-device-compile.
 *
 * Plain C, no SDL, no device: the unit proves the numbers sound and feel
 * right; this proves the tree carries this board's and not the Pixel 2's.
 *
 *     spfeatures-check LAUNCHER_I PROFILE_I REPO_ROOT
 *
 * Absolute paths, so the binary runs from any working directory. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/device/rg35xxsp_levels.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

/* The whole file at an absolute path, or NULL with `what` failed. */
static char *slurp(const char *path, const char *what)
{
	char *buf;
	size_t n, cap = 65536;
	FILE *f = fopen(path, "r");

	if (!f) {
		printf("  FAIL %s (%s: %s)\n", what, path, strerror(errno));
		checks++;
		fails++;
		return NULL;
	}
	buf = malloc(cap);
	if (!buf) { fclose(f); return NULL; }
	n = 0;
	for (;;) {
		size_t got;

		if (n + 1 >= cap) {
			char *bigger = realloc(buf, cap * 2);

			if (!bigger) { free(buf); fclose(f); return NULL; }
			buf = bigger;
			cap *= 2;
		}
		got = fread(buf + n, 1, cap - n - 1, f);
		n += got;
		if (got == 0) break;
	}
	fclose(f);
	buf[n] = '\0';
	return buf;
}

static void contains(const char *text, const char *needle, const char *what)
{
	ck(text && strstr(text, needle) != NULL, what);
}

static void lacks(const char *text, const char *needle, const char *what)
{
	ck(text && strstr(text, needle) == NULL, what);
}

static size_t count_of(const char *text, const char *needle)
{
	size_t n = 0, len = strlen(needle);

	while (text && (text = strstr(text, needle))) {
		n++;
		text += len;
	}
	return n;
}

/* A file in the repository, named relative to its root. */
static void has_file(const char *root, const char *rel, const char *needle, const char *what)
{
	char path[4096];
	char *text;

	snprintf(path, sizeof path, "%s/%s", root, rel);
	text = slurp(path, what);
	if (text) {
		contains(text, needle, what);
		free(text);
	}
}

int main(int argc, char **argv)
{
	static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
	int i, n = (int)(sizeof ladder / sizeof ladder[0]);
	int want8 = RG35XXSP_BRIGHT_TOP * 8 / 100, best = 0;
	const char *launcher_i, *profile_i, *root;
	char *launch, *prof;

	if (argc != 4) {
		fprintf(stderr, "usage: spfeatures-check LAUNCHER_I PROFILE_I REPO_ROOT\n");
		return 2;
	}
	launcher_i = argv[1];
	profile_i = argv[2];
	root = argv[3];
	launch = slurp(launcher_i, "sp-features: the preprocessed launcher");
	prof = slurp(profile_i, "sp-features: the preprocessed profile");
	if (!launch || !prof) { free(launch); free(prof); return 2; }

	/* Brightness: the default is the rung nearest 8% of 2499, and at most
	 * the design's 10% */
	for (i = 1; i < n; i++)
		if (abs(ladder[i] - want8) < abs(ladder[best] - want8)) best = i;
	ck(n == 12 && ladder[0] == RG35XXSP_BRIGHT_FLOOR &&
	   ladder[n - 1] == RG35XXSP_BRIGHT_TOP,
	   "sp-features: twelve rungs, 88 to 2499");
	ck(RG35XXSP_BRIGHT_DEFAULT == best,
	   "sp-features: the default is the rung nearest 8% of the panel");
	ck(ladder[RG35XXSP_BRIGHT_DEFAULT] * 100 <= RG35XXSP_BRIGHT_TOP * 10,
	   "sp-features: the default is at most 10% of the panel");
	ck(ladder[RG35XXSP_BRIGHT_DEFAULT] == 225,
	   "sp-features: the default is rung 3, 225 of 2499 (9.0%)");

	/* The gamma gate's behaviour, not its words: absent when there is no
	 * node, present when there is. The menu uses this through
	 * plat_screen_colors_present (ZyperOS's src/device/rg35xxsp.c). */
	ck(!rg35xxsp_screen_colors_at(NULL),
	   "sp-features: no node, no Screen Colors (NULL)");
	ck(!rg35xxsp_screen_colors_at("/nonexistent/zyperos-disp"),
	   "sp-features: no node, no Screen Colors (missing path)");
	{
		char path[4096];
		int fd;

		snprintf(path, sizeof path, "%s/build-native/spfeatures-disp-XXXXXX", root);
		fd = mkstemp(path);
		if (fd < 0) {
			/* Its own failure, not the gate's: a scratch node could not
			 * be made. */
			printf("  FAIL sp-features: a scratch node for the gate (%s: %s)\n",
			       path, strerror(errno));
			checks++;
			fails++;
		} else {
			ck(rg35xxsp_screen_colors_at(path),
			   "sp-features: a readable/writable node offers Screen Colors");
			close(fd);
			unlink(path);
		}
	}

	/* The launcher, as the compiler sees it after the device's defines: its
	 * strong gate, the sunxi table, no VOP GAMMA_LUT call, and the route. */
	contains(launch, "return rg35xxsp_screen_colors_at(\"/dev/disp\");",
	         "sp-features: the launcher's gate asks for /dev/disp");
	contains(launch, "n = panelgamma_sunxi_apply(",
	         "sp-features: the launcher applies the sunxi gamma table");
	lacks(launch, "n = panelgamma_apply_color(",
	      "sp-features: the launcher does not compile the VOP GAMMA_LUT call");
	contains(launch, "ctl_write(\"DAC Playback Switch\", 1)",
	         "sp-features: the launcher's route closes the DAC switch");
	contains(launch, "ctl_write(\"Line Out Playback Volume\", 18)",
	         "sp-features: the launcher's route keeps the unit's line out");
	contains(launch, "ctl_write(\"Speaker Switch\", 1)",
	         "sp-features: the launcher's route connects the speaker");

	/* The gate lives in src/profile.c: both rows must go through it. */
	ck(count_of(prof, "active->screen_colors && plat_screen_colors_present()") == 2,
	   "sp-features: Screen Colors and Night Mode are both gated at runtime");
	contains(prof, "plat_screen_colors_present()",
	         "sp-features: the profile asks the device's gamma node");

	/* Audio: the H616 codec's own control, the window inside it, the route
	 * switches, the USB control and the conservative headroom */
	ck(!strcmp(RG35XXSP_GAIN_CTL, "DAC Playback Volume"),
	   "sp-features: the level is the H616's DAC Playback Volume");
	ck(RG35XXSP_GAIN_RAW_MAX == 63,
	   "sp-features: the DAC's 0..63 range is the level's top");
	ck(RG35XXSP_SPK_ATT_TOP == 0 && RG35XXSP_SPK_ATT_BOTTOM > 0 &&
	   RG35XXSP_SPK_ATT_BOTTOM <= RG35XXSP_GAIN_RAW_MAX,
	   "sp-features: the speaker window is inside the DAC's range");
	ck(RG35XXSP_DAC_SWITCH_EN == 1,
	   "sp-features: the DAC mixer switch is written on");
	ck(RG35XXSP_LINEOUT_VOL == 18,
	   "sp-features: the line out keeps the unit's -19.5 dB (18), not 0 dB");
	ck(RG35XXSP_LINEOUT_EN == 1 && RG35XXSP_SPEAKER_EN == 1,
	   "sp-features: the line out and speaker switches are on");
	ck(RG35XXSP_VOL_DEFAULT > 0 && RG35XXSP_VOL_DEFAULT <= 20,
	   "sp-features: a new card starts at a middle volume, not silence");
	ck(RG35XXSP_HEADROOM > 0.0f && RG35XXSP_HEADROOM <= 1.0f,
	   "sp-features: the headroom is an attenuation, never a boost");

	/* The files that carry the rest on the image */
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "type dmix", "sp-features: the SP has its own asound.conf with dmix");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "hw:0,0", "sp-features: its default mix is the H616 card");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "USB Playback Volume", "sp-features: its USB-C DAC keeps the software volume");
	has_file(root, "plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	         "/delete-property/ hp-det-gpios", "sp-features: the codec's headphone switch is deleted");
	has_file(root, "plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	         "debounce-interval = <300>",
	         "sp-features: the lid's bounce is debounced in the tree, not in the launcher");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_HOSTAPD=y", "sp-features: the board config carries hostapd");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_WPA_SUPPLICANT=y", "sp-features: the board config carries wpa_supplicant");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_ALSA_LIB=y", "sp-features: the board config carries alsa-lib");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_DROPBEAR=y", "sp-features: the board config carries dropbear");

	free(launch);
	free(prof);
	if (fails) {
		printf("sp-features: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("sp-features: %d checks passed\n", checks);
	return 0;
}

/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's own numbers and files, where they can be held on a build
 * machine: the default brightness against the design's 10% ceiling, the
 * H616 codec's control and its window, the sunxi gamma path, the headphone
 * switch deleted from its codec node, its own asound.conf, and the packages
 * its audio and Wi-Fi need named in its board config.
 *
 * Plain C, no SDL, no device: the unit proves the numbers sound and feel
 * right; this proves the tree carries this board's and not the Pixel 2's. */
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

static int has(const char *path, const char *needle, const char *what)
{
	char buf[65536], *p;
	size_t n;
	FILE *f = fopen(path, "r");

	if (!f) {
		printf("  FAIL %s (%s: %s)\n", what, path, strerror(errno));
		checks++;
		fails++;
		return 0;
	}
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = '\0';
	p = strstr(buf, needle);
	ck(p != NULL, what);
	return p != NULL;
}

int main(void)
{
	static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
	int i, n = (int)(sizeof ladder / sizeof ladder[0]);
	int want8 = RG35XXSP_BRIGHT_TOP * 8 / 100, best = 0;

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
	{
		char path[] = "build-native/spfeatures-disp-XXXXXX";
		int fd = mkstemp(path);

		ck(!rg35xxsp_screen_colors_at(NULL),
		   "sp-features: no node, no Screen Colors (NULL)");
		ck(!rg35xxsp_screen_colors_at("/nonexistent/zyperos-disp"),
		   "sp-features: no node, no Screen Colors (missing path)");
		ck(fd >= 0 && rg35xxsp_screen_colors_at(path),
		   "sp-features: a readable/writable node offers Screen Colors");
		if (fd >= 0) { close(fd); unlink(path); }
	}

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
	has("plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	    "type dmix", "sp-features: the SP has its own asound.conf with dmix");
	has("plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	    "hw:0,0", "sp-features: its default mix is the H616 card");
	has("plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	    "USB Playback Volume", "sp-features: its USB-C DAC keeps the software volume");
	has("plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	    "/delete-property/ hp-det-gpios", "sp-features: the codec's headphone switch is deleted");
	has("plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	    "BR2_PACKAGE_HOSTAPD=y", "sp-features: the board config carries hostapd");
	has("plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	    "BR2_PACKAGE_WPA_SUPPLICANT=y", "sp-features: the board config carries wpa_supplicant");
	has("plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	    "BR2_PACKAGE_ALSA_LIB=y", "sp-features: the board config carries alsa-lib");
	has("plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	    "BR2_PACKAGE_DROPBEAR=y", "sp-features: the board config carries dropbear");
	has("src/device/rg35xxsp.c", "RK_GAMMA_SUNXI",
	    "sp-features: the launcher takes the sunxi gamma path");
	has("diatom/port/rg35xxsp.c", "RK_GAMMA_SUNXI",
	    "sp-features: Diatom takes the sunxi gamma path");
	has("diatom/port/rg35xxsp.c", "RG35XXSP_HEADROOM",
	    "sp-features: Diatom uses the SP's own headroom name");

	if (fails) {
		printf("sp-features: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("sp-features: %d checks passed\n", checks);
	return 0;
}

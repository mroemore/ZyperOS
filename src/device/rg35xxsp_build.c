/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's build and card (src/device/build.h): Allwinner's H700, four
 * Cortex-A53s on the aarch64 devices' A53 baseline, its own platform layer
 * (src/device/rg35xxsp.c: the Pixel 2's display and input path with the SP's
 * own controls, codec, backlight, charger and built-in Wi-Fi) and Diatom
 * port (diatom/port/rg35xxsp.c), and the
 * R36S's card: MBR, RG35XXSP at 1, root A at 2, games at 3, root B at 4
 * (plastron's board/rg35xxsp/genimage.cfg and
 * board/zyperos/post-image-slots.sh).
 *
 * Its helpers for a first test card: Home (MENU+START, tools/zyhome.c, which
 * knows its FN) and System Update, as the R36S's. Not yet PortMaster's ports
 * and their keys (tools/portkeys.c reads the Pixel 2's MENU code alone), NES
 * Player 2 or your PICO-8's Shader and Border: each when it is tried on one. */
#include "build.h"

const dev_build device_build_rg35xxsp = {
	.id = "rg35xxsp",
	.arch = "aarch64",
	.mcpu = "cortex-a53",
	.cpu = "cortex-a53",
	.backend = "rg35xxsp",
	.diatom_port = "rg35xxsp",
	.table = "mbr",
	.part_boot = 1,
	.part_root_a = 2,
	.part_root_b = 4,
	.part_games = 3,
	.helpers = DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE,
};

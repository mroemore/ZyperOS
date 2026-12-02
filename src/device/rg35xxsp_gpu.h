/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_GPU_H
#define ZYPEROS_RG35XXSP_GPU_H

/* The Anbernic RG35XX SP's Mali-G31 as the kernel's devfreq sees it: the
 * SoC's gpu@1800000 (sun50i-h616.dtsi, kept by plastron's
 * 0002-rg35xx-enable-HDMI-LCD.patch, which carries the node in context) and
 * the six OPPs the board's 0007-rg35xx-add-GPU-opp.patch gives it, 420 to
 * 648 MHz.
 *
 * Diatom's power ceilings use it (diatom/port/rg35xxsp.c, RK_GPU_*): Light is
 * the lowest OPP and Medium the second, as the Pixel 2's are of its five (200
 * and 300 MHz of 200..520); Full writes 0, the governor's own, and Fast
 * Forward holds the GPU's floor at the top, 648 MHz. The SHAPE is the Pixel
 * 2's; which two steps a level should take on the H700 is NOT MEASURED ON THE
 * UNIT yet, the numbers being this board's OPPs alone.
 *
 * Read by diatom/port/rg35xxsp.c and tools/devices-check.c. No SDL. */

#define RG35XXSP_GPU_NODE   "1800000.gpu"
#define RG35XXSP_GPU_OPPS   { 420000000, 456000000, 504000000, 552000000, 600000000, 648000000 }
#define RG35XXSP_GPU_OPP_N  6
#define RG35XXSP_GPU_LIGHT  420000000
#define RG35XXSP_GPU_MEDIUM 456000000
#define RG35XXSP_GPU_TOP    648000000

#endif

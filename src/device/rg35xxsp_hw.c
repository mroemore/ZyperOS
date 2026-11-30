/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP's facts for the log pack's hardware report
 * (src/hwreport.h): its built-in 640x480 panel, its inputs, the Wi-Fi chip
 * the image carries (the RTL8821CS's driver, read through wlan0's device),
 * Panfrost's line about the Mali GPU, and the kernel's lines about the
 * panel. It has no closed files. */
#include "hwfacts.h"

void plat_hw_facts(hw_facts *f)
{
	static char klog[1 << 18];
	char line[160];

	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	snprintf(f->panel, sizeof f->panel, "built-in, 640x480");
	hwf_common(f);
	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "panel", line, sizeof line) || hw_klog_line(klog, "spi", line, sizeof line))
		snprintf(f->panel, sizeof f->panel, "built-in, 640x480: %.70s", line);
	if (hw_klog_line(klog, "panfrost", line, sizeof line))
		snprintf(f->gpu_kernel, sizeof f->gpu_kernel, "%.127s", line);
}

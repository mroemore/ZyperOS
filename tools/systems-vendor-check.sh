#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-systems-vendor: every device's own shelf list
# (config/systems-<id>.cfg, which mk/payload.sh ships as systems.cfg) names
# only cores its vendor/ carries.
#
# A device has a list of its own when its card carries a subset of the cores,
# and that list exists precisely so the card ships no shelf that opens onto
# nothing. A core named there and missing from vendor/ is such a shelf:
# mk/payload.sh refuses it at image time, after the long build; this catches
# it before it starts.
#
# config/systems.cfg is the default for a device without a list of its own
# and is not checked: it names the cores the image's build scripts ADD to
# vendor/ (mk/build-*.sh), so a core missing there is a build not run yet,
# not a mistake. Only config/systems-<id>.cfg files are held to vendor/.
#
# No vendor/ directory (a fresh clone, CI) is a skip, as check-corepins has
# no vendor either; ZYPEROS_VENDOR names another one, as mk/payload.sh's
# VENDOR_DIR does.
set -u
cd "$(dirname "$0")/.."
V=${ZYPEROS_VENDOR:-vendor}

if [ ! -d "$V/cores" ]; then
	echo "  skip no $V/cores (make vendor); nothing to compare"
	exit 0
fi

fail=0
found=0
for cfg in config/systems-*.cfg; do
	[ -f "$cfg" ] || continue
	found=$((found + 1))
	id=${cfg##*/systems-}
	id=${id%.cfg}
	if [ ! -f "config/device/$id.mk" ] || [ ! -f "sd/$id/device.sh" ]; then
		echo "  FAIL $cfg: no config/device/$id.mk or sd/$id/device.sh for that device"
		fail=1
	fi
	missing=$(awk -F'|' '$1 == "sys" { n = split($4, c, ","); for (i = 1; i <= n; i++) {
		gsub(/^[ \t]+|[ \t]+$/, "", c[i]);
		if (c[i] != "port" && c[i] !~ /^run:/) print c[i] } }' "$cfg" | sort -u |
		while IFS= read -r core; do
			[ -f "$V/cores/${core}_libretro.so" ] || printf ' %s' "$core"
		done)
	if [ -n "$missing" ]; then
		echo "  FAIL $cfg names cores $V/cores does not have:$missing"
		echo "       build or fetch them before this device's card, or leave their shelves out"
		fail=1
	else
		echo "  ok   $cfg: $(grep -c '^sys|' "$cfg") shelves, every core in $V/cores"
	fi
done

if [ "$found" -eq 0 ]; then
	echo "  ok   no device has a shelf list of its own; every card uses config/systems.cfg"
fi
exit "$fail"

# plastron's flavors, each one system it builds, and what each says about its
# handheld: buildroot/board/<board>/<flavor>.flavor, beside the rest of its
# board. One KEY=value a line, read here with sed and never sourced, so a
# value is the line's text as it is (a space in it is the value's):
#
#   DEVICE     the handheld's ZyperOS id (src/device/<id>_profile.c), as its
#              defconfig's BR2_PLASTRON_DEVICE says; none for a system that
#              is no handheld's (base, qemu)
#   NAME       the handheld as people call it (third-party-packages.md)
#   SYSTEM_NAME  the same where its system is said otherwise (a release's
#              PROPRIETARY.txt); NAME where not given
#   SOC        its SoC family, where a script does one family's work (the
#              A133's kernel, built outside Buildroot): a133, rk3326
#   DEFCONFIG  configs/<this>, the system's Buildroot config
#   FRAGMENTS  the config fragments merged over it, in order, each a file
#              under buildroot/board/
#   OUTPUT     the build's output folder in the volume
#   RELEASE    1 where make release-<device> builds it (scripts/release.sh)
#   SYSTEM_BOOT  the boot files System Update's system pack carries beside
#              the kernel and the device trees, from the output's images/
#   IMAGE_NEEDS  programs a release's image must carry, under its root
#
# Sourced by build.sh, release.sh and build-brick-kernel.sh in the
# container, where the boards are /src/buildroot/board, and by ZyperOS's
# tools/release.sh with PLASTRON_BOARDS set. ZyperOS's make
# check-plastron-flavors holds every file to its defconfig and fragments.
PLASTRON_BOARDS=${PLASTRON_BOARDS:-/src/buildroot/board}

# flavor_file FLAVOR: its file, or nothing when no board has it
flavor_file() {
	for _flavor_f in "$PLASTRON_BOARDS"/*/"$1".flavor; do
		[ -f "$_flavor_f" ] && echo "$_flavor_f"
	done
	return 0
}

# flavor_of_device DEVICE: the file of the flavor that builds that handheld,
# or nothing
flavor_of_device() {
	for _flavor_f in "$PLASTRON_BOARDS"/*/*.flavor; do
		[ -f "$_flavor_f" ] && [ "$(flavor_get "$_flavor_f" DEVICE)" = "$1" ] && echo "$_flavor_f"
	done
	return 0
}

# flavor_get FILE KEY: its value, empty when the file does not say it
flavor_get() {
	sed -n "s/^$2=//p" "$1"
}

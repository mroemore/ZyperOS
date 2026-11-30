#!/bin/sh
# The RG35XX SP's kernel: kernel.org 7.2.0, with board/rg35xxsp/patches/linux
# (ROCKNIX's H700 stack, plus the panel driver's Kconfig entry and this
# kernel's fixes for it), the unit's own config with
# board/rg35xxsp/linux-rg35xxsp.fragment merged in, and the firmware that
# config embeds (board/rg35xxsp/firmware, copied to external-firmware/, which
# CONFIG_EXTRA_FIRMWARE_DIR names) in the tree. The board's device trees
# (board/rg35xxsp/dts) are copied in and built with it. Output in
# /work/rg35xxsp-kernel: Image, each board device tree, and the config it was
# built with.
#
# Runs in the builder (make rg35xxsp-kernel, with Debian's cross compiler), or
# on a machine with that compiler and no /work, under
# $HOME/.tmp/opencode/plastron. A quick check of the kernel alone: make
# rg35xxsp builds the whole card, with the same kernel in it.
set -eu
# The patch files' order is the tree's order: 0002- before 0002a- under the C
# collation and under no other.
LC_ALL=C
export LC_ALL

LINUX=linux-7.2
LINUX_SHA256=f9fef3d14c0df53819026f4be74459835c2a0b0dcbf5b5bbd9ea19f0829402b3
LINUX_URL=https://cdn.kernel.org/pub/linux/kernel/v7.x/$LINUX.tar.xz
BOARD=${BOARD:-$(CDPATH= cd -- "$(dirname "$0")/../buildroot/board/rg35xxsp" && pwd)}
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

# The builder mounts the volume at /work (make rg35xxsp-kernel); a machine
# without one builds under $HOME/.tmp/opencode, the same way.
if [ -d /work ] && [ -w /work ]; then BASE=/work; else BASE=$HOME/.tmp/opencode/plastron; fi
DIR=${KERNEL_DIR:-$BASE/rg35xxsp-kernel}
SRC=$DIR/$LINUX
OUT=$DIR/out
export KBUILD_BUILD_VERSION=1 KBUILD_BUILD_USER=plastron KBUILD_BUILD_HOST=plastron
export KBUILD_BUILD_TIMESTAMP="Sun Nov 29 00:00:00 UTC 2026"

. "$(dirname "$0")/lock.sh"
mkdir -p "$DIR/dl"
plastron_lock "$DIR"

TARBALL=$DIR/dl/$LINUX.tar.xz
if [ ! -f "$TARBALL" ]; then
	wget -q -O "$TARBALL.part" "$LINUX_URL"
	mv "$TARBALL.part" "$TARBALL"
fi
echo "$LINUX_SHA256  $TARBALL" | sha256sum -c - >/dev/null

rm -rf "$SRC" "$OUT"
# And what a run before this one left in the output folder: a device tree built
# from a board/dts that has since lost a file is not this build's.
rm -f "$DIR/Image" "$DIR"/*.dtb "$DIR/linux.config"
mkdir -p "$SRC" "$OUT"
tar -C "$SRC" --strip-components=1 -xJf "$TARBALL"
cd "$SRC"

# In filename order, and each one whole: a patch that does not apply stops the
# build rather than leaving a tree nobody described. One line of context
# (-C1): several of ROCKNIX's hunks no longer match three lines of 7.2.0's
# context - the device tree files they add to have grown at the end - and
# each still lands on the line it names with one to go by.
for p in "$BOARD"/patches/linux/*.patch; do
	if ! git apply -p1 -C1 --whitespace=nowarn "$p"; then
		echo "rg35xxsp-kernel: $(basename "$p") does not apply to $LINUX" >&2
		exit 1
	fi
done

# The firmware CONFIG_EXTRA_FIRMWARE names, relative to the tree's root
cp -a "$BOARD"/firmware "$SRC/external-firmware"

# The board's device trees, when the port has them: copied into mainline's
# folder and built by the same rules as the trees beside them
D=arch/arm64/boot/dts/allwinner
DTBS=
if [ -d "$BOARD/dts" ]; then
	for f in "$BOARD"/dts/*.dts; do
		[ -e "$f" ] || continue
		cp "$f" "$D/"
		printf 'dtb-$(CONFIG_ARCH_SUNXI) += %s\n' "$(basename "$f" .dts).dtb" >> "$D/Makefile"
		DTBS="$DTBS allwinner/$(basename "$f" .dts).dtb"
	done
fi

k() { make -s -C "$SRC" O="$OUT" ARCH=arm64 CROSS_COMPILE="$CROSS_COMPILE" -j"$JOBS" "$@"; }
cp "$BOARD/linux-rg35xxsp.config" "$OUT/.config"
ARCH=arm64 scripts/kconfig/merge_config.sh -m -O "$OUT" "$OUT/.config" \
	"$BOARD/linux-rg35xxsp.fragment"
k olddefconfig
# Each line of the fragment as it came out. One the kernel does not offer at
# all - the joypad driver still on the input-polldev API 7.2 removed, so its
# Kconfig entry cannot be selected - is said and left off; one that is there
# under another value stops the build.
bad=0
grep -E '^(CONFIG_[A-Z0-9_]+=.*|# CONFIG_[A-Z0-9_]+ is not set)$' \
	"$BOARD"/linux-rg35xxsp.fragment | while read -r line; do
	case $line in
	"# "*) sym=${line#\# }; sym=${sym%% *} ;;
	*) sym=${line%%=*} ;;
	esac
	if grep -qxF "$line" "$OUT/.config"; then
		:
	elif grep -q "^\(# \)\?$sym[= ]" "$OUT/.config"; then
		echo "rg35xxsp-kernel: $line did not hold" >&2
		exit 1
	else
		echo "rg35xxsp-kernel: $line: $sym is not in this kernel's config" >&2
	fi
done || bad=1
[ $bad = 0 ] || exit 1

k Image $DTBS
cp "$OUT/arch/arm64/boot/Image" "$DIR/"
for d in $DTBS; do cp "$OUT/$D/${d#allwinner/}" "$DIR/"; done
cp "$OUT/.config" "$DIR/linux.config"
ls -l "$DIR"

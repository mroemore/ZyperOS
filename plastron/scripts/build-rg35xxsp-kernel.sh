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
#
#   sh build-rg35xxsp-kernel.sh                    the kernel
#   sh build-rg35xxsp-kernel.sh --verify-config F  only the fragment guard,
#                                                  against the config F
set -eu
# The patch files' order is the tree's order: 0002- before 0002a- under the C
# collation and under no other.
LC_ALL=C
export LC_ALL

LINUX=linux-7.2
LINUX_SHA256=f9fef3d14c0df53819026f4be74459835c2a0b0dcbf5b5bbd9ea19f0829402b3
LINUX_URL=https://cdn.kernel.org/pub/linux/kernel/v7.x/$LINUX.tar.xz
BOARD=${BOARD:-$(CDPATH= cd -- "$(dirname "$0")/../buildroot/board/rg35xxsp" && pwd)}
FRAGMENT=$BOARD/linux-rg35xxsp.fragment
CONFIG=$BOARD/linux-rg35xxsp.config
# The fragment lines that may be left off for now, spelled exactly as the
# fragment spells them, one per line: said and skipped, nothing else. It is
# empty, and that is the normal state: the joypad, the last line it held,
# builds again now that its driver is on input_setup_polling() (patches/linux/
# README). Every line the fragment names must be in the built config, exactly,
# or the build stops: a kernel without the panel, the backlight or the Wi-Fi
# is not a build to hand anyone.
# A line here is a decision, and the only way to make one; the list being
# empty changes nothing about the check, which --verify-config runs without a
# build.
FRAGMENT_MAYBE=''
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

# Every line the fragment names, against a config: the exact line is in it,
# or the line is on the may-be list. Anything else fails, naming the symbol
# and what the config says instead of it. $1 the config to check; returns
# non-zero if any line did not hold.
check_fragment() {
	_cfg=$1
	[ -r "$FRAGMENT" ] || { echo "rg35xxsp-kernel: no $FRAGMENT" >&2; return 1; }
	_bad=0
	while IFS= read -r _line; do
		case $_line in
		CONFIG_*=*|"# CONFIG_"*" is not set") ;;
		*) continue ;;
		esac
		case $_line in
		"# "*) _sym=${_line#\# }; _sym=${_sym%% *} ;;
		*) _sym=${_line%%=*} ;;
		esac
		if grep -qxF "$_line" "$_cfg"; then
			continue
		fi
		case " $FRAGMENT_MAYBE " in
		*" $_line "*)
			echo "rg35xxsp-kernel: $_line: left off (on the may-be list)" >&2
			continue ;;
		esac
		if _have=$(grep -m1 "^\(# \)\?$_sym[= ]" "$_cfg"); then
			echo "rg35xxsp-kernel: $_line did not hold: $_cfg has '$_have'" >&2
		else
			echo "rg35xxsp-kernel: $_line did not hold: $_sym is not in $_cfg" >&2
		fi
		_bad=1
	done < "$FRAGMENT"
	[ $_bad = 0 ]
}

case ${1:-} in
--verify-config)
	[ $# = 2 ] || { echo "usage: $0 [--verify-config CONFIG]" >&2; exit 2; }
	if check_fragment "$2"; then
		if [ -n "$FRAGMENT_MAYBE" ]; then
			echo "rg35xxsp-kernel: $2 holds every line of $FRAGMENT but the may-be list ($FRAGMENT_MAYBE)"
		else
			echo "rg35xxsp-kernel: $2 holds every line of $FRAGMENT"
		fi
	else
		exit 1
	fi
	exit 0 ;;
"") ;;
*) echo "usage: $0 [--verify-config CONFIG]" >&2; exit 2 ;;
esac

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
# $TARBALL as kernel.org published it, or one line saying what it is instead
if ! _sum=$(echo "$LINUX_SHA256  $TARBALL" | sha256sum -c - 2>&1); then
	echo "rg35xxsp-kernel: $TARBALL is not $LINUX_URL" \
		"(sha256 $LINUX_SHA256): $(printf '%s' "$_sum" | tr '\n' ' ')" >&2
	exit 1
fi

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
cp "$CONFIG" "$OUT/.config"
ARCH=arm64 scripts/kconfig/merge_config.sh -m -O "$OUT" "$OUT/.config" \
	"$FRAGMENT"
k olddefconfig
# Every line of the fragment, against the config that came out of olddefconfig
check_fragment "$OUT/.config" || exit 1

k Image $DTBS
cp "$OUT/arch/arm64/boot/Image" "$DIR/"
for d in $DTBS; do cp "$OUT/$D/${d#allwinner/}" "$DIR/"; done
cp "$OUT/.config" "$DIR/linux.config"
ls -l "$DIR"

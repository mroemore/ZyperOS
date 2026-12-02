#!/bin/sh
# The RG35XX SP's kernel: kernel.org 7.2.0, with board/rg35xxsp/patches/linux
# (ROCKNIX's H700 stack, plus the panel driver's Kconfig entry and this
# kernel's fixes for it), the unit's own config with
# board/rg35xxsp/linux-rg35xxsp.fragment merged in, and the firmware that
# config embeds (copied to external-firmware/, which CONFIG_EXTRA_FIRMWARE_DIR
# names): the board's two panel descriptors, and the RTL8821CS's Wi-Fi
# firmware and wireless-regdb from the versions Buildroot's packages pin. The
# board's device trees (board/rg35xxsp/dts) are copied in and built with it.
# Output in /work/rg35xxsp-kernel: Image, each board device tree, and the
# config it was built with.
#
# Runs in the builder (make rg35xxsp-kernel, with Debian's cross compiler), or
# on a machine with that compiler and no /work, under
# $TMPDIR/plastron (PLASTRON_BASE overrides). A quick check of the kernel alone: make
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
# The two blobs CONFIG_EXTRA_FIRMWARE embeds that are not the board's panels
# are Buildroot 2026.02.3's packages': its linux-firmware package pins
# LINUX_FIRMWARE_VERSION 20251011 (the RTL8821CS's Wi-Fi firmware, whose
# WHENCE says it is redistributable under LICENCE.rtlwifi_firmware.txt), and
# its wireless-regdb package pins WIRELESS_REGDB_VERSION 2026.05.30 (the
# channel database, ISC). Fetched at those versions and checked against
# sha256: the tarball hashes are Buildroot's own, from linux-firmware.hash and
# wireless-regdb.hash, and the file hashes are what comes out of them.
# board/rg35xxsp/README.md says why they are embedded rather than left to
# Buildroot to install in /lib/firmware, and names their licences.
LINUX_FIRMWARE_VERSION=20251011
LINUX_FIRMWARE_PLAIN=https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git/plain
RTW8821C_FW_SHA256=2ef409bc418549fcf294061dd0cae1fc22fd9da79b60524950b25de18732f3f0
REGDB_VERSION=2026.05.30
REGDB_URL=https://www.kernel.org/pub/software/network/wireless-regdb
REGDB_TARBALL_SHA256=8a27bfc081bafed8c24dd70fab0d96f098e5a0bfcd08d3da672595f225ab8993
REGDB_DB_SHA256=2fb33ca0074db573e05ef7dd50bb45b63c0ff98b7e852e1105ebad536fae8e6b
REGDB_P7S_SHA256=c941c08f51c93e46722293b85631604c3740d86c3de0c75f79aef50d2e919179
BOARD=${BOARD:-$(CDPATH= cd -- "$(dirname "$0")/../buildroot/board/rg35xxsp" && pwd)}
FRAGMENT=$BOARD/linux-rg35xxsp.fragment
CONFIG=$BOARD/linux-rg35xxsp.config
# The fragment lines that may be left off for now, spelled exactly as the
# fragment spells them, one per line: said and skipped, nothing else. There
# are none: every line the fragment names must be in the built config,
# exactly, or the build stops - a kernel without the panel, the backlight or
# the Wi-Fi is not a build to hand anyone. The joypad driver is not built at
# all yet (its 7.2 port is the next change), so the fragment names no line for
# it rather than a may-be one.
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

# The builder mounts the volume at /work (make rg35xxsp-kernel). A machine
# without one builds under PLASTRON_BASE, beside the system's temporary
# directory by default: nothing of a particular person's home is assumed.
if [ -d /work ] && [ -w /work ]; then BASE=/work; else BASE=${PLASTRON_BASE:-${TMPDIR:-/tmp}/plastron}; fi
DIR=${KERNEL_DIR:-$BASE/rg35xxsp-kernel}
SRC=$DIR/$LINUX
OUT=$DIR/out
export KBUILD_BUILD_VERSION=1 KBUILD_BUILD_USER=plastron KBUILD_BUILD_HOST=plastron
export KBUILD_BUILD_TIMESTAMP="Sun Nov 29 00:00:00 UTC 2026"

. "$(dirname "$0")/lock.sh"
mkdir -p "$DIR/dl"
plastron_lock "$DIR"

# $1 the name in dl/, $2 its URL, $3 its sha256. A download that is not what
# was pinned stops the build; a mismatch is never retried as if it might be
# right the second time.
fetch() {
	if [ ! -f "$DIR/dl/$1" ]; then
		wget -q -O "$DIR/dl/$1.part" "$2"
		mv "$DIR/dl/$1.part" "$DIR/dl/$1"
	fi
	if ! _sum=$(echo "$3  $DIR/dl/$1" | sha256sum -c - 2>&1); then
		echo "rg35xxsp-kernel: $DIR/dl/$1 is not $2" \
			"(sha256 $3): $(printf '%s' "$_sum" | tr '\n' ' ')" >&2
		exit 1
	fi
}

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

# The firmware CONFIG_EXTRA_FIRMWARE names, relative to the tree's root. The
# board's own are its two panel descriptors; the RTL8821CS's Wi-Fi firmware and
# wireless-regdb are Buildroot's packages' files, taken at the versions those
# packages pin (Buildroot 2026.02.3: linux-firmware 20251011, wireless-regdb
# 2026.05.30) and checked against the hashes those packages' .hash files give.
cp -a "$BOARD"/firmware "$SRC/external-firmware"
fetch rtw8821c_fw.bin \
	"$LINUX_FIRMWARE_PLAIN/rtw88/rtw8821c_fw.bin?h=$LINUX_FIRMWARE_VERSION" \
	"$RTW8821C_FW_SHA256"
mkdir -p "$SRC/external-firmware/rtw88"
cp "$DIR/dl/rtw8821c_fw.bin" "$SRC/external-firmware/rtw88/"

fetch "wireless-regdb-$REGDB_VERSION.tar.xz" \
	"$REGDB_URL/wireless-regdb-$REGDB_VERSION.tar.xz" "$REGDB_TARBALL_SHA256"
rm -rf "$DIR/regdb"
mkdir -p "$DIR/regdb"
tar -C "$DIR/regdb" --strip-components=1 -xJf "$DIR/dl/wireless-regdb-$REGDB_VERSION.tar.xz" \
	"wireless-regdb-$REGDB_VERSION/regulatory.db" \
	"wireless-regdb-$REGDB_VERSION/regulatory.db.p7s"
for _f in regulatory.db:"$REGDB_DB_SHA256" regulatory.db.p7s:"$REGDB_P7S_SHA256"; do
	_n=${_f%%:*}; _s=${_f#*:}
	if ! _sum=$(echo "$_s  $DIR/regdb/$_n" | sha256sum -c - 2>&1); then
		echo "rg35xxsp-kernel: wireless-regdb-$REGDB_VERSION's $_n is not" \
			"sha256 $_s: $(printf '%s' "$_sum" | tr '\n' ' ')" >&2
		exit 1
	fi
done
cp "$DIR/regdb/regulatory.db" "$DIR/regdb/regulatory.db.p7s" "$SRC/external-firmware/"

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

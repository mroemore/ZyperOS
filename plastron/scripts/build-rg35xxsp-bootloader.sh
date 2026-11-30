#!/bin/sh
# The RG35XX SP's boot loader: TF-A's BL31 for the H616, then U-Boot with it,
# as the one file (u-boot-sunxi-with-spl.bin) that genimage writes 8 KiB into
# the card. Pinned sources and sha256, U-Boot v2026.04 with ROCKNIX's H700
# patches and its H700 DDR4 settings (u-boot-rg35xxsp.fragment), and a fixed
# build clock, so the same sources build the same bytes.
#
# TF-A is lts-v2.14.2 at PLAT=sun50i_h616; U-Boot's board is U-Boot's own
# anbernic_rg35xx_h700_defconfig, which v2026.04 already gives the LPDDR4
# parameters ROCKNIX's H700 package carries in its lpddr4 defconfig.
#
# Output: $DIR/u-boot-sunxi-with-spl.bin, and the copy genimage places at
# board/rg35xxsp/bootloader/u-boot-sunxi-with-spl.bin. On the builder (make
# rg35xxsp-bootloader) $DIR is /work/rg35xxsp-boot; on a machine without
# /work, $HOME/.tmp/opencode/plastron/rg35xxsp-boot.
#
# Needs what building U-Boot needs: aarch64-linux-gnu-gcc, Python 3 with its
# development headers (Python.h) and setuptools, and swig (pylibfdt, which
# binman imports to write u-boot-sunxi-with-spl.bin in v2026.04). swig 4.3
# builds it; 4.5.1 generates the Python 2 API and does not. On Void:
# xbps-install python3-devel py3-setuptools swig, or put a Python that has
# them first in PATH.
set -eu
# The patches apply in filename order: 0001 before 0002, whatever the locale.
LC_ALL=C
export LC_ALL

# lts-v2.14.2, and v2026.04 as U-Boot tagged it (the archive of the tag's
# commit, the way the Brick's script fetches U-Boot).
TFA_COMMIT=aa1793fff49a1b5a6a877c278a0df0a188e2b1f2
TFA_SHA256=400d6d5c42a9eafbb31a7555e57e640f7c1e3b5416a3eee9b03514e2f15672c2
UBOOT_COMMIT=88dc2788777babfd6322fa655df549a019aa1e69
UBOOT_SHA256=c9858cd5fdc0204e72d5c2d4f0e185883fe627a5901f91c165ddecd787899117

# What each says about itself, fixed, so the build has a clock: TF-A's version
# string and timestamp, U-Boot's date (SOURCE_DATE_EPOCH, Nov 29 2026).
TFA_BUILD_STRING=aa1793f
TFA_TIMESTAMP='"00:00:00, Nov 29 2026"'
UBOOT_EPOCH=1795910400
UBOOT_LOCALVERSION=${UBOOT_LOCALVERSION--plastron}
UBOOT_DEFCONFIG=anbernic_rg35xx_h700_defconfig

BOARD=${BOARD:-$(CDPATH= cd -- "$(dirname "$0")/../buildroot/board/rg35xxsp" && pwd)}
CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
JOBS=${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

# The builder mounts the volume at /work; a machine without one builds under
# $HOME/.tmp/opencode, the same way the kernel's script does.
if [ -d /work ] && [ -w /work ]; then BASE=/work; else BASE=$HOME/.tmp/opencode/plastron; fi
DIR=${BOOTLOADER_DIR:-$BASE/rg35xxsp-boot}
SRC_TFA=$DIR/tf-a
SRC_UBOOT=$DIR/u-boot

# U-Boot builds its own pylibfdt (binman imports it), so a cross compiler
# alone is not enough; name what is missing instead of failing in the middle
# of the build.
command -v "$CROSS_COMPILE"gcc >/dev/null 2>&1 || {
	echo "rg35xxsp-bootloader: no $CROSS_COMPILE gcc (aarch64-linux-gnu-gcc is the default)" >&2
	exit 1
}
command -v swig >/dev/null 2>&1 || {
	echo "rg35xxsp-bootloader: no swig: U-Boot v2026.04's pylibfdt, which binman imports, is generated with it" >&2
	exit 1
}
_pyinc=$(python3 -c 'import sysconfig; print(sysconfig.get_paths()["include"])' 2>/dev/null || true)
[ -n "$_pyinc" ] && [ -f "$_pyinc/Python.h" ] || {
	echo "rg35xxsp-bootloader: $(command -v python3 || echo python3) has no Python.h in ${_pyinc:-its include path}: pylibfdt is a C extension (Void: xbps-install python3-devel)" >&2
	exit 1
}
python3 -c 'import setuptools' >/dev/null 2>&1 || {
	echo "rg35xxsp-bootloader: $(command -v python3 || echo python3) has no setuptools: pylibfdt's setup.py needs it (Void: xbps-install py3-setuptools)" >&2
	exit 1
}

. "$(dirname "$0")/lock.sh"
mkdir -p "$DIR/dl"
plastron_lock "$DIR"

# $1 the file in dl/, $2 its URL, $3 its sha256. A download that is not what
# was pinned stops the build; a mismatch is never retried as if it might be
# right the second time.
fetch() {
	if [ ! -f "$DIR/dl/$1" ]; then
		wget -q -O "$DIR/dl/$1.part" "$2"
		mv "$DIR/dl/$1.part" "$DIR/dl/$1"
	fi
	if ! _sum=$(echo "$3  $DIR/dl/$1" | sha256sum -c - 2>&1); then
		echo "rg35xxsp-bootloader: $DIR/dl/$1 is not $2" \
			"(sha256 $3): $(printf '%s' "$_sum" | tr '\n' ' ')" >&2
		exit 1
	fi
}
fetch "tf-a-$TFA_COMMIT.tar.gz" \
	"https://github.com/ARM-software/arm-trusted-firmware/archive/$TFA_COMMIT.tar.gz" "$TFA_SHA256"
fetch "u-boot-$UBOOT_COMMIT.tar.gz" \
	"https://github.com/u-boot/u-boot/archive/$UBOOT_COMMIT.tar.gz" "$UBOOT_SHA256"

rm -rf "$SRC_TFA" "$SRC_UBOOT"
mkdir -p "$SRC_TFA" "$SRC_UBOOT"
tar -C "$SRC_TFA" --strip-components=1 -xzf "$DIR/dl/tf-a-$TFA_COMMIT.tar.gz"
tar -C "$SRC_UBOOT" --strip-components=1 -xzf "$DIR/dl/u-boot-$UBOOT_COMMIT.tar.gz"

make -s -C "$SRC_TFA" -j"$JOBS" PLAT=sun50i_h616 CROSS_COMPILE="$CROSS_COMPILE" \
	DEBUG=0 BUILD_STRING="$TFA_BUILD_STRING" \
	BUILD_MESSAGE_TIMESTAMP="$TFA_TIMESTAMP" bl31

cd "$SRC_UBOOT"
# In filename order, and each one whole: a patch that does not apply stops the
# build rather than leaving a tree nobody described.
for p in "$BOARD"/u-boot/patches/*.patch; do
	if ! git apply -p1 --whitespace=nowarn "$p"; then
		echo "rg35xxsp-bootloader: $(basename "$p") does not apply to U-Boot v2026.04" >&2
		exit 1
	fi
done
make -s ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" "$UBOOT_DEFCONFIG"
scripts/kconfig/merge_config.sh -m -O . .config \
	"$BOARD/u-boot/u-boot-rg35xxsp.fragment" >/dev/null
make -s ARCH=arm CROSS_COMPILE="$CROSS_COMPILE" olddefconfig
# The lines the boot budget and the charge-only patch stand on: a config that
# lost one is not this board's.
for want in CONFIG_AXP_DISABLE_BOOT_ON_POWERON=y CONFIG_BOOTDELAY=0; do
	grep -qx "$want" .config || {
		echo "rg35xxsp-bootloader: .config lost $want" >&2
		exit 1
	}
done

SOURCE_DATE_EPOCH=$UBOOT_EPOCH make -s -j"$JOBS" ARCH=arm \
	CROSS_COMPILE="$CROSS_COMPILE" LOCALVERSION="$UBOOT_LOCALVERSION" \
	BL31="$SRC_TFA/build/sun50i_h616/release/bl31.bin"
cp u-boot-sunxi-with-spl.bin "$DIR/"
# Where genimage (in-partition-table = false, offset = 8K) reads it.
mkdir -p "$BOARD/bootloader"
cp u-boot-sunxi-with-spl.bin "$BOARD/bootloader/"
strings u-boot-sunxi-with-spl.bin | grep -m1 "^U-Boot 20"
ls -l "$BOARD/bootloader/u-boot-sunxi-with-spl.bin"
sha256sum "$BOARD/bootloader/u-boot-sunxi-with-spl.bin"

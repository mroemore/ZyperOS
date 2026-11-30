#!/bin/sh
# The RG35XX SP's slot boot (plastron/buildroot/board/rg35xxsp/boot-slot.cmd),
# run the way U-Boot runs it: the handful of commands the script uses are
# stubbed, the slot's files come from a made-up card, and a boot is where the
# script stops (in U-Boot it transfers control and never comes back). No board
# is needed, which is the only way this script gets run at all here.
#
# What it holds: a slot with its four files loads and boots, and everything
# before it runs; a slot whose Image.lz4 is missing (an update cut short, a
# file put there by hand) falls back to the other slot, whose own root and
# slot go on the kernel's line; and a card with neither slot boots nothing and
# says so.
#
#   tools/spboot-check.sh [SCRIPT]
#
# SCRIPT is another copy of the script to run instead (a boot.scr's own text,
# dumped with `tail -c +65`), so what the card carries can be checked too.
#
# The stubs are exactly the script's vocabulary: setenv, run, load, unlz4,
# booti, and sh's test/echo/if. A command the script gains that this does not
# know makes the run fail loudly, never pass.
set -u
cd "$(dirname "$0")/.."
SCRIPT=${1:-plastron/buildroot/board/rg35xxsp/boot-slot.cmd}
[ -f "$SCRIPT" ] || { echo "check-spboot: no $SCRIPT" >&2; exit 1; }
SCRIPT=$(cd "$(dirname "$SCRIPT")" && pwd)/$(basename "$SCRIPT")

fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# stage DIR FILE...: a card with those files in it, empty
stage() {
	d=$1
	shift
	mkdir -p "$d"
	for f in "$@"; do
		mkdir -p "$d/$(dirname "$f")"
		: > "$d/$f"
	done
}

# dry CARD SLOT: run the script as U-Boot would, bootstate's slot in place
dry() {
	(
		cd "$1" || exit 1
		CARD=$(pwd)
		slot=$2
		case $slot in
		a) zy_part=2 ;;
		b) zy_part=4 ;;
		esac
		trial=0
		zy_theme='zytheme=- zyzone=- zylang=- zybright=-'
		devtype=mmc devnum=0 distro_bootpart=1
		kernel_comp_addr_r=0x44000000 kernel_addr_r=0x40200000
		ramdisk_addr_r=0x4FF00000 fdt_addr_r=0x4FA00000
		filesize=0
		setenv() {
			if [ $# -eq 1 ]; then unset "$1"; return 0; fi
			eval "$1=\$2"
		}
		load() {
			if [ -f "$CARD$4" ]; then
				filesize=$(wc -c < "$CARD$4" | tr -d ' ')
				echo "load $4 ($filesize bytes)"
				return 0
			fi
			echo "load $4: no such file"
			return 1
		}
		unlz4() { echo "unlz4 $1 -> $2 (at most $3)"; return 0; }
		booti() {
			echo "booti $1 $2 $3"
			echo "bootargs $bootargs"
			exit 0
		}
		run() {
			eval "v=\$$1"
			eval "$v"
		}
		. "$SCRIPT"
		echo "no boot"
	)
}

expect() { # LABEL OUTPUT PATTERN...
	what=$1 out=$2
	shift 2
	for p in "$@"; do
		case $out in
		*"$p"*) ;;
		*) bad "$what: no '$p'"; echo "$out" | sed 's/^/       /'; return 1 ;;
		esac
	done
	ok "$what"
}

# 1. Slot a whole: it loads, boots, and nothing after it runs
D=$T/good
stage "$D" a/Image a/Image.lz4 a/initramfs.cpio.gz a/rg35xxsp.dtb b/Image
out=$(dry "$D" a)
expect "a whole slot a loads its kernel, initramfs and device tree" "$out" \
	"load /a/Image.lz4" "unlz4 0x44000000 -> 0x40200000" "load /a/initramfs.cpio.gz" "load /a/rg35xxsp.dtb" \
	"zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti 0x40200000 0x4FF00000:"
case $out in
*"did not boot"* | *"no boot"*) bad "a whole slot a does not fall back" ;;
*) ok "a whole slot a does not fall back" ;;
esac

# 2. Slot a without its kernel, slot b whole: the other slot boots, and the
# kernel's line names the slot that ran, not the one bootstate chose
D=$T/broken-a
stage "$D" a/Image a/initramfs.cpio.gz a/rg35xxsp.dtb \
	b/Image b/Image.lz4 b/initramfs.cpio.gz b/rg35xxsp.dtb
out=$(dry "$D" a)
expect "a slot a with no Image.lz4 falls back to slot b" "$out" \
	"load /a/Image.lz4: no such file" "boot: slot a did not boot" \
	"load /b/Image.lz4" "zyperos.root=/dev/mmcblk0p4 zyperos.slot=b" "booti"

# 3. Slot b without its kernel: the same the other way round
D=$T/broken-b
stage "$D" a/Image a/Image.lz4 a/initramfs.cpio.gz a/rg35xxsp.dtb \
	b/Image b/initramfs.cpio.gz b/rg35xxsp.dtb
out=$(dry "$D" b)
expect "a slot b with no Image.lz4 falls back to slot a" "$out" \
	"load /b/Image.lz4: no such file" "boot: slot b did not boot" \
	"load /a/Image.lz4" "zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti"

# 4. Neither slot: nothing boots, and the script says so rather than stopping
# silently
D=$T/broken-both
stage "$D" a/Image b/Image
out=$(dry "$D" a)
expect "a card with neither slot says both failed" "$out" \
	"boot: slot a did not boot" "boot: slot b did not boot" "boot: neither slot booted"
case $out in
*"booti"*) bad "a card with neither slot boots nothing" ;;
*) ok "a card with neither slot boots nothing" ;;
esac

if [ $fails -gt 0 ]; then
	echo "check-spboot: $fails failed"
	exit 1
fi
echo "check-spboot: all passed"

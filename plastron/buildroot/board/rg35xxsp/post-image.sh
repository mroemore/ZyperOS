#!/bin/sh
# The RG35XX SP's card, sdcard.img in output-rg35xxsp/images: its boot files
# (the kernel, also LZ4-compressed, and device tree the Buildroot kernel
# build leaves in images/, the initramfs whose one program is rootswitch, the
# boot loader, board/rg35xxsp/bootloader, from make rg35xxsp-bootloader), then
# board/zyperos/post-image-slots.sh: boot.scr from boot-prelude.cmd, the
# shared bootstate.cmd and boot-slot.cmd, the first bootstate.txt, root B
# moved to the table's fourth entry (genimage.cfg writes it third, the third
# staying empty for the games partition), and the card laid out by
# genimage.cfg.
#
# The card is MBR, not the Brick's GPT: the H700's boot ROM reads sector 16
# (8 KiB) for its first stage, where a GPT's own entries sit (genimage.cfg and
# the design, "Card and updates").
set -eu
BOARD_DIR=$(dirname "$0")
# The device tree the kernel build for this port installs, written to the card
# under the short name the boot script and genimage.cfg use
DTB=sun50i-h700-anbernic-rg35xxsp-zyperos.dtb
# Fixed dates, so the same files pack to the same bytes
export SOURCE_DATE_EPOCH=1791936000

# The initramfs: rootswitch and the three folders it mounts, nothing else -
# except on a probe card (board/rg35xxsp/probe), where firstframe is /rdinit
# with rootswitch beside it as /rdinit-root. The package installs firstframe
# only when BR2_PACKAGE_RG35XXSP_ROOTSWITCH_PROBE is set; a normal card's
# initramfs has no such file and is what it always was.
[ -f "$BINARIES_DIR/rdinit" ] || { echo "no rdinit: the initramfs's program (rootswitch) is not built" >&2; exit 1; }
D=$(mktemp -d)
mkdir -p "$D/dev" "$D/sys" "$D/root"
cp "$BINARIES_DIR/rdinit" "$D/rdinit"
if [ -f "$BINARIES_DIR/firstframe" ]; then
	mv "$D/rdinit" "$D/rdinit-root"
	cp "$BINARIES_DIR/firstframe" "$D/rdinit"
fi
find "$D" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
(cd "$D" && find . | LC_ALL=C sort | cpio -o -H newc --reproducible --quiet) |
	gzip -9 -n > "$BINARIES_DIR/initramfs.cpio.gz"
rm -r "$D"

for f in Image "$DTB"; do
	[ -f "$BINARIES_DIR/$f" ] || { echo "no $f from the kernel build" >&2; exit 1; }
done
cp "$BINARIES_DIR/$DTB" "$BINARIES_DIR/rg35xxsp.dtb"
# The kernel LZ4-compressed too, which boot.scr boots: U-Boot reads the card
# at about 17 MB/s, and the file half the size saves the read for a little
# unpacking. Image stays beside it, for U-Boot's own boot command.
"$HOST_DIR/bin/lz4" -9 -f -q --no-frame-crc "$BINARIES_DIR/Image" "$BINARIES_DIR/Image.lz4"
cp "$BOARD_DIR/bootloader/u-boot-sunxi-with-spl.bin" "$BINARIES_DIR/"
# boot.scr, bootstate.txt, genimage, and root B moved to partition 4
sh "$BR2_EXTERNAL_PX2_PATH/board/zyperos/post-image-slots.sh" "$BOARD_DIR" "$BOARD_DIR/boot-slot.cmd" rootfs

# boot.scr loads each of these from the slot's folder: all four in a/
fail() { echo "rg35xxsp post-image: boot.vfat $*" >&2; exit 1; }
fail_script() { echo "rg35xxsp post-image: boot.scr $*" >&2; exit 1; }
# And boots the root each slot resolves to. The resolution is bootstate.cmd's
# own line, run here as the shell it is (setenv as a function), and the device
# is what the kernel's line then names: on an MBR card there is no partition
# name for rootswitch to fall back on, so the line has to name a partition the
# card has.
script=$(tail -c +65 "$BINARIES_DIR/boot.scr")
printf '%s\n' "$script" | grep -aq 'zyperos.root=/dev/mmcblk0p${zy_part}' ||
	fail_script "does not name the slot's root"
# bootstate.cmd's line is the only one that resolves a slot to a partition
# from the "<name>" side ("... = \"b\"; then setenv zy_part N ..."): the slot
# script's own fallback swaps the other way ("... = \"a\"; then setenv slot b")
rule=$(printf '%s\n' "$script" | grep -a 'then setenv zy_part')
[ -n "$rule" ] || fail_script "has no line resolving a slot to a partition"
resolve() {
	setenv() { eval "$1=\$2"; }
	slot=$1 zy_part=
	eval "$rule"
	printf '%s' "$zy_part"
}
parts=
for slot in a b; do
	part=$(resolve "$slot")
	device=/dev/mmcblk0p$part
	printf '%s\n' "$script" | grep -a 'setenv bootargs' |
		sed -e "s/\${zy_part}/$part/" -e "s/\${slot}/$slot/g" |
		grep -q "zyperos.root=$device zyperos.slot=$slot" ||
		fail_script "line for slot $slot does not name $device"
	parts="$parts $part"
done
# And the card has them, as the Linux partitions genimage.cfg writes the roots
python3 - "$BINARIES_DIR/sdcard.img" $parts <<'PY' || fail_script "boots a partition the card has not"
import struct, sys
path, want = sys.argv[1], [int(p) for p in sys.argv[2:]]
with open(path, "rb") as f:
    mbr = f.read(512)
have = {}
for i in range(4):
    entry = mbr[446 + 16 * i:462 + 16 * i]
    if any(entry):
        have[i + 1] = (entry[4], struct.unpack("<II", entry[8:16])[1])
bad = [p for p in want if p not in have or have[p][0] != 0x83 or have[p][1] == 0]
if bad:
    sys.exit("rg35xxsp post-image: boot.scr boots %s; the card has %s" % (bad, have))
print("rg35xxsp post-image: boot.scr boots partitions %s, the card's two roots"
      % ", ".join(str(p) for p in want))
PY
for f in Image.lz4 initramfs.cpio.gz rg35xxsp.dtb Image; do
	"$HOST_DIR/bin/mdir" -i "$BINARIES_DIR/boot.vfat" "::a/$f" > /dev/null 2>&1 || fail "has no a/$f"
done

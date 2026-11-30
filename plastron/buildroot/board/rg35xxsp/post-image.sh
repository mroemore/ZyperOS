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

# The initramfs: rootswitch and the three folders it mounts, nothing else
[ -f "$BINARIES_DIR/rdinit" ] || { echo "no rdinit: the initramfs's program (rootswitch) is not built" >&2; exit 1; }
D=$(mktemp -d)
mkdir -p "$D/dev" "$D/sys" "$D/root"
cp "$BINARIES_DIR/rdinit" "$D/rdinit"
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
# And the boot script names the root rootswitch mounts (genimage.cfg's
# partition 2 or 4, which bootstate.cmd puts in zy_part): on an MBR card there
# is no partition name for rootswitch to fall back on, so a boot script
# without this boots to nothing
if ! tail -c +65 "$BINARIES_DIR/boot.scr" | grep -aq 'zyperos.root=/dev/mmcblk0p${zy_part}'; then
	echo "rg35xxsp post-image: boot.scr does not name the slot's root" >&2
	exit 1
fi
for f in Image.lz4 initramfs.cpio.gz rg35xxsp.dtb Image; do
	"$HOST_DIR/bin/mdir" -i "$BINARIES_DIR/boot.vfat" "::a/$f" > /dev/null 2>&1 || fail "has no a/$f"
done

# The RG35XX SP's part of boot.scr, before board/zyperos/bootstate.cmd (which
# slot boots) and board/rg35xxsp/boot-slot.cmd (the slot's kernel, initramfs
# and device tree): what board/zyperos/post-image-slots.sh puts in front of
# them.
#
# Nothing is set up here as it is on the Brick, whose prelude writes the PLL
# registers its boot0 leaves to the script: the H700's own boot loader starts
# them (u-boot's sun50i_h616 clock init).

# No wait before the boot command: the defconfig's BOOTDELAY is 0 already
# (board/rg35xxsp/u-boot/u-boot-rg35xxsp.fragment), and the script says it too,
# for an env saved on the card that carries another value. That one is read
# before this line runs, so it only takes effect from the next start.
setenv bootdelay 0

# Where bootstate.cmd reads and writes: the card's boot partition, the FAT one,
# partition 1 of the SD card (mmc 0, genimage.cfg's at 4 MiB). U-Boot's distro
# boot sets these three too, when it finds boot.scr; setting them here is what
# lets the same script run from a `source` at the prompt, and keeps it off what
# another target left set.
setenv devtype mmc
setenv devnum 0
setenv distro_bootpart 1

# The kernel's load address, 2 MiB aligned; U-Boot's default, 0x40080000, is
# not, and booti then first moves the whole Image up to the next 2 MiB, which
# measured 245 ms on the Pixel 2 with the same code (board/px2/boot-prelude.cmd).
# The SP's 29 MB Image ends well below kernel_comp_addr_r, 0x44000000, where
# Image.lz4 is unpacked from.
setenv kernel_addr_r 0x40200000

# No charger starts the SP: u-boot's AXP717 patch (board/rg35xxsp/u-boot/
# patches/0002) powers it off again when USB power alone brought it up, so a
# start here is a button's and is counted by bootstate.cmd's trial. The Brick
# says the same; its U-Boot sets the variable, this one has no reason to have
# another value.
setenv zy_charge 0

# The RG35XX SP's load and boot, after board/zyperos/bootstate.cmd chose
# ${slot} (a or b) and ${zy_part} (root A's partition 2 or root B's 4). Model:
# the Brick's (board/brick/boot-slot.cmd), without the three things its card
# has and this one does not need:
#
# - the CPU PLL in /chosen, which the Brick's cpufreq reads: the SP's kernel
#   takes its clocks from the SoC's CCU, whose operating points its tree has
#   (opp-table-cpu), and reads no such name;
# - the reserved memory at the DRAM's base: the SP's device tree already has
#   it (secmon@40000000, 0x40000, under reserved-memory), so adding it again
#   would be a second name for the same range;
# - a new root in the games partition: the SP's card has no games partition
#   until its first boot's datapart makes one, and this delivery's updates are
#   the slots themselves (write root B, then bootstate.txt).
#
# The kernel LZ4-compressed (Image.lz4), unpacked straight to where it runs:
# the compressed file is a little over half the Image's size, and the time the
# shorter card read saves is more than the unpacking costs (the Brick measured
# 194 ms saved for 33 ms, board/brick/boot-slot.cmd). Image stays beside it,
# for U-Boot's own `booti` at the prompt. The initramfs is rootswitch (/rdinit,
# package/rg35xxsp-rootswitch), which mounts ${zy_part} as the root.
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_comp_addr_r} /${slot}/Image.lz4 &&
   unlz4 ${kernel_comp_addr_r} ${kernel_addr_r} 0x2000000 &&
   load ${devtype} ${devnum}:${distro_bootpart} ${ramdisk_addr_r} /${slot}/initramfs.cpio.gz && setenv rdsize ${filesize} &&
   load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /${slot}/rg35xxsp.dtb; then
	# cma=64M as the Brick's, for the display's buffers; the serial port is
	# the only console (linux-rg35xxsp.config has no framebuffer console),
	# and loglevel=1 keeps a normal start quiet on it.
	setenv bootargs "console=ttyS0,115200 loglevel=1 rdinit=/rdinit cma=64M zyperos.root=/dev/mmcblk0p${zy_part} zyperos.slot=${slot} zyperos.trial=${trial} ${zy_theme}"
	booti ${kernel_addr_r} ${ramdisk_addr_r}:${rdsize} ${fdt_addr_r}
fi

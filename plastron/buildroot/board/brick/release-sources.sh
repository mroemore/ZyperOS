# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set, and by
# board/smartpro's, whose system is this one's.
#
# The Brick's kernel and the modules it loads are built outside Buildroot
# (make brick-kernel), so legal-info has no source for them: the tree as
# Creality published it (with the GPU's kernel driver, dual MIT/GPL), our
# patches (the defconfig is in them), the device tree, and how it's built
KERNEL=$SOURCES/linux-brick
mkdir -p "$KERNEL/plastron"
cp /work/dl/linux-4.9.191-a133.tar.xz "$KERNEL/"
cp -R /src/buildroot/board/brick/linux /src/buildroot/board/brick/dts "$KERNEL/plastron/"
cp /src/scripts/build-brick-kernel.sh /src/docker/brick-kernel/Dockerfile "$KERNEL/plastron/"
# and what that script reads to know the board is on this kernel (its
# flavor's SOC)
cp /src/scripts/flavor.sh /src/buildroot/board/brick/brick.flavor "$KERNEL/plastron/"
# Its boot loader too (make brick-bootloader, committed): U-Boot and TF-A
# at their commits, with our patches
UBOOT_COMMIT=$(sed -n 's/^UBOOT_COMMIT=//p' /src/scripts/build-brick-bootloader.sh)
TFA_COMMIT=$(sed -n 's/^TFA_COMMIT=//p' /src/scripts/build-brick-bootloader.sh)
BOOT=$SOURCES/u-boot-brick
mkdir -p "$BOOT/plastron"
cp "/work/dl/u-boot-$UBOOT_COMMIT.tar.gz" "/work/dl/tf-a-$TFA_COMMIT.tar.gz" "$BOOT/"
cp -R /src/buildroot/board/brick/u-boot/. "$BOOT/plastron/"
cp /src/scripts/build-brick-bootloader.sh /src/docker/brick-boot/Dockerfile "$BOOT/plastron/"
# The closed parts are in neither the image nor these sources: the image
# links to them on the card's boot partition, where ZyperOS Installer
# puts each player's own copy. Their packages are marked not to be
# redistributed, so legal-info leaves their files out
cat > "$OUTPUT/legal-info/PROPRIETARY.txt" <<-EOF
	The $DEVICE_NAME needs two closed parts that are not ours. They are in
	neither its image nor these sources: the image only links to them in
	the card's boot partition (closed/), where ZyperOS Installer puts each
	player's own copy, fetched from where they are published:

	- Imagination Technologies' PowerVR DDK 1.11@5516664 userspace libraries
	  and firmware for the GE8300 GPU (OpenGL ES, EGL, the null window
	  system, rgx.fw.22.102.54.38), as Allwinner ships them for the A133,
	  under Imagination's own terms. Package pvr-ge8300.
	- XRadio's firmware for the XR829 Wi-Fi and Bluetooth chip
	  (boot_xr829.bin, fw_xr829.bin, sdd_xr829.bin, fw_xr829_bt.bin), with no
	  license stated. Package xr829-firmware.

	Both as Creality's Sonic Pad SDK has them (github.com/CrealityTech/
	sonic_pad_os at 7f37a7f), each checked against the sum plastron's build
	checks.
	EOF

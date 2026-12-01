# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set.
#
# U-Boot is built outside Buildroot (make bootloader) and committed, so
# legal-info has no source for it. Its source is the tarball it is built
# from plus our patches and config, which go in beside the rest.
UBOOT_VERSION=$(sed -n 's/^UBOOT_VERSION=//p' /src/scripts/build-bootloader.sh)
UBOOT=$SOURCES/u-boot-$UBOOT_VERSION
mkdir -p "$UBOOT"
cp "/work/dl/u-boot-$UBOOT_VERSION.tar.gz" "$UBOOT/"
cp -R /src/buildroot/board/px2/u-boot/. "$UBOOT/plastron/"
# Its BL31 is Rockchip's, a binary like the DDR init: no source to add

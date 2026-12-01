# What a release's sources carry of this board that Buildroot's legal-info
# cannot: what is built outside it. Sourced by scripts/release.sh, with
# SOURCES (legal-info/sources), DEVICE, DEVICE_NAME and OUTPUT set.
#
# The Smart Pro's system is the Brick's: the Brick's kernel, boot loader and
# closed parts' note (board/brick/release-sources.sh, which sets KERNEL and
# BOOT), then its own on top
. /src/buildroot/board/brick/release-sources.sh
# Its kernel is the Brick's with its own patches on top and its device tree
# (make smartpro-kernel)
mkdir -p "$KERNEL/plastron/smartpro"
cp -R /src/buildroot/board/smartpro/linux /src/buildroot/board/smartpro/dts "$KERNEL/plastron/smartpro/"
cp /src/scripts/make-smartpro-dts.py /src/buildroot/board/smartpro/smartpro.flavor "$KERNEL/plastron/smartpro/"
# Its boot loader the Brick's with its own patches (make smartpro-bootloader)
mkdir -p "$BOOT/plastron/smartpro"
cp -R /src/buildroot/board/smartpro/u-boot/. "$BOOT/plastron/smartpro/"

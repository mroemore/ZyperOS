#!/bin/sh
# The ports' part of a built system (board/zyperos/ports.config), for each
# board's post-build script that has it, the Pixel 2's and the Brick's:
#
#   sh ports-post-build.sh TARGET_DIR
#
# Each step only where the package it is for was built, so a system without
# ports passes through untouched.
set -eu
TARGET_DIR=${1:?usage: ports-post-build.sh TARGET_DIR}

# PortMaster's LOVE 11.5 runtime was linked against libtheora 1.1, whose
# decoder is libtheoradec.so.1. Buildroot's libtheora is 1.2.0, which renamed
# it libtheoradec.so.2 because its implementation changed, not its interface:
# every symbol keeps its version name, libtheoradec_1.0, which is what
# liblove-11.5.so asks for. So the old name points at the new library.
if [ -e "$TARGET_DIR/usr/lib/libtheoradec.so.2" ]; then
	ln -sf libtheoradec.so.2 "$TARGET_DIR/usr/lib/libtheoradec.so.1"
fi

# Python's parts nothing here runs (it is on the system for PortMaster,
# board/zyperos/ports.config): ensurepip, pip's installer with its own copy
# of pip (1.8 MB), and the turtle module and its demos, which draw with Tk,
# which the system has none of
for py in "$TARGET_DIR"/usr/lib/python3.*; do
	[ -d "$py" ] || continue
	rm -rf "$py/ensurepip" "$py/turtledemo" "$py/turtle.pyc" "$py/turtle.py"
done

# /roms, the folder every port script and PortMaster itself names
# (/roms/ports/PortMaster, ZyperOS's res/portmaster/control.txt): the card's
# Roms. The card is exFAT, which matches names without regard to case, so
# /roms/ports is the Ports shelf's Roms/Ports. A link in the image, as the
# squashfs root can make nothing at boot. Only on a system with bash, which
# the ports' part brings: a system without ports has no use for it.
if [ -e "$TARGET_DIR/bin/bash" ]; then
	ln -sfn mnt/SDCARD/Roms "$TARGET_DIR/roms"
fi

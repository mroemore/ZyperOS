#!/bin/sh
# The RG35XX SP's part of ZyperOS's card script: sourced by launch.sh
# (sd/zyperos/launch.sh) before anything else, never run. mk/payload.sh puts
# it beside launch.sh as ZyperOS/device.sh.
#
# The Pixel 2's system with what this board is: a built-in radio (RTL8821CS on
# SDIO, rtw88) and no Bluetooth, a USB-C port that is both charger and data,
# a panel that is not turned, and a d-pad with no sticks. Its payload carries
# zyhome and the updater (src/device/rg35xxsp_build.c), and nothing built for
# the Pixel 2's ports.

export USERDATA_PATH=$SDCARD/.userdata/rg35xxsp

HAS_PORTS=0        # port scripts are bash, and this image has none
HAS_PORTMASTER=0   # its files are in the Pixel 2's payload only
HAS_PORTKEYS=0     # not in its payload (src/device/rg35xxsp_build.c)
HAS_PORT_STILL=0   # a port's loading screen has nothing to hold here
HAS_PORT_TURN=0    # its panel is not turned
HAS_ZYHOME=1       # MENU+START held: zyhome knows its keys (tools/zyhome.c)
HAS_USBDRIVE=1     # Flash Drive: the image's usbdrive
HAS_OFF_PENDING=1  # its power-off has the Pixel 2's last step (plastron's lastoff)
# The equalizer over a port's sound sits on the same H616 dmix every program
# mixes into (plastron's /etc/asound.conf), and a USB-C DAC on "usb".
EQ_SLAVE=mixed
EQ_SLAVE_USB=usb

# The boot partition, read-only, for what ZyperOS Installer left there for a
# card's first start (launch.sh: your PICO-8)
device_boot_mount() {
	mkdir -p /tmp/zyperos-boot &&
		mount -t vfat -o ro,noatime,nosuid,nodev /dev/mmcblk0p1 /tmp/zyperos-boot 2> /dev/null &&
		BOOT_DIR=/tmp/zyperos-boot
}
device_boot_unmount() { umount /tmp/zyperos-boot 2> /dev/null; }

WIFI_DOWN="the radio did not come up"

# The radio is built in, so it is there at every start; what is not is whether
# it should be up (boot.env, read again, as ZyperOS rewrites it when the
# setting changes). Brought up once the splash ends, as on the Brick: loading
# the driver and firmware beside ZyperOS's startup made the shelf later, and
# a splash that never ends holds it 20 s at most.
radios_after_splash() {
	i=0
	while [ $i -lt 200 ] && pidof splash > /dev/null; do
		sleep 0.1
		i=$((i + 1))
	done
	[ "$WIFI" = 1 ] && wifi_on &
}
device_radios() { [ "$WIFI" = 1 ] && radios_after_splash; }

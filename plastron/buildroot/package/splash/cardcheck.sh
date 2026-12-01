# The card's check, for the boot screen: sourced by the start's datapart
# (board/px2/rootfs-overlay/etc/init.d/datapart, the Brick's beside it) on a
# start that finds the games partition not unmounted cleanly, around the
# fsck.exfat it runs then, and on no other start. The check itself is the
# datapart's, as it was; this only says how far it is, so the boot screen can
# show a check that takes minutes is moving (ZyperOS's DESIGN.md 11.20,
# "Checking the card").
#
#   cardcheck_begin DATA BOOT   before the check: the measure this kernel has,
#                               the games partition's serial, and what the
#                               card's last check measured, from BOOT
#   cardcheck_ask PID T0        the check started: tells the splash
#                               (CARDCHECK_ASK) its process, the measure, how
#                               much there was last time, and when it began
#   cardcheck_end RC T0 T1      after it: how much it measured, on the
#                               kernel's log, and kept on BOOT for the next
#
# WHAT IS MEASURED. fsck.exfat prints nothing until it is done, and its work
# is reading: every folder of the card, once from the card and again from
# memory each time two names in a folder share their 16-bit hash, when it
# looks the name up from the folder's start (exfatprogs 1.2.9, fsck.c's
# handle_duplicated_filename). With thousands of games in a folder that is
# nearly all of it. So the bytes it asks to read, rchar in /proc/PID/io,
# grow with the time it takes: measured on a computer with exfatprogs 1.2.9
# (2026-11-29), a folder of 20,000 files read 30 GB that way in 9.1 s,
# 25%, 50%, 75% and 90% of it at 25%, 50%, 75% and 90% of the time, where
# the bytes it read from the disk (read_bytes, or the partition's sectors)
# were 69%, 83%, 93% and 97% of theirs: those come early and say little.
# The same 20,000 files in 20 folders read 1.5 GB in 0.5 s, and both
# filesystems' headers (their clusters, their FAT, how full) are the same,
# so a card's first check has nothing fair to go by: it shows its time and
# no estimate. rchar needs the kernel's CONFIG_TASK_XACCT (the Pixel 2's,
# the R36S's and QEMU's have it); without it (the Brick's and the Smart
# Pro's) the CPU time the check has taken stands in, from /proc/PID/stat,
# which every kernel has: the long checks are the ones that work from
# memory, so their CPU time grows with their time too.
#
# The shell's own count, with the children it waited for in it, before and
# after: the check's total, read with builtins once it is done, whatever
# the splash saw of it.
#
# HOW MUCH THERE IS: what the card's last check measured, kept on the card's
# boot partition (CARDCHECK_NAME), the one place on the card that can be
# read before the games partition is checked. One line, for the games
# partition whose serial it names (the boot sector's VolumeSerialNumber,
# which a format gives anew) and the measure it was taken in, so another
# card, or the same card formatted again, or a handheld that measures the
# other way, never takes it. Kept after a check that finished (status 0 or
# 1); one cut short leaves the last.
#
# Builtins but for one od, and a mount and an umount of the boot partition
# each way (a remount where it is mounted already), all on this path only.
# The settings: CARDCHECK_ASK (the splash's file), CARDCHECK_PROC (/proc,
# and its mounts), CARDCHECK_MNT (where the boot partition is mounted when
# it is not already) and, for a check on a computer (ZyperOS's
# tools/cardcheck-check.sh), CARDCHECK_DIR: a folder that stands in for the
# boot partition, and CARDCHECK_KMSG for the kernel's log.

CARDCHECK_ASK=${CARDCHECK_ASK:-/tmp/splash-check}
CARDCHECK_PROC=${CARDCHECK_PROC:-/proc}
CARDCHECK_MNT=${CARDCHECK_MNT:-/run/cardcheck}
CARDCHECK_DIR=${CARDCHECK_DIR:-}
CARDCHECK_KMSG=${CARDCHECK_KMSG:-/dev/kmsg}
CARDCHECK_NAME=zyperos-card-check.txt

# The shell's count so far into cc_now: rchar, or its children's CPU time
# in the kernel's ticks (cutime and cstime, the 16th and 17th fields, which
# come after the name in brackets)
cardcheck_count() {
	local k v line
	cc_now=0
	if [ "$cc_measure" = rchar ]; then
		while read -r k v; do
			[ "$k" = rchar: ] && { cc_now=$v; break; }
		done < $CARDCHECK_PROC/$$/io
	elif read -r line < $CARDCHECK_PROC/$$/stat; then
		set -- ${line##*) }
		[ $# -ge 15 ] && cc_now=$(( ${14} + ${15} ))
	fi
}

# The boot partition at cc_dir, to read (ro) or to write (rw): 0 when it
# is. Where it is mounted already (the Brick's /boot, read-only, from its
# init.d/brick), there, made writable for a write and read-only again after,
# as System Update does (ZyperOS's update/slots.c); else mounted for this
# and let go
cardcheck_mount() {
	local dev dir type opts rest
	cc_dir=
	cc_how=
	if [ -n "$CARDCHECK_DIR" ]; then
		[ -d "$CARDCHECK_DIR" ] && cc_dir=$CARDCHECK_DIR
		return
	fi
	[ -n "$cc_boot" ] || return 1
	while read -r dev dir type opts rest; do
		[ "$dev" = "$cc_boot" ] || continue
		cc_dir=$dir
		case ,$opts, in
		*,ro,*) [ $1 = rw ] && mount -o remount,rw $dir 2> /dev/null && cc_how=remount || [ $1 = ro ] ||
			cc_dir= ;;
		esac
		[ -n "$cc_dir" ]
		return
	done < $CARDCHECK_PROC/mounts
	[ -b "$cc_boot" ] && mkdir -p $CARDCHECK_MNT &&
		mount -t vfat -o $1,noatime,nosuid,nodev,noexec "$cc_boot" $CARDCHECK_MNT 2> /dev/null || return 1
	cc_dir=$CARDCHECK_MNT
	cc_how=mount
}

cardcheck_umount() {
	case $cc_how in
	remount) mount -o remount,ro $cc_dir 2> /dev/null ;;
	mount)
		umount $CARDCHECK_MNT 2> /dev/null
		rmdir $CARDCHECK_MNT 2> /dev/null
		;;
	esac
	return 0
}

cardcheck_begin() {
	local line kv serial= measure= total=
	cc_boot=$2
	cc_expected=0
	cc_serial=
	if [ -r $CARDCHECK_PROC/$$/io ]; then cc_measure=rchar; else cc_measure=cpu; fi
	set -- $(od -An -tx4 -j100 -N4 "$1" 2> /dev/null)
	cc_serial=${1:-}
	if [ -n "$cc_serial" ] && cardcheck_mount ro; then
		if [ -r "$cc_dir/$CARDCHECK_NAME" ] && read -r line < "$cc_dir/$CARDCHECK_NAME"; then
			for kv in $line; do
				case $kv in
				serial=*) serial=${kv#serial=} ;;
				measure=*) measure=${kv#measure=} ;;
				total=*) total=${kv#total=} ;;
				esac
			done
			case $total in
			'' | *[!0-9]*) ;;
			*) [ "$serial" = "$cc_serial" ] && [ "$measure" = "$cc_measure" ] && [ "$total" -gt 0 ] &&
				cc_expected=$total ;;
			esac
		fi
		cardcheck_umount
	fi
	cardcheck_count
	cc_before=$cc_now
	return 0
}

cardcheck_ask() {
	echo "$1 $cc_measure $cc_expected $2" 2> /dev/null > $CARDCHECK_ASK
}

cardcheck_end() {
	local total secs=$(( ${3%%.*} - ${2%%.*} ))
	cardcheck_count
	total=$(( cc_now - cc_before ))
	echo "datapart: the check measured $total ($cc_measure) in ${secs} s; the card's last measured ${cc_expected:-0}" \
		2> /dev/null > $CARDCHECK_KMSG
	rm -f $CARDCHECK_ASK
	[ "$1" -le 1 ] && [ "$total" -gt 0 ] && [ -n "$cc_serial" ] || return 0
	cardcheck_mount rw || return 0
	echo "serial=$cc_serial measure=$cc_measure total=$total secs=$secs" > "$cc_dir/$CARDCHECK_NAME.new" &&
		mv "$cc_dir/$CARDCHECK_NAME.new" "$cc_dir/$CARDCHECK_NAME"
	cardcheck_umount
}

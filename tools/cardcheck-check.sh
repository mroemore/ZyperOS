#!/bin/sh
# make check-cardcheck: the card's check as the boot screen is told of it
# (plastron/buildroot/package/splash/cardcheck.sh, which each device's
# datapart sources around fsck.exfat), over a made-up /proc and a folder for
# the boot partition: the measure the kernel has (rchar, else the CPU time
# of the children waited for), the splash's line, the check's total from the
# shell's count before and after, and the total kept for the same games
# partition and measure only, after a check that finished. That the shell's
# count does take in the check's was measured on Linux with busybox ash and
# fsck.exfat 1.2.9 (see the file's head).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/cardcheck-check.XXXXXX")
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# A games partition's first sector: the serial at byte 100 (12 34 56 78)
part() {
	dd if=/dev/zero of="$T/part" bs=512 count=1 2> /dev/null
	printf "$1" | dd of="$T/part" bs=1 seek=100 conv=notrunc 2> /dev/null
}
# The shell's /proc: rchar N, or no io file and children's CPU time U S
io() { mkdir -p "$T/proc/$$"; printf 'rchar: %s\nwchar: 9\nsyscr: 3\n' "$1" > "$T/proc/$$/io"; }
stat() {
	mkdir -p "$T/proc/$$"
	rm -f "$T/proc/$$/io"
	echo "$$ (data part) x) S 1 1 0 0 -1 0 0 0 0 0 5 6 $1 $2 20 0 1 0 98 4000 100" > "$T/proc/$$/stat"
}
# One check: begin, the splash told, the count moved to $2 (io) or $2 $3
# (stat), end with status $1
check() {
	(
		CARDCHECK_PROC=$T/proc CARDCHECK_DIR=$T/boot CARDCHECK_ASK=$T/ask CARDCHECK_KMSG=$T/kmsg
		. "$ROOT/plastron/buildroot/package/splash/cardcheck.sh"
		cardcheck_begin "$T/part" /dev/null
		cardcheck_ask 4242 12.34
		cp "$T/ask" "$T/ask.seen"
		if [ $# -eq 2 ]; then io "$2"; else stat "$2" "$3"; fi
		cardcheck_end "$1" 12.34 140.9
	)
}
saved() { cat "$T/boot/zyperos-card-check.txt" 2> /dev/null; }
mkdir -p "$T/boot"

# A first check: no total yet, so none told; its total kept
part '\170\126\064\022'
io 1000
check 0 31000
[ "$(cat "$T/ask.seen")" = "4242 rchar 0 12.34" ] && ok "a first check: rchar, no total told" ||
	bad "first check's line: $(cat "$T/ask.seen")"
[ "$(saved)" = "serial=12345678 measure=rchar total=30000 secs=128" ] && ok "its total kept, 30000 in 128 s" ||
	bad "kept: $(saved)"
[ ! -e "$T/ask" ] && grep -q "measured 30000 (rchar) in 128 s" "$T/kmsg" && ok "the line gone, the total on the kernel's log" ||
	bad "after: ask $(ls "$T/ask" 2> /dev/null), log $(cat "$T/kmsg")"

# The next: the total told; one that stops short (status 4) keeps the last
io 5000
check 4 900000
[ "$(cat "$T/ask.seen")" = "4242 rchar 30000 12.34" ] && ok "the next check told the last total" ||
	bad "next check's line: $(cat "$T/ask.seen")"
[ "$(saved)" = "serial=12345678 measure=rchar total=30000 secs=128" ] && ok "a check with status 4 keeps the last total" ||
	bad "status 4 kept: $(saved)"

# Another games partition (formatted again: another serial): not its total
part '\001\002\003\004'
io 0
check 1 70
[ "$(cat "$T/ask.seen")" = "4242 rchar 0 12.34" ] && ok "another partition's serial: no total told" ||
	bad "other serial's line: $(cat "$T/ask.seen")"
[ "$(saved)" = "serial=04030201 measure=rchar total=70 secs=128" ] && ok "status 1 (repaired) keeps its own" ||
	bad "status 1 kept: $(saved)"

# A kernel with no rchar: the CPU time of the check, and not rchar's total
stat 3 4
check 0 300 18
[ "$(cat "$T/ask.seen")" = "4242 cpu 0 12.34" ] && ok "no /proc/PID/io: the CPU time, rchar's total not told" ||
	bad "cpu line: $(cat "$T/ask.seen")"
[ "$(saved)" = "serial=04030201 measure=cpu total=311 secs=128" ] && ok "its CPU time kept, 311 ticks" ||
	bad "cpu kept: $(saved)"
stat 0 0
check 0 1 1
[ "$(cat "$T/ask.seen")" = "4242 cpu 311 12.34" ] && ok "the next told it" || bad "cpu next: $(cat "$T/ask.seen")"

# A file that says something else is not taken
echo "serial=04030201 measure=cpu total=12x secs=1" > "$T/boot/zyperos-card-check.txt"
stat 0 0
check 4 1 1
[ "$(cat "$T/ask.seen")" = "4242 cpu 0 12.34" ] && ok "a total that is no number not told" ||
	bad "garbage: $(cat "$T/ask.seen")"
rm -f "$T/boot/zyperos-card-check.txt"
check 4 1 1
[ "$(cat "$T/ask.seen")" = "4242 cpu 0 12.34" ] && ok "no file, no total" || bad "no file: $(cat "$T/ask.seen")"

# The boot partition mounted already (the Brick's /boot): read and written
# there; mounted read-only and not made writable, read and nothing written
mount1() {
	(
		CARDCHECK_PROC=$T/proc CARDCHECK_ASK=$T/ask CARDCHECK_KMSG=$T/kmsg CARDCHECK_MNT=$T/mnt
		. "$ROOT/plastron/buildroot/package/splash/cardcheck.sh"
		cardcheck_begin "$T/part" /dev/fakeboot
		cardcheck_ask 4242 12.34
		cp "$T/ask" "$T/ask.seen"
		io 900
		cardcheck_end 0 12.34 20.0
	)
}
mkdir -p "$T/boot2"
echo "serial=04030201 measure=rchar total=777 secs=9" > "$T/boot2/zyperos-card-check.txt"
printf '/dev/root / squashfs ro 0 0\n/dev/fakeboot %s vfat rw,noatime 0 0\n' "$T/boot2" > "$T/proc/mounts"
io 0
mount1
[ "$(cat "$T/ask.seen")" = "4242 rchar 777 12.34" ] && [ "$(cat "$T/boot2/zyperos-card-check.txt")" = \
	"serial=04030201 measure=rchar total=900 secs=8" ] && [ ! -e "$T/mnt" ] &&
	ok "mounted already: read and kept where it is" || bad "mounted already: $(cat "$T/ask.seen"), $(cat "$T/boot2/zyperos-card-check.txt")"
printf '/dev/fakeboot %s vfat ro,noatime 0 0\n' "$T/boot2" > "$T/proc/mounts"
io 0
mount1
[ "$(cat "$T/ask.seen")" = "4242 rchar 900 12.34" ] && [ "$(cat "$T/boot2/zyperos-card-check.txt")" = \
	"serial=04030201 measure=rchar total=900 secs=8" ] && ok "mounted read-only, not made writable: read, nothing written" ||
	bad "read-only: $(cat "$T/ask.seen"), $(cat "$T/boot2/zyperos-card-check.txt")"

# No boot partition to keep it on: told nothing, kept nothing, no error
(
	CARDCHECK_PROC=$T/proc CARDCHECK_DIR=$T/none CARDCHECK_ASK=$T/ask CARDCHECK_KMSG=$T/kmsg
	. "$ROOT/plastron/buildroot/package/splash/cardcheck.sh"
	cardcheck_begin "$T/part" /dev/null && cardcheck_ask 7 1.0 && cardcheck_end 0 1.0 2.0
) && [ ! -e "$T/none" ] && ok "no boot partition: the check goes on, nothing kept" || bad "no boot partition"

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-cardcheck: $fails failed"
	exit 1
fi
echo "check-cardcheck: all passed"

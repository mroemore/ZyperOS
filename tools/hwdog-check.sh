#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# plastron's hwdog (package/hwdog), against a plain file for /dev/watchdog
# and one for the kernel's log: from init's first line it is in the
# background at once, armed, and at a shutdown's TERM it stops the watchdog
# (the magic close, a "V") and says so; with no device it says so and ends;
# zytest=hang holds init and never opens the device; zytest=stall arms it and
# never pets it. And the launcher's heartbeat (ZyperOS's src/wdog.h), with
# short times: one that changes is left alone, as is none, or one that goes
# away (the launcher ended on purpose); one that stands still gets sysrq w,
# said, and no more petting, which a TERM no longer undoes. The ioctls fail
# on a plain file, so the petting itself is the device's to show
# (docs/building.md). Linux only: linux/watchdog.h.
set -u
if [ "$(uname -s)" != Linux ]; then
	echo "skipped: hwdog builds on Linux (check-linux, CI)"
	exit 0
fi
T=$(mktemp -d "${TMPDIR:-/tmp}/hwdog-check.XXXXXX")
pids=
trap 'for p in $pids; do kill -9 $p 2> /dev/null; done; rm -rf "$T"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -DHWDOG_CHECK -o "$T/hwdog" \
	plastron/buildroot/package/hwdog/src/hwdog.c || exit 1
# Never the computer's own heartbeat or sysrq, in any case below
export HWDOG_BEAT="$T/no-beat" HWDOG_SYSRQ="$T/sysrq"
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
said() { grep -q "$1" "$T/kmsg" 2> /dev/null; }
# The daemon's pid, by the files it was given (its parent has gone)
daemon() {
	for p in /proc/[0-9]*; do
		tr '\0' '\n' < "$p/environ" 2> /dev/null | grep -q "^HWDOG_DEVICE=$T/$1\$" && echo "${p#/proc/}"
	done
}
wait_for() { i=0; while [ $i -lt 40 ] && ! said "$1"; do sleep 0.05; i=$((i + 1)); done; said "$1"; }

echo "from init's first line, with a device"
: > "$T/dev"; : > "$T/kmsg"
t0=$(date +%s)
HWDOG_DEVICE=$T/dev HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
rc=$?
[ $rc = 0 ] && [ $(( $(date +%s) - t0 )) -le 1 ] && ok "init goes on at once" || bad "init waited, or $rc"
wait_for "hwdog: $T/dev armed" && ok "armed, said in the kernel's log" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev)
pids="$pids $p"
[ -n "$p" ] && ok "in the background ($p)" || bad "no daemon left"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && ok "a shutdown's TERM: stopped, said" || bad "no stop said"
[ "$(cat "$T/dev")" = V ] && ok "the magic close: a V" || bad "the device got \"$(cat "$T/dev")\", not V"
sleep 0.1
[ -n "$p" ] && [ ! -d /proc/$p ] && ok "and it ended" || bad "it is still there"

echo "no device"
: > "$T/kmsg"
HWDOG_DEVICE=$T/none HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
wait_for "hwdog: no $T/none" && ok "said, nothing to pet" || bad "nothing said: $(cat "$T/kmsg")"
sleep 0.1
[ -z "$(daemon none)" ] && ok "and nothing left running" || bad "a daemon left with no device"

echo "zytest=hang: init held, the device never opened"
: > "$T/dev2"; : > "$T/kmsg"
zytest=hang HWDOG_DEVICE=$T/dev2 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b &
h=$!
pids="$pids $h"
sleep 0.5
[ -d /proc/$h ] && ok "init still held after 0.5 s" || bad "init went on"
said "zytest=hang: init held here" && ok "said" || bad "not said"
[ ! -s "$T/dev2" ] && ! said "armed" && ok "the device never opened" || bad "the device was used"
kill -9 $h 2> /dev/null

echo "zytest=stall: armed, never petted"
: > "$T/dev3"; : > "$T/kmsg"
zytest=stall HWDOG_DEVICE=$T/dev3 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
wait_for "zytest=stall: never petted" && said "armed" && ok "armed and said never petted" ||
	bad "not said: $(cat "$T/kmsg")"
pids="$pids $(daemon dev3)"

# Up to $2 tenths of a second for $1 in the kernel's log
wait_long() { i=0; while [ $i -lt "$2" ] && ! said "$1"; do sleep 0.1; i=$((i + 1)); done; said "$1"; }
beat() { printf '%010d\n' "$1" > "$T/beat"; }
# Beats every half second for $1 half seconds
beating() { b=1; while [ $b -le "$1" ]; do beat $b; sleep 0.5; b=$((b + 1)); done; }
STUCK="the launcher's heartbeat has not changed for 3 s"

echo "the launcher's heartbeat (petted every 1 s, 3 s unchanged is stuck)"
: > "$T/dev4"; : > "$T/kmsg"; : > "$T/sysrq"; beat 0
HWDOG_DEVICE=$T/dev4 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/beat HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev4 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev4)
pids="$pids $p"
beating 10
wait_for "watching the launcher's heartbeat, $T/beat" && ok "watching it, said once" || bad "not said"
! said "$STUCK" && [ ! -s "$T/sysrq" ] && ok "a heartbeat that changes for 5 s: petted on" ||
	bad "a heartbeat that changes taken for a stuck launcher"
wait_long "$STUCK" 70 && ok "one that stands still: said" || bad "one that stands still, nothing said: $(cat "$T/kmsg")"
[ "$(cat "$T/sysrq")" = w ] && ok "the blocked tasks asked for (sysrq w)" || bad "sysrq got \"$(cat "$T/sysrq")\", not w"
said "no longer petted" && ok "no more petting, said" || bad "the petting's end not said"
[ -n "$p" ] && kill -TERM $p
sleep 0.5
[ -n "$p" ] && [ -d /proc/$p ] && [ ! -s "$T/dev4" ] && ! said "stopped at the shutdown" &&
	ok "a TERM after it: still there, no magic close" || bad "a TERM after it stopped the watchdog"
[ -n "$p" ] && kill -9 $p 2> /dev/null

echo "the launcher ended on purpose: its heartbeat gone"
: > "$T/dev5"; : > "$T/kmsg"; : > "$T/sysrq"; beat 0
HWDOG_DEVICE=$T/dev5 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/beat HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev5 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev5)
pids="$pids $p"
beating 4
rm -f "$T/beat"
sleep 5
! said "$STUCK" && [ ! -s "$T/sysrq" ] && ok "no file for 5 s: petted on" || bad "no file taken for a stuck launcher"
beat 1
sleep 2
beat 2
sleep 2
! said "$STUCK" && ok "a new launcher's file: its count starts afresh" || bad "a new file judged by the old one's time"
rm -f "$T/beat"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && [ "$(cat "$T/dev5")" = V ] && ok "then a shutdown's TERM: the magic close" ||
	bad "no magic close after the heartbeat went"

echo "no heartbeat at all (a launcher from before it, a port)"
: > "$T/dev6"; : > "$T/kmsg"; : > "$T/sysrq"
HWDOG_DEVICE=$T/dev6 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/none HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev6 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev6)
pids="$pids $p"
sleep 5
! said "$STUCK" && ! said "watching" && [ ! -s "$T/sysrq" ] && ok "5 s with none: petted on, nothing said" ||
	bad "no heartbeat taken for a stuck launcher"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && ok "and stopped at a shutdown" || bad "not stopped"

[ "$fails" = 0 ] && echo "ok: hwdog arms the watchdog at once, stops it at a shutdown, its two tests, and the launcher's heartbeat" && exit 0
exit 1

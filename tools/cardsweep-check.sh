#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# launch.sh's sweep of a computer's files (card_sweep, sd/zyperos/launch.sh),
# lifted out of the script and run by sh on a card in a scratch folder:
#
#   1. a card with no mark (one ZyperOS Installer just wrote): the ._ files,
#      .DS_Store, Thumbs.db and desktop.ini go, in Roms/ and its .media/,
#      Saves/ and Bios/, with the macOS folders at the top and System Volume
#      Information; games, a folder named ._ and what is in .userdata and
#      .cheevos stay; the mark is left, and the log says so.
#   2. the mark there and no computer's folder: nothing walked, a ._ file
#      stays.
#   3. a Mac had it (.fseventsd back), then Windows (System Volume
#      Information back): swept each time.
#   4. Computer Connected > USB Drive takes the mark away before usbdrive.
D=${TMPDIR:-/tmp}/zyperos-cardsweep-check.$$
trap 'rm -rf "$D"' EXIT
fails=0
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
L=sd/zyperos/launch.sh

mkdir -p "$D"
{
	echo "SDCARD='$D/card'"
	echo "SHARED_USERDATA_PATH='$D/card/.userdata/shared'"
	echo "LOG='$D/log'"
	echo 'now_s() { NOW=0; }'
	sed -n -e '/^SWEPT=/p' -e '/^card_sweep() {$/,/^}$/p' "$L"
	echo card_sweep
} > "$D/sweep.sh"
grep -q '^card_sweep$' "$D/sweep.sh" && grep -q '^SWEPT=' "$D/sweep.sh" &&
	grep -q 'find ' "$D/sweep.sh" || { echo "FAIL: no card_sweep or SWEPT in $L"; exit 1; }

card() {
	rm -rf "$D/card" "$D/log"
	mkdir -p "$D/card/Roms/GBA/.media" "$D/card/Roms/GBA/.cheevos/badges" \
	         "$D/card/Roms/GBA/._dir" "$D/card/Saves/GBA" "$D/card/Bios" \
	         "$D/card/.userdata/shared/.zyperos/GBA" "$D/card/.userdata/pixel2"
	for f in Roms/GBA/game.gba Roms/GBA/._game.gba "Roms/GBA/._a game.gba" \
	         Roms/GBA/.DS_Store Roms/GBA/.media/game.png Roms/GBA/.media/._game.png \
	         Roms/GBA/.cheevos/badges/1.png Roms/GBA/.cheevos/badges/._1.png \
	         Saves/GBA/game.srm Saves/GBA/._game.srm Saves/Thumbs.db Bios/desktop.ini \
	         Bios/_bios.bin .userdata/shared/.zyperos/GBA/._game.state \
	         .userdata/pixel2/._zyperos.db ._Roms; do
		: > "$D/card/$f"
	done
}
sweep() { sh "$D/sweep.sh" || fail "card_sweep failed"; }
gone() { for f; do [ ! -e "$D/card/$f" ] || fail "$f is still there"; done; }
kept() { for f; do [ -e "$D/card/$f" ] || fail "$f was taken"; done; }

# 1. A card with no mark
card
for d in .fseventsd/x .Spotlight-V100/x .Trashes/501/x .TemporaryItems/x \
         "System Volume Information/WPSettings.dat"; do
	mkdir -p "$D/card/${d%/*}"; : > "$D/card/$d"
done
sweep
gone Roms/GBA/._game.gba "Roms/GBA/._a game.gba" Roms/GBA/.DS_Store \
     Roms/GBA/.media/._game.png Saves/GBA/._game.srm Saves/Thumbs.db Bios/desktop.ini \
     ._Roms .fseventsd .Spotlight-V100 .Trashes .TemporaryItems "System Volume Information"
kept Roms/GBA/game.gba Roms/GBA/.media/game.png Roms/GBA/._dir Saves/GBA/game.srm \
     Bios/_bios.bin Roms/GBA/.cheevos/badges/1.png Roms/GBA/.cheevos/badges/._1.png \
     .userdata/shared/.zyperos/GBA/._game.state .userdata/pixel2/._zyperos.db \
     .userdata/shared/swept
grep -q '^launch: swept the card for a computer' "$D/log" 2> /dev/null ||
	fail "the log has no sweep line: $(cat "$D/log" 2> /dev/null)"

# 2. The mark there, no computer since: nothing walked
: > "$D/card/Roms/GBA/._game.gba"
rm -f "$D/log"
sweep
kept Roms/GBA/._game.gba
[ ! -e "$D/log" ] || fail "swept with the mark there and no computer's folder"

# 3. A Mac had it, then Windows
for d in .fseventsd "System Volume Information"; do
	mkdir -p "$D/card/$d"
	: > "$D/card/Roms/GBA/._game.gba"
	rm -f "$D/log"
	sweep
	gone Roms/GBA/._game.gba "$d"
	grep -q "($d)" "$D/log" 2> /dev/null || fail "no sweep after $d"
done

# 4. USB Drive takes the mark away, before the card is the computer's
rm_at=$(grep -n 'rm -f "$SWEPT"' "$L" | cut -d: -f1)
exec_at=$(grep -n 'exec /usr/sbin/usbdrive' "$L" | cut -d: -f1)
[ -n "$rm_at" ] && [ -n "$exec_at" ] && [ "$rm_at" -lt "$exec_at" ] ||
	fail "USB Drive does not take SWEPT away before usbdrive"

if [ $fails -gt 0 ]; then
	echo "cardsweep: $fails failure(s)"
	exit 1
fi
echo "cardsweep: a computer's files swept only after a computer, outside .userdata and .cheevos"

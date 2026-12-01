#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The in-game menu's Controls page, and the home's systems in A to Z order,
# drawn by the host launcher (My picks, 2026-11-06,
# docs/design/mock/controls-lab.html):
#
#     make check-controls-shots
#
# Every page of a few systems' Controls is drawn in both themes, over a
# paused game, and each must sit still: a list with no cursor that does not
# fit its panel scrolls itself (menu_draw), which is wrong for a page read a
# button at a time. tools/controls-check.c holds the rows to four a page;
# this is the picture that says four is what fits. The pages differ from one
# another, the themes differ, and the in-game menu has its Controls row.
#
# Then the order: a new card's home is A to Z, MENU > System Order turns it
# to systems.cfg's (release dates) and back, read from the launcher's own
# scan lines.
set -u

D=build-native/controls-shots-check
BIN=build-native/zyperos

if ! pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then
	echo "skipped: no SDL2 here to build the launcher with"
	exit 0
fi
if [ ! -x "$BIN" ]; then
	echo "FAIL no $BIN: make native first" >&2
	exit 1
fi

rm -rf "$D"
mkdir -p "$D/root" "$D/userdata" "$D/shared" || exit 1
cp config/systems.cfg "$D/root/systems.cfg" || exit 1
for g in "Genesis/Sonic the Hedgehog 2.md" "Nintendo 64/Mario Kart 64.z64" \
         "Nintendo DS/Mario Kart DS.nds" "NES/Zelda no Densetsu.fds" \
         "Neo Geo Pocket Color/Metal Slug.ngc" "Game Boy/Tetris.gb" \
         "PlayStation/Ridge Racer.chd" "PICO-8/Celeste.p8"; do
	mkdir -p "$D/Roms/$(dirname "$g")" || exit 1
	: >"$D/Roms/$g" || exit 1
done
# The made-up ports (port.json, keymaps, READMEs) on the Ports shelf, for
# their pages here and in the fit test below
cp -R tools/fixtures/ports "$D/Roms/Ports" || exit 1
: >"$D/log"

run() {
	ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
	SDL_AUDIODRIVER=dummy \
	ZYPEROS_ROOT="$D/root" ZYPEROS_CARD="$D" ZYPEROS_ROMS="$D/Roms" \
	ZYPEROS_USERDATA="$D/userdata" ZYPEROS_SHARED="${SHARED:-$D/shared}" ZYPEROS_WEB="$D" \
	ZYPEROS_FONT=res/fonts/menu.ttf "$BIN" "$@"
}

fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }

shot() {
	name=$1
	shift
	run --shot "$D/$name.png" "$@" --status "20:41 24h wifi=3 batt=80" >>"$D/log" 2>&1
	[ -s "$D/$name.png" ] || fail "$name: the shot was not written (see $D/log)"
}

same()  { cmp -s "$D/$2.png" "$D/$3.png" || fail "$1 ($D/$2.png against $D/$3.png)"; }
other() { cmp -s "$D/$2.png" "$D/$3.png" && fail "$1 ($D/$2.png is $D/$3.png)"; }
# The same pixels in the screen's left edge, outside every panel (x 0 to 7,
# y 100 to 699): the same backdrop under two panels. With Pillow, which make
# passes as PYIMG; without it, said and not judged.
edge() {
	if [ -z "${PYIMG:-}" ]; then
		echo "  (no Python with Pillow: $1 not judged)"
		return
	fi
	"$PYIMG" -c 'import sys
from PIL import Image
a, b = (Image.open(p).convert("RGB").crop((0, 100, 8, 700)).tobytes() for p in sys.argv[1:3])
sys.exit(a != b)' "$D/$2.png" "$D/$3.png" || fail "$1 ($D/$2.png against $D/$3.png, the left edge)"
}

# How many pixels of the lit key's lime (#bef23c, both themes) are in the
# Controls tab's handheld column (x 60 to 319, y 220 to 649), or -1 without
# Pillow, where it is said and not judged
lime() {
	if [ -z "${PYIMG:-}" ]; then echo -1; return; fi
	"$PYIMG" -c 'import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert("RGB").crop((60, 220, 320, 650))
print(sum(1 for r, g, b in im.getdata() if abs(r - 190) < 30 and abs(g - 242) < 30 and abs(b - 60) < 40))' "$D/$1.png"
}

echo "the in-game Controls pages, still, each its own"
# tag:pages - Genesis's buttons, then Hotkeys and In a game; the Nintendo 64
# and the DS a page of their own between (C buttons, two screens); the
# PlayStation's buttons two pages, its faces drawn as their shapes
for sp in MD:3 N64:4 NDS:4 NES:3 NGPC:3 PS1:4 PICO8:3; do
	tag=${sp%:*}
	pages=${sp#*:}
	for th in light dark; do
		p=0
		while [ "$p" -lt "$pages" ]; do
			shot "$tag-$p-$th" --theme "$th" --screen games --gamecontrols "$p" "$tag"
			# the rows are the same in both themes, so one is enough to
			# say whether they fit
			if [ "$th" = light ]; then
				shot "$tag-$p-later" --theme "$th" --screen games \
				     --gamecontrols "$p" "$tag" --shot-at 4000
				same "$tag page $p moves by itself" "$tag-$p-$th" "$tag-$p-later"
			fi
			if [ "$p" -gt 0 ]; then
				other "$tag page $p ($th) is page $((p - 1))" "$tag-$p-$th" "$tag-$((p - 1))-$th"
			fi
			p=$((p + 1))
		done
		# past the last page is the first, as Left/Right comes round
		shot "$tag-past-$th" --theme "$th" --screen games --gamecontrols "$pages" "$tag"
		same "$tag: a page past the end is the first ($th)" "$tag-past-$th" "$tag-0-$th"
	done
	other "$tag: the themes are the same picture" "$tag-0-light" "$tag-0-dark"
done
# The Pixel 2's brightness is MENU with the volume keys, and its page says so
shot "MD-2-pixel" --theme light --screen games --gamecontrols 2 MD --fn-volume
other "In a game names the Pixel 2's brightness keys" "MD-2-pixel" "MD-2-light"

echo "a port's Controls pages, each its own"
# Star Farm (tools/fixtures/ports): its README's words, two pages of keys,
# In a game, About. The shelf opens on it, the only port on it for these
# (the others back for the fit test); About is prose and may scroll, so it
# alone is not held still
mkdir -p "$D/aside" && mv "$D/Roms/Ports/Lone Key.sh" "$D/Roms/Ports/lonekey" "$D/Roms/Ports/Odd Keys.sh" \
	"$D/Roms/Ports/oddkeys" \
	"$D/Roms/Ports/Plain.sh" "$D/aside/" || exit 1
port_shot() { shot "$@"; }
p=0
while [ "$p" -lt 5 ]; do
	port_shot "port-$p" --theme light --screen games --gamecontrols "$p" PRT
	if [ "$p" -lt 4 ]; then
		port_shot "port-$p-later" --theme light --screen games --gamecontrols "$p" PRT --shot-at 4000
		same "port page $p moves by itself" "port-$p" "port-$p-later"
	fi
	[ "$p" -gt 0 ] && other "port page $p is page $((p - 1))" "port-$p" "port-$((p - 1))"
	p=$((p + 1))
done
port_shot "port-past" --theme light --screen games --gamecontrols 5 PRT
same "a port: a page past the end is the first" "port-past" "port-0"
mv "$D/aside/"* "$D/Roms/Ports/" || exit 1

echo "every Controls page fits the panel, measured with the font"
# Width and height, on both devices: the home's six and every system's in
# systems.cfg (an .fds game too), each heading beside its page count. A row
# too wide is cut or slides, a page too tall scrolls itself. Found on the
# Pixel 2, 2026-11-06: "START/SELECT  Right/Left soft key"; and the home's
# In MP4, Anywhere and the Pixel 2's On the shelf, five rows over a footer.
run --shot "$D/fit.png" --theme light --controls-fit >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
if grep -q '^CONTROLS-FIT:' "$D/one.log"; then
	grep '^CONTROLS-FIT:' "$D/one.log" | sed 's/^/  FAIL /'
	fails=$((fails + 1))
fi
measured=$(sed -n 's/^controls-fit: \([0-9]*\) pages measured.*/\1/p' "$D/one.log")
[ "${measured:-0}" -gt 150 ] || fail "the fit test measured ${measured:-no} pages"

echo "the Controls tab's handheld stays in its kept box, every pose and turn"
# ctlscr_box_check: each row's pose, every frame of the turn from one row's
# to another's and of coming in with the rows, measured against the box the
# texture it is kept in covers (a box too small cuts the figure off)
run --shot "$D/box.png" --theme light --handheld-box tab >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
if grep -q '^HANDHELD-BOX:' "$D/one.log"; then
	grep '^HANDHELD-BOX:' "$D/one.log" | head -5 | sed 's/^/  FAIL /'
	fails=$((fails + 1))
fi
measured=$(sed -n 's/^handheld-box: \([0-9]*\) poses of the Controls tab.*/\1/p' "$D/one.log")
[ "${measured:-0}" -gt 10000 ] || fail "the box check measured ${measured:-no} poses of the Controls tab"
# ...and the Brick's, in its own box, its shoulders turning it round to its back
run --shot "$D/box.png" --theme light --device brick --handheld-box tab >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
if grep -q '^HANDHELD-BOX:' "$D/one.log"; then
	grep '^HANDHELD-BOX:' "$D/one.log" | head -5 | sed 's/^/  FAIL (brick) /'
	fails=$((fails + 1))
fi
measured=$(sed -n 's/^handheld-box: \([0-9]*\) poses of the Controls tab.*/\1/p' "$D/one.log")
[ "${measured:-0}" -gt 10000 ] || fail "the box check measured ${measured:-no} poses of the Brick's Controls tab"
# ...and the Smart Pro's, wide and low in the same column
run --shot "$D/box.png" --theme light --device smartpro --handheld-box tab >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
if grep -q '^HANDHELD-BOX:' "$D/one.log"; then
	grep '^HANDHELD-BOX:' "$D/one.log" | head -5 | sed 's/^/  FAIL (smartpro) /'
	fails=$((fails + 1))
fi
measured=$(sed -n 's/^handheld-box: \([0-9]*\) poses of the Controls tab.*/\1/p' "$D/one.log")
[ "${measured:-0}" -gt 10000 ] || fail "the box check measured ${measured:-no} poses of the Smart Pro's Controls tab"

echo "the home's Controls pages, each its own"
for th in light dark; do
	p=0
	while [ "$p" -lt 6 ]; do
		shot "home-$p-$th" --theme "$th" --screen games --controls "$p"
		[ "$p" -gt 0 ] && other "home page $p ($th) is page $((p - 1))" "home-$p-$th" "home-$((p - 1))-$th"
		p=$((p + 1))
	done
done

echo "the in-game menu is in tabs: Game, Display, Controls and Achievements, MENU's tab row"
# Quick Slot after Load on the Game tab, Display and Shader on the Display tab,
# and the Controls tab (its rows come with the remap screen) drawn empty
for th in light dark; do
	shot "gamemenu-$th" --theme "$th" --screen games --gamemenu 3 --gm-tab 0
	shot "gamemenu-display-$th" --theme "$th" --screen games --gamemenu 0 --gm-tab 1
	shot "gamemenu-shader-$th" --theme "$th" --screen games --gamemenu 1 --gm-tab 1
	shot "gamemenu-controls-$th" --theme "$th" --screen games --gamemenu 0 --gm-tab 2
	other "$th: the Game tab is not the Display tab" "gamemenu-$th" "gamemenu-display-$th"
	other "$th: Shader is not Display" "gamemenu-shader-$th" "gamemenu-display-$th"
	other "$th: the Controls tab is not the Display tab" "gamemenu-controls-$th" "gamemenu-display-$th"
done

echo "the in-game Display row says the mode the game plays in, on Favorites too"
# A Game Boy game played from Favorites, the Game Boy set to integer (Sharp
# Pixels since 1.0.6): the row
# is the game's system's mode, the one launch sent and Left and Right change
# (gm_cycle_display), never the Favorites shelf's own, which nothing sets.
# Before 1.0.6 it read Stretch there whatever the mode. A card of its own,
# so Favorites is not on every other shot here; sqlite3 plants the rows.
if command -v sqlite3 >/dev/null; then
	F="$D/fav"
	mkdir -p "$F/root" "$F/userdata" "$F/shared" "$F/Roms/Game Boy" || exit 1
	cp config/systems.cfg "$F/root/systems.cfg" || exit 1
	: >"$F/Roms/Game Boy/Tetris.gb" || exit 1
	frun() {
		ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
		SDL_AUDIODRIVER=dummy \
		ZYPEROS_ROOT="$F/root" ZYPEROS_CARD="$F" ZYPEROS_ROMS="$F/Roms" \
		ZYPEROS_USERDATA="$F/userdata" ZYPEROS_SHARED="$F/shared" ZYPEROS_WEB="$F" \
		ZYPEROS_FONT=res/fonts/menu.ttf "$BIN" "$@" --status "20:41 24h wifi=3 batt=80"
	}
	frun --shot "$F/first.png" --theme light >"$F/one.log" 2>&1
	TAB=$(printf '\t')
	sqlite3 "$F/shared/.zyperos/library.db" \
		"INSERT OR REPLACE INTO settings(key,value) VALUES ('fav.GB${TAB}Tetris.gb','1')" &&
	sqlite3 "$F/userdata/zyperos.db" \
		"INSERT OR REPLACE INTO settings(key,value) VALUES ('display.GB','integer')" ||
		fail "could not plant the favorite and the Game Boy's mode"
	frun --shot "$F/gm-fav.png" --theme light --screen games --gamemenu 0 --gm-tab 1 >"$F/one.log" 2>&1
	cat "$F/one.log" >>"$D/log"
	grep -q "^scan: Favorites" "$F/one.log" || fail "the favorite's card has no Favorites shelf (see $D/log)"
	grep -q "^fit: drawn: Sharp Pixels$" "$F/one.log" ||
		fail "over a favorite, Display does not say the Game Boy's Sharp Pixels (integer) ($F/gm-fav.png)"
	grep -q "^fit: drawn: Full Screen$" "$F/one.log" &&
		fail "over a favorite, Display says Favorites' Full Screen (stretch) ($F/gm-fav.png)"
else
	echo "  (no sqlite3: the Display row over a favorite not judged)"
fi

echo "the Controls tab: its rows beside the handheld, in both themes, still"
# The PlayStation's game (the shelf on it, ZyperOS/.last): the tab at rest
# and later the same picture; the cursor on D-pad as Stick lights the
# d-pad, and the handheld leans left; Y leans it right, SELECT front; L1 and
# R2 lean it to their side and tilt it back to show the top, still once
# there; a swap of Y and B (two Lefts on Y) colors both values and lights
# both keys; A on Y opens its choices; the Hotkeys row's page; and a
# Nintendo 64 game's tab, with its Pak and SELECT held for the C buttons
printf 'PS1\nRidge Racer.chd\n' >"$D/root/.last"
for th in light dark; do
	shot "ctltab-$th" --theme "$th" --screen games --gamemenu 0 --gm-tab 2
	shot "ctltab-later-$th" --theme "$th" --screen games --gamemenu 0 --gm-tab 2 --shot-at 4000
	same "$th: the Controls tab sits still" "ctltab-$th" "ctltab-later-$th"
	other "$th: a PlayStation game's Controls tab is its own" "ctltab-$th" "gamemenu-controls-$th"
	shot "ctltab-stick-$th" --theme "$th" --screen games --gamemenu 1 --gm-tab 2
	other "$th: D-pad as Stick is its own row, its key lit" "ctltab-stick-$th" "ctltab-$th"
	shot "ctltab-y-$th" --theme "$th" --screen games --gamemenu 5 --gm-tab 2
	# the handheld leans toward the side of the keys the row lights (ct_lean):
	# the d-pad's row, a right-side key's row (Y) and SELECT's differ
	shot "ctltab-select-$th" --theme "$th" --screen games --gamemenu 11 --gm-tab 2
	other "$th: a left row and a right row lean the handheld apart" "ctltab-stick-$th" "ctltab-y-$th"
	other "$th: SELECT (front) is not Y (leaning right)" "ctltab-select-$th" "ctltab-y-$th"
	other "$th: SELECT (front) is not D-pad as Stick (leaning left)" "ctltab-select-$th" "ctltab-stick-$th"
	# a shoulder's row leans the handheld its way and tilts it to show the
	# top: L1 is not the d-pad's lean, R2 not Y's, neither the front
	shot "ctltab-l1-$th" --theme "$th" --screen games --gamemenu 6 --gm-tab 2
	shot "ctltab-r2-$th" --theme "$th" --screen games --gamemenu 9 --gm-tab 2
	shot "ctltab-r2-later-$th" --theme "$th" --screen games --gamemenu 9 --gm-tab 2 --shot-at 4000
	other "$th: L1 (tilted, leaning left) is not D-pad as Stick (level, further left)" "ctltab-l1-$th" "ctltab-stick-$th"
	other "$th: R2 (tilted, leaning right) is not Y (level, leaning right)" "ctltab-r2-$th" "ctltab-y-$th"
	other "$th: L1 (leaning left) is not R2 (leaning right)" "ctltab-l1-$th" "ctltab-r2-$th"
	other "$th: L1 (tilted) is not SELECT (front)" "ctltab-l1-$th" "ctltab-select-$th"
	other "$th: R2 (tilted) is not SELECT (front)" "ctltab-r2-$th" "ctltab-select-$th"
	same "$th: the tilted handheld sits still" "ctltab-r2-$th" "ctltab-r2-later-$th"
	# Each device draws its own (src/ctltab_screen.c): the Brick's profile
	# its own handheld, the d-pad's row lighting its d-pad, its shoulder rows
	# turning it round to its back, where its ledge is
	shot "ctltab-stick-brick-$th" --theme "$th" --screen games --gamemenu 1 --gm-tab 2 --device brick
	shot "ctltab-l1-brick-$th" --theme "$th" --screen games --gamemenu 6 --gm-tab 2 --device brick
	shot "ctltab-r2-brick-$th" --theme "$th" --screen games --gamemenu 9 --gm-tab 2 --device brick
	other "$th: the Brick's handheld is not the Pixel 2's" "ctltab-stick-brick-$th" "ctltab-stick-$th"
	other "$th: the Brick's L1 (its back) is not its d-pad's row (its front)" "ctltab-l1-brick-$th" "ctltab-stick-brick-$th"
	other "$th: the Brick's L1 is not its R2" "ctltab-l1-brick-$th" "ctltab-r2-brick-$th"
	lit=$(lime "ctltab-stick-$th")
	if [ "$lit" = -1 ]; then
		echo "  (no Python with Pillow: the handhelds' lit keys not judged)"
	else
		[ "$lit" -gt 50 ] || fail "$th: the host's Controls tab lights the handheld's d-pad ($lit lime pixels)"
		for row in stick l1 r2; do
			n=$(lime "ctltab-$row-brick-$th")
			[ "$n" -gt 50 ] || fail "$th: the Brick's $row row lights its own handheld's key ($n lime pixels)"
		done
	fi
	# The swap is kept in the library, so on a library of its own: the
	# shots after it show the card's own table
	rm -rf "$D/shared-swap" && mkdir -p "$D/shared-swap" || exit 1
	SHARED="$D/shared-swap"
	shot "ctltab-swap-$th" --theme "$th" --screen games --gamemenu 5 --gm-tab 2 \
	     --gm-press left,left --shot-at 400
	SHARED=""
	other "$th: a swap changes the rows and the handheld" "ctltab-swap-$th" "ctltab-y-$th"
	shot "ctltab-pick-$th" --theme "$th" --screen games --gamemenu 5 --gm-tab 2 --gm-pick
	other "$th: A on Y opens its choices" "ctltab-pick-$th" "ctltab-y-$th"
	shot "ctltab-keys-$th" --theme "$th" --screen games --gamemenu 13 --gm-tab 2 --gm-keys 0
	other "$th: the Hotkeys row opens its page" "ctltab-keys-$th" "ctltab-$th"
	# ...and the swap left nothing behind: the tab on Y is as it was
	shot "ctltab-y-after-$th" --theme "$th" --screen games --gamemenu 5 --gm-tab 2
	same "$th: the swap's shot left the card's table as it was" "ctltab-y-after-$th" "ctltab-y-$th"
done
other "the Controls tab's themes are the same picture" "ctltab-light" "ctltab-dark"

echo "the Controls tab keeps its cursor on the row a change moved"
# A and B on Nothing (three Lefts on A, four on B, past the two stick
# choices at the list's end) put two warnings above X; then nine Lefts take
# X from triangle to Turbo circle, and each one adds or takes away a warning
# above it. The cursor stays on X all the way (it went
# to the warning row under X and stepped on to Y, losing the Lefts after the
# first), on a library of its own, as the swap's
rm -rf "$D/shared-keep" && mkdir -p "$D/shared-keep" || exit 1
SHARED="$D/shared-keep"
run --shot "$D/ctltab-keep.png" --theme light --screen games --gamemenu 2 --gm-tab 2 \
    --gm-press left,left,left,down,left,left,left,left,down,left,left,left,left,left,left,left,left,left --shot-at 400 \
    --status "20:41 24h wifi=3 batt=80" >"$D/one.log" 2>&1
SHARED=""
cat "$D/one.log" >>"$D/log"
grep -q "^gm-press: the cursor on X, Turbo $(printf '\356\200\201')\$" "$D/one.log" ||
	fail "the cursor stays on X, now Turbo circle (got: $(grep '^gm-press:' "$D/one.log"))"

echo "the details page's Buttons page: its own screens over the shelf"
# A on Y in the page the Buttons row opens: its choices over the shelf under
# the scrim, as the page itself stands, not over whatever the frame before
# left (they had no backdrop, and POWER there only closed them)
for th in light dark; do
	shot "info-page-$th" --theme "$th" --screen games --info-buttons
	shot "info-pick-$th" --theme "$th" --screen games --info-buttons --gm-pick
	other "$th: A on Y opens its choices over the page" "info-pick-$th" "info-page-$th"
	edge "$th: the choices stand over the shelf and its scrim, as the page does" \
	     "info-pick-$th" "info-page-$th"
done
other "the choices' themes are the same picture" "info-pick-light" "info-pick-dark"
printf 'N64\nMario Kart 64.z64\n' >"$D/root/.last"
for th in light dark; do
	shot "ctltab-n64-$th" --theme "$th" --screen games --gamemenu 2 --gm-tab 2
	other "$th: the N64's tab is the PlayStation's" "ctltab-n64-$th" "ctltab-$th"
done
grep -q 'drawn: Pak' "$D/log" || fail "the N64's tab draws its Pak row"
rm -f "$D/root/.last"

echo "the home: A to Z on a new card, release dates as a choice"
order() {
	# the systems the launcher scanned, in its order (scan: NAME N games)
	grep -E '^scan: .*[0-9]+ games?$' "$D/one.log" | grep -v 'systems have games' |
		sed -E 's/^scan: (.*[^ ]) +[0-9]+ games?$/\1/' | sed -n "$1p"
}
run --shot "$D/home-az.png" --theme light >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
[ "$(order 1)" = "3DO" ] && [ "$(order 2)" = "32X" ] && [ "$(order 3)" = "Arcade" ] ||
	fail "a new card starts A to Z: 3DO, 32X, Arcade (got $(order 1), $(order 2), $(order 3))"
[ "$(order '$')" = "Ports" ] || fail "and Ports last (got $(order '$'))"
run --shot "$D/order-menu.png" --theme light --menu "System Order" --press a >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
run --shot "$D/home-release.png" --theme light >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
[ "$(order 1)" = "Atari 2600" ] && [ "$(order 2)" = "Game & Watch" ] ||
	fail "System Order to Release Date: Atari 2600 first (got $(order 1), $(order 2))"
run --shot "$D/order-menu2.png" --theme light --menu "System Order" --press a >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
run --shot "$D/home-az2.png" --theme light >"$D/one.log" 2>&1
cat "$D/one.log" >>"$D/log"
[ "$(order 1)" = "3DO" ] || fail "and back to A to Z (got $(order 1))"
other "the menu says which" "order-menu" "order-menu2"

if [ "$fails" -ne 0 ]; then
	echo "controls-shots: $fails FAILED"
	exit 1
fi
echo "ok: every page sits still and is its own, Controls follows Display, the"
echo "Controls tab sits still beside its handheld and keeps its cursor, the"
echo "Buttons page's choices stand over the shelf, and the"
echo "home goes A to Z, to release dates and back"

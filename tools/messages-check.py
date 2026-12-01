#!/usr/bin/env python3
"""Guard the 21 result sites against the old blocking holds."""
from pathlib import Path
import os
import re
import shlex
import subprocess
import sys
import tempfile

# src/main.c and the files split from it
LAUNCHER = ("src/main.c", "src/about_screen.c", "src/aout_route.c", "src/bgm_screen.c",
            "src/bt_screen.c", "src/clock_screen.c", "src/ctl_channel.c",
            "src/ctltab_screen.c", "src/devmode_screen.c", "src/dl_screen.c",
            "src/gamedel_screen.c",
            "src/gameinfo_screen.c", "src/gamern_screen.c", "src/ingame_screen.c",
            "src/launch_screen.c", "src/lights_screen.c", "src/media_screen.c",
            "src/menu_panel.c", "src/menu_runner.c", "src/mp4_screen.c",
            "src/nowplaying_looks.c", "src/nowplaying_screen.c", "src/place.c", "src/player2_screen.c", "src/link_screen.c",
            "src/portload.c", "src/loadstate.c", "src/powerscreens.c", "src/raqueue.c", "src/saver_screen.c",
            "src/scraper_screen.c", "src/search_screen.c", "src/shelf_draw.c",
            "src/shelf_keys.c", "src/shelfbuild.c", "src/shots.c", "src/signin_screen.c",
            "src/stats_screen.c", "src/storage_screen.c", "src/sysmenu_screen.c",
            "src/tour_screen.c", "src/update_screen.c", "src/usbdrive_screen.c",
            "src/xfer_screen.c", "src/zyperdraw.c")
source = "\n".join(Path(p).read_text() for p in LAUNCHER)
source = re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)
stale = list(re.finditer(r'\bSDL_Delay\s*\(\s*(900|1400|1600|1800|2200)\s*\)', source))
if stale:
    print(f"FAIL: {len(stale)} blocking result holds remain: " +
          ", ".join(m.group(1) for m in stale))
    sys.exit(1)
print("ok: no stale result-delay literals")

def function(name):
    # Braces inside strings and comments are not C block boundaries.
    tokens = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|\x27(?:\\.|[^\x27\\])*\x27|[{}]', re.S)
    # Static, or not: src/panel.h shares some with the screens split off; in
    # main.c or the file it was split into
    for path in LAUNCHER:
        raw = Path(path).read_text()
        match = re.search(r'^(?:static )?[A-Za-z_][^;{(]*\b' + name + r'\([^;{]*\)\s*\{', raw, re.M)
        if match:
            break
    if not match:
        raise AssertionError(f"missing function: {name}")
    depth = 0
    for token in tokens.finditer(raw, match.end() - 1):
        if token.group() == '{':
            depth += 1
        elif token.group() == '}':
            depth -= 1
            if not depth:
                return raw[match.start():token.end()]
    raise AssertionError(f"unclosed function: {name}")

# The planned source guard holds coverage of all 21 sites. The C harness below
# then executes the actual loop, with the real timer, motion and snapshots.
sites = {
    "wifi_key": (0, 3), "ra_signin_screen": (2, 0), "ss_signin_screen": (2, 0),
    # File Transfer's session (main.c, xs_*): could not start and the hotspot's could
    # not start (xs_open), the hotspot stopped (xs_stop), and closed for a game
    # (xs_before_game)
    "xs_open": (2, 0), "xs_stop": (1, 0), "xs_before_game": (1, 0),
    # MENU > Scraper's page: A with no network, and A with too little room
    "scp_page": (0, 2), "album_art_screen": (1, 0),
    # A port whose brought files are gone (your PICO-8's, src/pico8.h) and a
    # port that could not start; Splore with no network joined; a game whose
    # own file is empty or cut short (src/gamefile.h), a zip packed with a
    # method Diatom cannot read, a disc whose firmware is missing or the wrong
    # size, and a core that would not load (src/startfail.h); launch_on is
    # launch's body, launch the game's own core around it
    "launch_port_core": (0, 2), "splore_open": (0, 1), "launch_on": (0, 4),
}
for name, counts in sites.items():
    body = function(name)
    actual = tuple(len(re.findall(r'\b' + call + r'\(', body))
                   for call in ("timed_message", "result_message"))
    assert actual == counts, (name, actual, counts)
wait = function("wait_panel")
assert wait.count("plat_present()") == 1 and "SDL_Delay" not in wait
assert "timed_message" not in wait and "result_message" not in wait

with tempfile.TemporaryDirectory(prefix="zyperos-messages-check-") as scratch:
    out = Path(scratch)
    platform = Path("src/platform.h").read_text()
    # The buttons are src/inbutton.h's, which platform.h includes; in_state
    # follows that include there.
    inputs = platform[platform.index('#include "inbutton.h"'):platform.index("bool plat_video_init")]
    (out / "message-input.inc").write_text("typedef unsigned Uint32;\n" + inputs)
    names = ("panel_is_tiles", "snap_record", "snap_draw", "snap_shown", "snap_promote", "panel_show",
             "menu_draw_ex", "menu_leaving", "panel_settle", "panel_open", "panel_frame",
             "panel_close_at", "panel_close", "timed_message")
    (out / "message-loop.inc").write_text("\n\n".join(function(n) for n in names))
    binary = out / "message-loop-check"
    subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
        "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-O1", "-g",
        "-Isrc", "-I" + scratch, "tools/message-loop-check.c", "src/message.c",
        "src/menumotion.c", "src/menusnap.c", "src/menu.c", "-lm", "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""X is Quit on the in-game menu's own pages, as on its rows (DESIGN.md
11.28's "X is Quit"): Core Settings (11.65), Player 2 (11.43) and the Link
Cable (11.72). Cheats keeps X as its On First (11.66) and is not here.

    make check-coreopts-x         (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the NES's (FCEUmm), whose options fill Core Settings, and for the
Game Boy's Gambatte, the Link Cable's core. As the Brick and as the Pixel 2,
for each page: a game runs, MENU opens the in-game menu, Down to the page's
row and A opens the page; B there goes back to the menu, the game still
paused; A opens it again and X closes it and ends the game as Quit does,
back on the shelf. The Link Cable as the Pixel 2 alone: desk mode is the
USB-C cable's joiner there (ZYPEROS_DESK_LINK_CABLE=1), and the Brick's
row is quiet with no Wi-Fi adapter, so it never opens. Each step reads the
screen and focus (desk state) and the launcher's and Diatom's logs. Skips
without SDL2 or a built launcher.
"""
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
DIATOM = ROOT / 'diatom/build/desktop/diatom'
STUB = ROOT / 'diatom/build/desktop/stubcore.so'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def ask(sock, line, timeout=30):
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(timeout)
    s.connect(str(sock))
    s.sendall((line + '\n').encode())
    s.shutdown(socket.SHUT_WR)
    out = b''
    while True:
        b = s.recv(65536)
        if not b:
            break
        out += b
    return json.loads(out.decode() or '{}')


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def wait_log(path, text, timeout=15):
    end = time.time() + timeout
    while time.time() < end:
        if path.exists() and text in path.read_text(errors='replace'):
            return True
        time.sleep(0.05)
    return False


def wait_state(sock, ok, timeout=10):
    end = time.time() + timeout
    st = ask(sock, 'state')
    while not ok(st) and time.time() < end:
        time.sleep(0.05)
        st = ask(sock, 'state')
    return st


def gb_rom():
    spec = importlib.util.spec_from_file_location('gblink_rom', ROOT / 'tools/gblink-rom.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.rom()


def open_game(ctl, path, core):
    """px2-open's open (src/ctl.h) on the launcher's channel: the game runs"""
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(20)
    s.connect(str(ctl / 'ctl.sock'))
    s.sendall(f'open\tpath={path}\tcore={core}\n'.encode())
    line = s.makefile().readline().strip()
    s.close()
    return line


def page_x(sock, ctl, llog_path, dlog_path, device, game, core, row, quit_line):
    """One page: the game runs, MENU, Down to `row`, A opens the page; B goes
    back to the menu with the game paused; A again, then X ends the game"""
    loads = dlog_path.read_text(errors='replace').count('retro_load_game')
    open_game(ctl, game, core)
    end = time.time() + 15
    while time.time() < end and dlog_path.read_text(errors='replace').count('retro_load_game') <= loads:
        time.sleep(0.05)
    check(dlog_path.read_text(errors='replace').count('retro_load_game') > loads,
          f'{device}, {row}: the game runs on the stub core')
    time.sleep(1.5)

    ask(sock, 'tap menu')
    time.sleep(1.2)
    on = ''
    for _ in range(16):
        on = ask(sock, 'state').get('focus', '')
        if on == row:
            break
        ask(sock, 'tap down')
        time.sleep(0.25)
    check(on == row, f'{device}: the in-game menu has {row} (on "{on}")')

    # A opens the page; B goes back to the menu, the game still paused
    ask(sock, 'tap a')
    st = wait_state(sock, lambda s: s.get('screen') == row)
    check(st.get('screen') == row, f'{device}: A opens the {row} page (screen "{st.get("screen")}")')
    if row == 'Core Settings':
        check(st.get('focus') not in ('', 'No options.'),
              f'{device}: the page has the stub\'s options (on "{st.get("focus")}")')
    ask(sock, 'tap b')
    st = wait_state(sock, lambda s: s.get('screen') != row and s.get('focus') == row)
    check(st.get('screen') != row and st.get('focus') == row and
          quit_line not in llog_path.read_text(errors='replace'),
          f'{device}: B on the {row} page goes back to the menu, the game still paused')

    # A again, then X: the page closes and the game ends as Quit ends it
    ask(sock, 'tap a')
    wait_state(sock, lambda s: s.get('screen') == row)
    ask(sock, 'tap x')
    quit = wait_log(llog_path, quit_line, 5)
    check(quit, f'{device}: X on the {row} page is Quit')
    if not quit:
        # The page still open: B to the menu, and X on its rows quits, so
        # the next page starts from the shelf as it would have
        ask(sock, 'tap b')
        wait_state(sock, lambda s: s.get('screen') != row)
        ask(sock, 'tap x')
        wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)
        return
    st = wait_state(sock, lambda s: s.get('screen') in ('games', 'systems'), 15)
    check(st.get('screen') in ('games', 'systems'),
          f'{device}: after X on {row} the game ends and the shelf is back (screen "{st.get("screen")}")')


def run(desk, tmp, device):
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    # The demonstration card's games are names alone: bytes for the stub
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    nes = sorted((card / 'Roms/NES').glob('*.nes'))[0]
    gb = card / 'Roms/Game Boy/ZyperOS Link Test.gb'
    gb.parent.mkdir(parents=True, exist_ok=True)
    gb.write_bytes(gb_rom())
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    shutil.copy(STUB, cores / 'gambatte_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-coreoptsx-{os.getpid()}-{device}.sock'
    ctl = Path(tempfile.gettempdir()) / f'zcx-{os.getpid()}-{device}-ctl'
    ctl.mkdir(mode=0o700)
    env = desk.card_env(card, None)
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy')
    # The Pixel 2 as the USB-C cable's joiner: its Link Cable row is live
    if device == 'pixel2':
        env.update(ZYPEROS_DESK_LINK_CABLE='1')
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy'), stdout=dlog, stderr=subprocess.STDOUT)
    flags = tmp / device / 'flags'
    flags.mkdir()
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(ctl))
    env.pop('ZYPEROS_HEADLESS', None)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        wait_state(sock, lambda s: s.get('screen'), 30)
        page_x(sock, ctl, llog_path, dlog_path, device, nes, 'fceumm', 'Core Settings',
               'coreopts: X on the page, Quit')
        page_x(sock, ctl, llog_path, dlog_path, device, nes, 'fceumm', 'Player 2',
               'player 2: X on the page, Quit')
        if device == 'pixel2':
            page_x(sock, ctl, llog_path, dlog_path, device, gb, 'gambatte', 'Link Cable',
                   'link: X on the page, Quit')
    finally:
        if p.poll() is None:
            ask(sock, 'quit')
            try:
                p.wait(timeout=30)
            except subprocess.TimeoutExpired:
                p.kill()
        if dp.poll() is None:
            dp.terminate()
            try:
                dp.wait(timeout=10)
            except subprocess.TimeoutExpired:
                dp.kill()
        llog.close()
        dlog.close()
        for f in (sock, dsock):
            if f.exists():
                f.unlink()
        shutil.rmtree(ctl, ignore_errors=True)


def main():
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-coreopts-x: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-coreoptsx-'))
    try:
        for device in ('brick', 'pixel2'):
            print(f'{device}:')
            run(desk, tmp, device)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
        else:
            print(f'  logs kept in {tmp}')
    print('check-coreopts-x:', f'FAIL {len(fails)}' if fails else 'ok')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())

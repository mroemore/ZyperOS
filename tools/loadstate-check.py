#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A game's loading picture, the launcher and Diatom together (DESIGN.md
11.73, src/loadstate.h, diatom/src/loading.h).

    make check-loadstate          (after make native; builds Diatom and its stub)

The real launcher in desk mode's dummy window on tools/desk's sample card,
with Diatom's desktop build as the resident and Diatom's stub core standing
in for the NES's (FCEUmm), its load and its reset as slow as asked
(STUBCORE_LOAD_MS, STUBCORE_RESET_MS). As the Pixel 2 and as the Brick:

  - a start inside hold-load: A on a game, and it runs; the launcher, asked
    as the load starts, stops at the load's RUNNING and writes nothing, and
    nothing is shown;
  - a start past it (2 s): Diatom asks as the load starts, the launcher draws
    the picture at the panel's size over its last frame and writes it before
    the hold, Diatom shows it at the hold (the panel is neither the game's
    frame nor black while it loads, and changes from the shelf toward the
    picture), and the game's frame follows the load;
  - Reset from the in-game menu past the hold (1.5 s): RESUMING, the
    resume's picture with Zyper, the panel dimmer than the paused game while
    it is up, and the game after.

Each step reads the launcher's and Diatom's own log lines and the panel's
pixels (`tools/desk shot`). Skips without SDL2 or a built launcher.
"""
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zlib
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


def png_pixels(path):
    """An 8-bit RGB or RGBA PNG's size and rows of (r, g, b), no Pillow"""
    data = Path(path).read_bytes()
    w, h, depth, ctype = struct.unpack('>IIBB', data[16:26])
    at, idat = 8, b''
    while at < len(data):
        n = struct.unpack('>I', data[at:at + 4])[0]
        kind = data[at + 4:at + 8]
        if kind == b'IDAT':
            idat += data[at + 8:at + 8 + n]
        at += 12 + n
    raw = zlib.decompress(idat)
    bpp = 4 if ctype == 6 else 3
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, [[tuple(r[x * bpp:x * bpp + 3]) for x in range(w)] for r in rows]


def mean(path):
    w, h, px = png_pixels(path)
    tot = sum(sum(p) for row in px[::4] for p in row[::4])
    return tot / (3 * len(px[::4]) * len(px[0][::4]))


def differs(a, b):
    _, _, pa = png_pixels(a)
    _, _, pb = png_pixels(b)
    n = sum(1 for ra, rb in zip(pa[::4], pb[::4]) for x, y in zip(ra[::4], rb[::4])
            if sum(abs(i - j) for i, j in zip(x, y)) > 24)
    return n / (len(pa[::4]) * len(pa[0][::4]))


def desk_module():
    loader = importlib.machinery.SourceFileLoader('desk', str(ROOT / 'tools/desk'))
    spec = importlib.util.spec_from_loader('desk', loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


def wait_log(path, text, timeout=15, count=1):
    end = time.time() + timeout
    while time.time() < end:
        if path.exists() and path.read_text(errors='replace').count(text) >= count:
            return True
        time.sleep(0.05)
    return False


def run(desk, tmp, device):
    card = tmp / device / 'card'
    desk.make_card(card, device, False)
    desk.card_sounds(card)
    # The demonstration card's games are names alone: bytes for the stub
    for f in (card / 'Roms/NES').glob('*.nes'):
        if f.stat().st_size == 0:
            f.write_bytes(b'NES\x1a' + bytes(range(256)) * 64)
    cores = tmp / device / 'cores'
    cores.mkdir()
    shutil.copy(STUB, cores / 'fceumm_libretro.so')
    for d in ('Saves', 'Bios'):
        (card / d).mkdir(exist_ok=True)
    (card / 'ZyperOS/diatom').symlink_to(DIATOM)
    (card / 'ZyperOS/cores').symlink_to(cores)
    w, h = desk.PANEL[device]
    fb, dsock = tmp / device / 'fb', Path(tempfile.gettempdir()) / f'zls-{os.getpid()}-{device}.sock'
    sock = Path(tempfile.gettempdir()) / f'zyperos-loadstate-{os.getpid()}-{device}.sock'
    env = desk.card_env(card, None)
    env.update(ZYPEROS_DIATOM_SOCKET=str(dsock), ZYPEROS_DESK_FB=str(fb), DIATOM_DESKFB=str(fb),
               DIATOM_SURFACE=f'{w}x{h}', SDL_AUDIODRIVER='dummy', STUBCORE_RESET_MS='1500')
    dlog_path, llog_path = tmp / device / 'diatom.log', tmp / device / 'launcher.log'
    dlog = open(dlog_path, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy', STUBCORE_LOAD_MS='2000'),
                          stdout=dlog, stderr=subprocess.STDOUT)
    flags = tmp / device / 'flags'
    flags.mkdir()
    env.update(SDL_VIDEODRIVER='dummy', ZYPEROS_DESK_FORCE='1', ZYPEROS_DESK_SOCK=str(sock),
               ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(tmp / device / 'ctl'))
    env.pop('ZYPEROS_HEADLESS', None)
    llog = open(llog_path, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    shot = lambda name: (ask(sock, f'shot {tmp / device / name}'), tmp / device / name)[1]
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        st = ask(sock, 'state')
        while not st.get('screen') and time.time() < end:
            time.sleep(0.05)
            st = ask(sock, 'state')
        # The NES's shelf, its first game
        ask(sock, 'tap a')
        time.sleep(1.0)
        shelf = shot('shelf.png')

        # A start past the hold: Diatom was started with a 2 s load
        t0 = time.monotonic()
        ask(sock, 'tap a')
        check(wait_log(dlog_path, 'its picture shown', 5),
              f'{device}: a 2 s load asks for its picture, and it is shown')
        at = [l for l in dlog_path.read_text(errors='replace').splitlines() if 'picture shown' in l]
        ms = int(at[0].split('still loading ')[1].split(' ms')[0]) if at else -1
        check(500 <= ms <= 560, f'{device}: ...at the hold, the picture ready by then '
              f'({ms} ms in; the hold is 500 and a frame 33)')
        check('loading: the start\'s picture' in llog_path.read_text(errors='replace'),
              f'{device}: the launcher draws the start\'s picture and writes it')
        while time.monotonic() - t0 < 1.2:
            time.sleep(0.01)
        picture = shot('picture.png')
        check(differs(picture, shelf) > 0.2 and mean(picture) > 20,
              f'{device}: while it loads the panel is the picture (not the shelf, not black: '
              f'{differs(picture, shelf):.2f} of it changed, mean {mean(picture):.0f})')
        while time.monotonic() - t0 < 3.5:
            time.sleep(0.05)
        game = shot('game.png')
        check(differs(game, picture) > 0.2, f'{device}: the game\'s frame replaces it after the load')
        dl = dlog_path.read_text(errors='replace')
        check('its picture up' in dl, f'{device}: Diatom says what the picture cost '
              f'({[l for l in dl.splitlines() if "picture up" in l][:1]})')

        # Reset past the hold: Up twice from Continue, round to Reset
        ask(sock, 'tap menu')
        time.sleep(1.5)
        for _ in range(2):
            ask(sock, 'tap up')
            time.sleep(0.3)
        paused = shot('menu.png')
        t1 = time.monotonic()
        ask(sock, 'tap a')
        check(wait_log(dlog_path, 'picture shown', 5, count=2),
              f'{device}: a 1.5 s reset asks for its picture, and it comes')
        check(wait_log(llog_path, 'loading: the resume\'s picture', 5) and
              'and Zyper' in llog_path.read_text(errors='replace'),
              f'{device}: the launcher draws the resume\'s picture, with Zyper')
        while time.monotonic() - t1 < 1.4:
            time.sleep(0.01)
        dim = shot('reset.png')
        while time.monotonic() - t1 < 2.8:
            time.sleep(0.05)
        after = shot('after.png')
        check(mean(dim) < mean(after) - 5, f'{device}: the paused game dims under it '
              f'(mean {mean(dim):.0f}, the game after {mean(after):.0f})')

        # A start inside the hold: the same game again, Diatom's load now fast
        ask(sock, 'tap menu')
        time.sleep(1.2)
        ask(sock, 'tap x')
        time.sleep(2.0)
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

    # A fast start: a Diatom of its own with no slow load
    dlog_path2 = tmp / device / 'diatom-fast.log'
    dlog = open(dlog_path2, 'w')
    dp = subprocess.Popen([str(DIATOM), '--socket', str(dsock), '--cores', str(cores),
                           '--save', str(card / 'Saves'), '--system', str(card / 'Bios')],
                          env=dict(env, SDL_VIDEODRIVER='dummy'), stdout=dlog, stderr=subprocess.STDOUT)
    llog_path2 = tmp / device / 'launcher-fast.log'
    llog = open(llog_path2, 'w')
    p = subprocess.Popen([str(BINARY), '--device', device], env=env, stdout=llog, stderr=subprocess.STDOUT)
    try:
        end = time.time() + 30
        while time.time() < end and not sock.exists() and p.poll() is None:
            time.sleep(0.05)
        st = ask(sock, 'state')
        while not st.get('screen') and time.time() < end:
            time.sleep(0.05)
            st = ask(sock, 'state')
        ask(sock, 'tap a')
        time.sleep(1.0)
        ask(sock, 'tap a')
        check(wait_log(llog_path2, 'launch:', 5) and wait_log(dlog_path2, 'retro_load_game', 5),
              f'{device}: a fast start runs')
        time.sleep(1.5)
        dl, ll = dlog_path2.read_text(errors='replace'), llog_path2.read_text(errors='replace')
        # asked for and stopped at its RUNNING, or not asked at all (a load
        # that ends before Diatom's thread wakes)
        check('picture shown' not in dl and 'written in' not in ll,
              f'{device}: a start inside the hold shows nothing, and the launcher stops at its '
              f'RUNNING and writes nothing ({[l for l in ll.splitlines() if l.startswith("loading:")][:1]})')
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


def main():
    if not BINARY.is_file() or not DIATOM.is_file() or not STUB.is_file():
        print('check-loadstate: skipped, no build-native/zyperos or Diatom\'s desktop build and stub')
        return 0
    desk = desk_module()
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-loadstate-'))
    try:
        for device in ('pixel2', 'brick'):
            (tmp / device).mkdir()
            run(desk, tmp, device)
    finally:
        if fails:
            print(f'  (logs and shots kept in {tmp})')
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print(f'loadstate: {"all passed" if not fails else f"{len(fails)} failed"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())

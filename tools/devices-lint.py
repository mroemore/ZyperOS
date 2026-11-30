#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""No device guessed: the launcher asks the profile what the handheld has and
the platform what the system has, never a file's presence or a stub's answer
(docs/building.md, Devices).

In src/*.c and src/*.h, outside src/device/ and src/profile.c, it fails on:
  - access("/usr/sbin/...") - what the system has is plat_system_has()'s;
  - plat_usb_peer() compared with USB_PEER_UNKNOWN as a capability (a port
    that cannot tell what is plugged in is not a device's identity);
  - the string literals "pixel2", "brick", "smartpro", "r36s" and "rg35xxsp"
    - a device by name;
  - device_profile_pixel2, _brick, _smartpro, _r36s, _rg35xxsp or _desktop
    - a device's profile by name, which a device build does not even link
    (it has its own alone);
  - td_model_pixel2 and the like - a handheld's drawing by name, for the
    same reason (plat_profile()->model is the one in force).
src/usblink.c may still compare with USB_PEER_UNKNOWN: it acts on the peer
it is told, not on which device it runs on.

And no device by name in a condition for the USB port's behaviour, in the
launcher's shared USB code (src/ outside src/device/: its usb, udc,
gadget, xfer, link, cable, hare, sshlink, devmode, phonelink and hotspot
files), in plastron's shared USB programs (package/usbrole, package/usbdrive)
or in a shared script (every shell script in board/px2's overlay, which the
R36S's image takes too, and in board/zyperos's, and sd/zyperos's): an
r36s, R36S, pixel2, PIXEL2, rg35xxsp or RG35XXSP word in an if, an #if, a
case, a test, a ?: or an && / ||. A device's behaviour enters through its
own file (src/device/, src/usbport.h's plat_usb_port) or its board's
defaults (board/<board>/rootfs-overlay/etc/default/*). Comments may cite a
device.

    python3 tools/devices-lint.py        (make check-devices runs it)
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src'

RULES = [
    (re.compile(r'access\(\s*("/usr/sbin/|HOSTAPD\b)'), 'a system program by its file: use plat_system_has()'),
    (re.compile(r'plat_usb_peer\(\)\s*[!=]=\s*USB_PEER_UNKNOWN|USB_PEER_UNKNOWN\s*[!=]=\s*plat_usb_peer\(\)'),
     'the USB peer as a device guess: use the profile (usb_shared_port, wifi)'),
    (re.compile(r'"(pixel2|brick|smartpro|r36s|rg35xxsp)"'), 'a device by name: ask the profile'),
    (re.compile(r'\bdevice_profile_(pixel2|brick|smartpro|r36s|rg35xxsp|desktop)\b'),
     'a device\'s profile by name (a device build links its own alone): use plat_profile() or plat_profile_at()'),
    (re.compile(r'\btd_model_(pixel2|brick|smartpro|r36s|rg35xxsp|desktop)\b'),
     'a handheld\'s model by name (a device build links its own alone): use plat_profile()->model'),
]
# A device's name in a condition (above), in C with its comments out
COND_C = re.compile(r'^\s*#\s*(if|ifdef|ifndef|elif)\b|\b(if|while|switch|case)\b|\?|&&|\|\|')
DEVICE_WORD = re.compile(r'\b\w*(r36s|R36S|pixel2|PIXEL2|rg35xxsp|RG35XXSP)\w*\b')
# and in shell, its comments out
COND_SH = re.compile(r'\b(if|elif|while|case|test)\b|\[|&&|\|\|')
# Every script of the overlays more than one board takes (board/px2's, which
# the R36S's image takes too, and board/zyperos's), and the card's shared ones
SHARED_SH_GLOBS = ['plastron/buildroot/board/px2/rootfs-overlay/**/*',
                   'plastron/buildroot/board/zyperos/rootfs-overlay/**/*',
                   'sd/zyperos/*.sh']
SHARED_C = ['plastron/buildroot/package/usbrole/src', 'plastron/buildroot/package/usbdrive/src']
# the launcher's USB files: the port, its link and what runs over it
USB_FILE = re.compile(r'usb|udc|gadget|xfer|link|cable|hare|sshlink|devmode|phonelink|hotspot')

# Files a rule does not apply to, each with its reason
ALLOW = {
    ('src/usblink.c', 1): 'acts on the peer it is told about',
}


def strip_comments(text):
    """C comments out, newlines kept, so line numbers stay true"""
    out, i, n = [], 0, len(text)
    while i < n:
        if text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif text[i] == "'":
            # a character literal, '"' among them, kept as it is
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text[i] == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return ''.join(out)


def shared_scripts():
    """The shared overlays' and the card's shell scripts (a #! line)"""
    out = []
    for g in SHARED_SH_GLOBS:
        for p in sorted(ROOT.glob(g)):
            if not p.is_file():
                continue
            try:
                head = p.read_bytes()[:64]
            except OSError:
                continue
            if head.startswith(b'#!') and b'sh' in head.split(b'\n')[0]:
                out.append(p)
    return out


def self_test():
    """The two rules on lines whose answer is known, so a rule that stops
    matching fails here and not in silence"""
    bad_c = ['#if RK_R36S_PORT', 'if (!strcmp(RK_ID, "r36s")) return;', 'ok = is_pixel2 && free;',
             'case DEV_R36S:', 'return r36s ? host : device;',
             'if (plat_profile()->id == 0 && is_rg35xxsp()) return;']
    good_c = ['/* the R36S\'s port */', 'static const usb_port r36s_port = { true };', 'x = y ? 1 : 2;',
              'static const usb_port rg35xxsp_port = { false, 0, 0 };']
    bad_sh = ['if [ "$BOARD" = r36s ]; then', 'case $DEVICE in pixel2) ;; esac', '[ -e /r36s ] && ROLE=host',
              'if [ -e /rg35xxsp ]; then ROLE=host; fi']
    good_sh = ['# the R36S binds here too', 'PRODUCT="R36S"', 'if [ -r /etc/default/usbgadget ]; then',
               'PRODUCT="RG35XXSP"']
    fails = 0
    for line in bad_c:
        code = strip_comments(line)
        if not (COND_C.search(code) and DEVICE_WORD.search(code)):
            print(f'FAIL devices-lint self-test: C not caught: {line}')
            fails += 1
    for line in good_c:
        code = strip_comments(line)
        if COND_C.search(code) and DEVICE_WORD.search(code):
            print(f'FAIL devices-lint self-test: C caught wrongly: {line}')
            fails += 1
    for line in bad_sh + good_sh:
        code = re.sub(r'(^|\s)#.*$', '', line)
        hit = bool(COND_SH.search(code) and DEVICE_WORD.search(code))
        if hit != (line in bad_sh):
            print(f'FAIL devices-lint self-test: shell {"not caught" if line in bad_sh else "caught wrongly"}: {line}')
            fails += 1
    if not shared_scripts():
        print('FAIL devices-lint self-test: no shared script found to read')
        fails += 1
    return fails


def main():
    bad = self_test()
    for path in sorted(SRC.glob('*.[ch]')):
        rel = path.relative_to(ROOT).as_posix()
        if rel == 'src/profile.c':
            continue
        text = strip_comments(path.read_text(errors='replace'))
        for k, (rx, why) in enumerate(RULES):
            if (rel, k) in ALLOW:
                continue
            for m in rx.finditer(text):
                line = text.count('\n', 0, m.start()) + 1
                print(f'FAIL {rel}:{line}: {why}')
                bad += 1
    # a device by name in a condition: the launcher's shared C, usbrole's
    c_files = [p for p in sorted(SRC.glob('*.[ch]')) if USB_FILE.search(p.name)]
    for d in SHARED_C:
        c_files += sorted((ROOT / d).glob('*.[ch]'))
    for path in c_files:
        rel = path.relative_to(ROOT).as_posix()
        text = strip_comments(path.read_text(errors='replace'))
        for n, line in enumerate(text.split('\n'), 1):
            if COND_C.search(line) and DEVICE_WORD.search(line):
                print(f'FAIL {rel}:{n}: a device by name in a condition: give it a hook in its device file')
                bad += 1
    for path in shared_scripts():
        rel = path.relative_to(ROOT).as_posix()
        for n, line in enumerate(path.read_text(errors='replace').split('\n'), 1):
            code = re.sub(r'(^|\s)#.*$', '', line)
            if COND_SH.search(code) and DEVICE_WORD.search(code):
                print(f'FAIL {rel}:{n}: a device by name in a condition: read the board\'s etc/default file')
                bad += 1
    if bad:
        print(f'devices-lint: {bad} device guess(es)')
        return 1
    print('devices-lint: no device guessed in src/, and no device by name in a shared condition')
    return 0


if __name__ == '__main__':
    sys.exit(main())

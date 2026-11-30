#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Each Diatom port's power ceilings and On-Screen Stats zones are its own
device's (`make check-device-compile`, the devices job).

    python3 tools/diatom-ports-check.py CC "<cflags>"

Preprocesses diatom/port/pixel2.c, r36s.c and rg35xxsp.c with the compiler and
flags given (the device job's: SDL2, EGL, GLES, GBM and libdrm), joins C's
adjacent string literals, and checks what ends up in each binary:

  pixel2, r36s  /sys/class/devfreq/ff400000.gpu/{max,min}_freq
                its ceiling 0 / 300 MHz / 200 MHz, its floor 520 MHz, the
                DDR's ceiling file, and soc-thermal for On-Screen Stats;
                the RK817's "Master Playback Volume" (255) and the 2 dB
                headroom, not the SP's codec's controls
  rg35xxsp      /sys/class/devfreq/1800000.gpu/{max,min}_freq
                its ceiling 0 / 456 MHz / 420 MHz, its floor 648 MHz, no DDR
                ceiling file (the H700 has no DMC), and cpu-thermal; the H616
                codec's "DAC Playback Volume", its DAC switch and
                line-out/speaker route, and the sunxi gamma table
                (panelgamma_sunxi_apply)

The Pixel 2's and the R36S's strings are pinned to what they wrote before the
device hooks existed (RK_GPU_*, HUD_ZONE_*), so a hook that moved them fails
here; and a port that still names another device's GPU node or thermal zone
fails too. The steps themselves are the port's device's OPPs
(src/device/rg35xxsp_gpu.h); which steps a level should take on the H700 is
not measured on the unit yet.
"""
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# What each port's binary carries. `node` is the kernel devfreq device, the
# maxima are its max_freq at FULL, MEDIUM and LIGHT, `floor` its min_freq at
# Fast Forward's hold, `dmc` whether a DDR ceiling file is written, and the
# zones are On-Screen Stats' thermal zones (the other board's named so they
# cannot linger).
PORTS = {
    "pixel2": {
        "node": "ff400000.gpu",
        "steps": ("0", "300000000", "200000000"),
        "floor": "520000000",
        "dmc": True,
        "zones": ("soc-thermal", "gpu-thermal"),
        "not_zones": ("cpu-thermal",),
        "gain": "Master Playback Volume",
        "not_gain": "DAC Playback Volume",
        "route": (),
        "headroom": "0.7943",
        "sunxi": False,
    },
    "r36s": {
        "node": "ff400000.gpu",
        "steps": ("0", "300000000", "200000000"),
        "floor": "520000000",
        "dmc": False,
        "zones": ("soc-thermal", "gpu-thermal"),
        "not_zones": ("cpu-thermal",),
        "gain": "Master Playback Volume",
        "not_gain": "DAC Playback Volume",
        "route": (),
        "headroom": "0.7943",
        "sunxi": False,
    },
    "rg35xxsp": {
        "node": "1800000.gpu",
        "steps": ("0", "456000000", "420000000"),
        "floor": "648000000",
        "dmc": False,
        "zones": ("cpu-thermal", "gpu-thermal"),
        "not_zones": ("soc-thermal",),
        "gain": "DAC Playback Volume",
        "not_gain": "Master Playback Volume",
        "route": ("DAC Playback Switch", "Line Out Playback Volume",
                  "Line Out Playback Switch", "Speaker Switch"),
        "headroom": "0.7943",
        "sunxi": True,
    },
}


def literals(text):
    """Every run of adjacent C string literals, joined."""
    out = set()
    i, n = 0, len(text)
    while i < n:
        if text[i] == "'":
            # A character constant, which may be '"' (or an escaped quote):
            # skipped so it cannot open a string.
            i += 1
            while i < n and text[i] != "'":
                i += 2 if text[i] == "\\" else 1
            i += 1
            continue
        if text[i] != '"':
            i += 1
            continue
        parts, j = [], i
        while j < n and text[j] == '"':
            k, buf = j + 1, []
            while k < n and text[k] != '"':
                if text[k] == "\\":
                    buf.append(text[k : k + 2])
                    k += 2
                else:
                    buf.append(text[k])
                    k += 1
            if k >= n:
                break
            parts.append("".join(buf))
            j = k + 1
            while j < n and text[j] in " \t\r\n":
                j += 1
        out.add("".join(parts))
        i = max(j, i + 1)
    return out


def check(cc, cflags, port, want):
    path = ROOT / "diatom" / "port" / (port + ".c")
    run = subprocess.run(cc + cflags + ["-E", str(path)],
                         cwd=ROOT, capture_output=True, text=True)
    if run.returncode:
        return ["%s: the preprocessor failed: %s" % (port, run.stderr.strip())]
    lits = literals(run.stdout)
    fails = []

    def need(lit, why):
        if lit not in lits:
            fails.append("%s: no %s (%s)" % (port, why, lit))

    node = want["node"]
    need("/sys/class/devfreq/%s/max_freq" % node, "GPU ceiling file")
    need("/sys/class/devfreq/%s/min_freq" % node, "GPU floor file")
    for hz in want["steps"]:
        need(hz, "GPU ceiling step")
    need(want["floor"], "GPU floor's top step")
    if want["dmc"]:
        need("/sys/class/devfreq/dmc/max_freq", "DDR ceiling file")
    elif any("devfreq/dmc" in lit for lit in lits):
        fails.append("%s: writes a DDR ceiling file, but RK_DMC is 0 there" % port)
    for zone in want["zones"]:
        need(zone, "On-Screen Stats thermal zone")
    for zone in want["not_zones"]:
        if zone in lits:
            fails.append("%s: reads %s, another board's thermal zone" % (port, zone))
    for other in ("ff400000.gpu", "1800000.gpu"):
        if other != node and any(other in lit for lit in lits):
            fails.append("%s: names the GPU node of another board (%s)" % (port, other))

    # The codec's level and the headroom: the Pixel 2's and R36S's RK817
    # control and 2 dB, the SP's H616 control and its line-out/speaker route.
    need(want["gain"], "codec's level control")
    if any(want["not_gain"] == lit for lit in lits):
        fails.append("%s: writes %s, another board's codec control" % (port, want["not_gain"]))
    for lit in want["route"]:
        need(lit, "codec's routing control")
    if want["headroom"] not in run.stdout:
        fails.append("%s: no audio headroom (%s)" % (port, want["headroom"]))
    if ("panelgamma_sunxi_apply" in run.stdout) != want["sunxi"]:
        fails.append("%s: %s the sunxi gamma table" %
                     (port, "does not use" if want["sunxi"] else "uses"))
    return fails


def main():
    if len(sys.argv) < 2:
        print("usage: diatom-ports-check.py CC [cflags]")
        return 2
    cc = shlex.split(sys.argv[1])
    cflags = shlex.split(sys.argv[2]) if len(sys.argv) > 2 else []
    fails = []
    for port, want in PORTS.items():
        fails += check(cc, cflags, port, want)
        if not any(f.startswith(port + ":") for f in fails):
            print("  ok   %s: %s, 0/%s/%s Hz, floor %s%s; %s%s" %
                  (port, want["node"], want["steps"][1], want["steps"][2],
                   want["floor"], "" if want["dmc"] else ", no DDR ceiling",
                   want["gain"], ", sunxi gamma" if want["sunxi"] else ""))
    if fails:
        for f in fails:
            print("FAIL " + f)
        return 1
    print("ok: each Diatom port's power ceilings, thermal zones, codec controls and gamma path "
          "are its own device's")
    return 0


if __name__ == "__main__":
    sys.exit(main())

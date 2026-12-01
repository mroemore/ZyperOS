#!/usr/bin/env python3
"""plastron's flavors, each one system it builds and what it says about its
handheld (plastron/buildroot/board/<board>/<flavor>.flavor, read by
plastron/scripts/flavor.sh), and their check:

    make check-plastron-flavors

Each flavor's defconfig and fragments are there; a handheld's flavor names
the device its system says (BR2_PLASTRON_DEVICE, "pixel2" where none says),
its NAME and its SOC; one flavor a handheld, one for each ZyperOS device
(config/device/<id>.mk); every device a release carries (config/devices) has
a flavor with RELEASE=1, and every released board says what of it is built
outside Buildroot (its release-sources.sh). plastron's build, release and
package list, and ZyperOS's tools/release.sh, read these files in place of a
list of devices, so a new handheld adds its own file and edits none of them."""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BR = os.path.join(ROOT, "plastron", "buildroot")


def read(path):
    """The file's KEY=value lines, as flavor.sh's flavor_get reads them"""
    facts = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            key, eq, value = line.rstrip("\n").partition("=")
            if eq and re.fullmatch(r"[A-Z_]+", key):
                facts[key] = value
    return facts


def flavors():
    """{flavor: (board, facts)}, in the boards' order"""
    out = {}
    for path in sorted(glob.glob(os.path.join(BR, "board", "*", "*.flavor"))):
        board = os.path.basename(os.path.dirname(path))
        name = os.path.basename(path)[: -len(".flavor")]
        out.setdefault(name, []).append((board, read(path)))
    return out


def released_boards():
    """{board: defconfig name} for each flavor a release builds (RELEASE=1)"""
    out = {}
    for name, found in flavors().items():
        for board, facts in found:
            if facts.get("RELEASE") == "1":
                out[board] = facts["DEFCONFIG"][: -len("_defconfig")]
    return dict(sorted(out.items()))


def plastron_device(defconfig, fragments):
    """BR2_PLASTRON_DEVICE as the defconfig and its fragments leave it, the
    last one to set it winning, as merge_config.sh merges them"""
    device = "pixel2"  # plastron/buildroot/Config.in's default
    for path in [os.path.join(BR, "configs", defconfig)] + [os.path.join(BR, "board", f) for f in fragments]:
        with open(path, encoding="utf-8") as f:
            for m in re.finditer(r'^BR2_PLASTRON_DEVICE="([^"]*)"', f.read(), re.M):
                device = m.group(1)
    return device


def check():
    bad = []
    all_flavors = flavors()
    by_device = {}
    for name, found in all_flavors.items():
        if len(found) > 1:
            bad.append(f"flavor {name} is in more than one board: {', '.join(b for b, _ in found)}")
        for board, facts in found:
            where = f"board/{board}/{name}.flavor"
            for key in ("DEFCONFIG", "OUTPUT"):
                if not facts.get(key):
                    bad.append(f"{where} has no {key}")
            defconfig = facts.get("DEFCONFIG", "")
            fragments = facts.get("FRAGMENTS", "").split()
            missing = [p for p in [os.path.join("configs", defconfig)] + fragments
                       if not os.path.isfile(os.path.join(BR, p) if p.startswith("configs/") else os.path.join(BR, "board", p))]
            for p in missing:
                bad.append(f"{where}: no {p}")
            device = facts.get("DEVICE")
            if not device:
                continue
            by_device.setdefault(device, []).append(where)
            if not missing and plastron_device(defconfig, fragments) != device:
                bad.append(f"{where} says DEVICE={device}, its system says BR2_PLASTRON_DEVICE="
                           f"\"{plastron_device(defconfig, fragments)}\"")
            for key in ("NAME", "SOC"):
                if not facts.get(key):
                    bad.append(f"{where} has no {key}")
            if not os.path.isfile(os.path.join(ROOT, "config", "device", device + ".mk")):
                bad.append(f"{where}: DEVICE={device} is no ZyperOS device (no config/device/{device}.mk)")
            if facts.get("RELEASE") == "1" and not os.path.isfile(os.path.join(BR, "board", board, "release-sources.sh")):
                bad.append(f"{where} has RELEASE=1, and board/{board} has no release-sources.sh")
    for device, wheres in by_device.items():
        if len(wheres) > 1:
            bad.append(f"{device} has more than one flavor: {', '.join(wheres)}")
    devices = sorted(os.path.basename(p)[: -len(".mk")] for p in glob.glob(os.path.join(ROOT, "config", "device", "*.mk")))
    for device in devices:
        if device not in by_device:
            bad.append(f"ZyperOS device {device} has no plastron flavor (board/<board>/<flavor>.flavor with DEVICE={device})")
    with open(os.path.join(ROOT, "config", "devices"), encoding="utf-8") as f:
        released = [l.strip() for l in f if l.strip() and not l.startswith("#")]
    for device in released:
        if not any(read(os.path.join(BR, w)).get("RELEASE") == "1" for w in by_device.get(device, [])):
            bad.append(f"config/devices carries {device}, and no flavor of it has RELEASE=1")
    for line in bad:
        print("  FAIL " + line)
    if bad:
        return 1
    print(f"ok: {sum(len(v) for v in all_flavors.values())} plastron flavors, one for each of the "
          f"{len(devices)} ZyperOS devices, each as its system says")
    return 0


if __name__ == "__main__":
    sys.exit(check())

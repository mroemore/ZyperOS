#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Turn a test-games document into a list tools/perf/run.py reads.

    tools/perf/gen_list.py --out tools/perf/roms.tsv
    tools/perf/gen_list.py --offline --list-games      # no device, just show

The document names forty-five games by title, not by file name, so this
matches each title against the files actually in the system's ROM directory on
the device.  A title with no file is reported and left out: a list entry for a
ROM that is not there would only produce a failed run later.

The core written for each entry is the one es_systems.cfg launches for that
system, not the document's suggestion -- the document advises cores for a
different build, and the harness measures what the device does.  --doc-cores
writes the document's core instead, and both are printed when they differ.

    --offline-roms DIR   match against DIR/<system>/<file> instead of a device
    --offline            parse the document only; print what it found
"""

import argparse
import difflib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

DOC = os.path.join(
    os.path.dirname(os.path.dirname(HERE)),
    "docs",
    "devices",
    "rg35xxsp-testgames.md",
)

# The document's section names and the EmulationStation systems each may be.
SYSTEMS = {
    "NES / Famicom": ["nes", "famicom"],
    "SNES / Super Famicom": ["snes", "sfc"],
    "Game Boy / Game Boy Color": ["gb", "gbc"],
    "Game Boy Advance": ["gba", "gbah", "gbav"],
    "Genesis / Mega Drive": ["genesis", "megadrive", "genh"],
    "Master System / Game Gear": ["mastersystem", "gamegear", "ggh"],
    "PC Engine / TurboGrafx-16 (+ CD)": ["pcengine", "tg16", "pcenginecd", "tg16cd"],
    "Arcade": ["arcade", "fbneo", "cps1", "cps2", "cps3"],
    "Neo Geo (AES / MVS)": ["neogeo"],
    "PlayStation": ["psx"],
    "Nintendo 64": ["n64"],
    "Dreamcast": ["dreamcast"],
    "Atari 2600": ["atari2600"],
    "Neo Geo Pocket Color": ["ngpc", "ngp"],
    "WonderSwan / WonderSwan Color": ["wonderswan", "wonderswancolor"],
}

TAIL_SYSTEMS = {
    "32X": ["sega32x"],
    "Sega CD": ["segacd"],
    "Virtual Boy": ["virtualboy"],
    "Neo Geo CD": ["neocd"],
    "Atari Lynx": ["atarilynx"],
    "MSX2": ["msx2"],
    "ColecoVision": ["coleco"],
    "Atari 5200": ["atari5200"],
    "Atari 7800": ["atari7800"],
    "Atari 5200 / 7800": ["atari5200", "atari7800"],
    "SG-1000": ["sg-1000"],
    "Game & Watch": ["gameandwatch"],
    "Pokemon Mini": ["pokemini"],
    "MAME": ["mame"],
    "NAOMI / Atomiswave": ["naomi", "atomiswave"],
    "PICO-8 / TIC-80": ["pico-8", "tic-80"],
}

HEADING_RE = re.compile(r"^##\s+(?:\d+\.\s*)?(.+?)\s*$")
SET_RE = re.compile(r"\bset\s+`([^`]+)`")
BACKTICK_RE = re.compile(r"`([^`]+)`")
PAREN_RE = re.compile(r"[\(\[][^\)\]]*[\)\]]")


def strip_markup(text):
    return text.replace("**", "").strip()


def norm(text):
    text = strip_markup(text).lower().replace("&", " and ")
    text = PAREN_RE.sub(" ", text)
    text = re.sub(r"[^a-z0-9]+", " ", text)
    return " ".join(text.split())


def region_tokens(text):
    return {
        t.strip().lower()
        for group in PAREN_RE.findall(text)
        for t in re.split(r"[,/]", group.strip("()[]"))
        if t.strip()
    }


def split_row(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def parse_doc(path):
    with open(path, "r") as f:
        lines = f.read().splitlines()

    games = []
    section = None
    in_tail = False
    mode = None  # "roles" or "tail"
    for line in lines:
        m = HEADING_RE.match(line)
        if m:
            title = strip_markup(m.group(1))
            section = title
            in_tail = title.lower().startswith("shipped, but")
            mode = None
            continue
        if not line.lstrip().startswith("|"):
            if line.strip() and not line.lstrip().startswith("|"):
                mode = None if not line.startswith(" ") else mode
            continue
        cells = split_row(line)
        if not cells or set("".join(cells)) <= set("-: "):
            continue
        if cells[0].lower() == "role":
            mode = "roles"
            continue
        if cells[0].lower() == "system":
            mode = "tail"
            continue

        if mode == "roles" and section in SYSTEMS and len(cells) >= 5:
            game = strip_markup(cells[1])
            core_cell = cells[4]
            cores = BACKTICK_RE.findall(core_cell)
            doc_core = cores[0] if cores else None
            set_m = SET_RE.search(game)
            games.append(
                {
                    "section": section,
                    "role": cells[0],
                    "title": SET_RE.sub("", game).strip().rstrip(","),
                    "set": set_m.group(1) if set_m else None,
                    "doc_core": doc_core,
                }
            )
        elif mode == "tail" and in_tail and len(cells) >= 2:
            games.append(
                {
                    "section": None,
                    "role": "smoke",
                    "title": strip_markup(cells[1]),
                    "set": None,
                    "doc_core": None,
                    "tail_system": cells[0],
                }
            )
    return games


def candidate_systems(game):
    if game.get("tail_system"):
        return TAIL_SYSTEMS.get(game["tail_system"], [])
    return SYSTEMS.get(game["section"], [])


# --------------------------------------------------------------------------
# Finding the file for a title


def score(title, filename):
    stem = os.path.splitext(filename)[0]
    a, b = norm(title), norm(stem)
    if not a or not b:
        return 0.0
    if a == b:
        return 2.0
    ratio = difflib.SequenceMatcher(None, a, b).ratio()
    shared = len(region_tokens(title) & region_tokens(stem))
    return ratio + 0.02 * shared


def pick_file(title, files):
    scored = sorted(
        ((score(title, name), name) for name in files), reverse=True
    )
    if not scored:
        return None, "no files in the ROM directory"
    best_score, best_name = scored[0]
    if best_score < 0.84:
        return None, "no close match (best %.2f: %s)" % (best_score, best_name)
    if len(scored) > 1 and scored[1][0] > best_score - 0.02:
        second = scored[1][1]
        # Two region variants of the same title are the same game; anything
        # else is a guess between two games, which this will not make.
        if norm(title) != norm(os.path.splitext(second)[0]):
            return None, "ambiguous (%.2f: %s; %.2f: %s)" % (
                best_score,
                best_name,
                scored[1][0],
                second,
            )
    return best_name, None


class LocalRomSource:
    def __init__(self, root):
        self.root = root

    def files(self, system):
        path = os.path.join(self.root, system)
        try:
            return [
                n
                for n in os.listdir(path)
                if os.path.isfile(os.path.join(path, n))
            ]
        except OSError:
            return []


class DeviceRomSource:
    def __init__(self, target):
        import run as perf_run

        self.perf = perf_run
        self.dev = perf_run.Device(target)
        perf_run.check_device(self.dev)
        perf_run.prepare_device(self.dev)
        self.probe = perf_run.probe_device(self.dev)
        self.systems = self.probe.get("systems") or {}

    def files(self, system):
        info = self.systems.get(system)
        if not info or not info.get("path"):
            return []
        out = self.dev.json_command(
            [
                "python3",
                os.path.join(self.perf.DEVICE_DIR, "device.py"),
                "files",
                "--spec-stdin",
            ],
            spec={"dir": info["path"]},
            timeout=60,
            name="files %s" % system,
        )
        return [f["name"] for f in out.get("files", [])]

    def default_core(self, system):
        return (self.systems.get(system) or {}).get("default_core")

    def cores(self, system):
        return (self.systems.get(system) or {}).get("cores") or []


def main(argv=None):
    ap = argparse.ArgumentParser(description="build a perf list from the test-games page")
    ap.add_argument("--doc", required=True, help="the test-games document to read")
    ap.add_argument("--out", default="-", help="write TSV here ('-' for stdout)")
    ap.add_argument("--device", default=os.environ.get("ZYPEROS_DEVICE", ""))
    ap.add_argument("--offline-roms", help="match against this local tree instead of a device")
    ap.add_argument("--offline", action="store_true", help="parse only; no ROM matching")
    ap.add_argument("--doc-cores", action="store_true", help="write the document's cores")
    ap.add_argument("--role", action="append", default=[], help="only Baseline/A/B/smoke rows")
    ap.add_argument("--list-games", action="store_true", help="print the parsed table")
    args = ap.parse_args(argv)

    if not os.path.isfile(args.doc):
        print(
            "%s is not there yet. The test-games page is written separately; "
            "until it lands, tools/perf/roms.example.tsv shows the format."
            % args.doc,
            file=sys.stderr,
        )
        return 2

    games = parse_doc(args.doc)
    if not games:
        print("no game tables found in %s" % args.doc, file=sys.stderr)
        return 2
    if args.role:
        games = [g for g in games if g["role"].lower() in {r.lower() for r in args.role}]

    if args.list_games or args.offline:
        for g in games:
            systems = candidate_systems(g)
            print(
                "%-6s %-34s -> %-22s doc core %s"
                % (
                    g["role"][:6],
                    g["title"][:34],
                    ",".join(systems) or "?",
                    g.get("doc_core") or "-",
                )
            )
        print("\n%d games; %d with a system mapping" % (len(games), sum(1 for g in games if candidate_systems(g))))
        if args.offline:
            return 0

    if args.offline_roms:
        source = LocalRomSource(args.offline_roms)
    else:
        source = DeviceRomSource(args.device)

    rows = []
    unmatched = []
    for game in games:
        titles = [game["title"]]
        if " / " in game["title"]:
            titles += [part.strip() for part in game["title"].split(" / ") if part.strip()]
        found = None
        reason = "no system mapping for this section"
        for system in candidate_systems(game):
            files = source.files(system)
            if not files:
                reason = "no files in %s" % system
                continue
            if game["set"]:
                exact = [
                    n
                    for n in files
                    if os.path.splitext(n)[0].lower() == game["set"].lower()
                ]
                if len(exact) == 1:
                    found = (system, exact[0])
                    break
            for title in titles:
                name, why = pick_file(title, files)
                if name:
                    found = (system, name)
                    break
            if found:
                break
            reason = why

        if not found:
            unmatched.append((game, reason))
            continue
        system, name = found
        system_path = getattr(source, "systems", {}).get(system, {}).get("path")
        rom = os.path.join(system_path, name) if system_path else name
        core = ""
        if args.doc_cores and game.get("doc_core"):
            core = game["doc_core"]
            if hasattr(source, "cores") and core not in source.cores(system):
                print(
                    "note: %s's core `%s` is not in %s's list; the device launches `%s`"
                    % (game["title"], core, system, source.default_core(system)),
                    file=sys.stderr,
                )
        rows.append((system, core, rom, game["role"]))

    text = ["system\tcore\trom\targs"]
    for system, core, rom, _role in rows:
        text.append("%s\t%s\t%s" % (system, core, rom))

    out = "\n".join(text) + "\n"
    if args.out == "-":
        sys.stdout.write(out)
    else:
        with open(args.out, "w") as f:
            f.write(out)

    if unmatched:
        print("\n%d game(s) matched no file:" % len(unmatched), file=sys.stderr)
        for game, why in unmatched:
            print("  %-38s %s" % (game["title"][:38], why), file=sys.stderr)
    print(
        "\n%d game(s) matched, %d not; wrote %s"
        % (len(rows), len(unmatched), "stdout" if args.out == "-" else args.out),
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())

# tools/perf — a measuring stick for the RG35XX SP

The same ROMs, the same method, run first on ROCKNIX and later on ZyperOS, so
the two sets of numbers can be compared honestly. Each run is measured on the
device, from the frame count RetroArch itself reports, with the firmware,
kernel, core, driver, config, CPU/GPU clock, die temperature and background
load recorded beside it.

```
tools/perf/run.py --list tools/perf/roms.tsv --out results/rocknix
tools/perf/run.py --compare results/rocknix results/zyperos
```

Nothing is installed on the device by hand: the runner copies `device.py`,
`parse.py` and `passcheck.py` to `/storage/.perf/harness/` and runs them with
the device's own `python3`. It never edits the user's RetroArch configuration
and every call has a timeout; a device that has gone away produces a failed
result with a reason, not a hang and not a zero.

---

## The list

Tab separated, `#` comments, one line a game:

```
system	core	rom	args
nes	nestopia	Super Mario Bros. (World).nes
gba		Metroid Fusion (USA).gba
psx	pcsx_rearmed	Crash Bandicoot (USA).chd	-e 1
```

| field | meaning |
| --- | --- |
| `system` | an EmulationStation system name from `es_systems.cfg` (`nes`, `gba`, `psx`, …) |
| `core` | a libretro short name. **Empty means the core that firmware itself launches for that system**, read from `es_systems.cfg` at run time. When that file marks no core `default="true"`, the first listed core is used and the result says so (`core_source`). |
| `rom` | absolute, or relative to the system's ROM directory on the device |
| `args` | optional extra RetroArch options, shell-quoted, placed before the content path |

`roms.example.tsv` shows all four fields. `gen_list.py` writes a real list from
`docs/devices/rg35xxsp-testgames.md` (below).

A result's id is `system/basename` — the same ROM under two cores is the same
id, so `--compare` can see the core difference and refuse the delta. The core
is in the result file's name (`<id>@<core>.json`), so both are kept and a
re-run of the same entry overwrites its own file.

---

## What a run does

Five launches of the same content with RetroArch directly (not through
EmulationStation), in two counterbalanced pairs:

| pass | frames | purpose |
| --- | --- | --- |
| prime | `--prime` (60) | warm the page and shader caches; discarded |
| A1 | W (`--window`, 450) | first pair, short side |
| B1 | 2W | first pair, long side (the measured window runs last) |
| B2 | 2W | second pair, long side (the measured window runs first) |
| A2 | W | second pair, short side |

Every launch pays the same fixed start-up cost. Inside a pair it cancels:

```
pair 1:  t_B1 − t_A1  =  wall time of exactly W frames
pair 2:  t_B2 − t_A2  =  wall time of exactly W frames
rate    =  2W / ((t_B1 − t_A1) + (t_B2 − t_A2))
```

The order is deliberate. Pair 1's W frames are the *last* W frames of B1
(after the device has been loaded for a while); pair 2's are the *first* W
frames of B2 (while it is still fresh). A start-up difference or a thermal
trend that lengthens one pair shortens the other, so the mean cancels
first-order drift and the **spread between the two estimates is a measured
bound**, printed as `error_bound_pct` (half the relative spread). If the two
estimates disagree by more than 5 %, the run is rejected as thermally unstable
rather than averaged.

The frame counts are RetroArch's own `--max-frames`, and every pass is checked
before it is allowed to count:

* a timeout is `truncated`, never a rate;
* a non-zero exit is refused, even when a log was written (a core that
  segfaults after the front-end flushed its log leaves `rc = -11`);
* a log containing a crash marker (segfault, core dumped, illegal instruction,
  `[Core] Fatal error`, …) is refused even if the exit status is 0;
* the **observed** frame count must match the request. Under threaded video
  RetroArch prints `Frames pushed`, and a deficit larger than 20 frames (or
  1 % of the request) is refused as an early end — a 900-frame pass that
  pushed 300 cannot produce a 6× rate.

`raw` mode turns vsync and threaded video off and asks RetroArch for
fast-forward, to measure headroom rather than what a player sees. A fast core
can finish a normal window in a fraction of a second, so a first probe sizes
the measured pass to about 8 s. Fast-forward is a fire-and-forget UDP
datagram, so the run is only accepted if the measured rate is more than 1.1×
the core's declared rate — proof it took effect. With threaded video off
RetroArch reports no frame count at all; a raw pass is accepted on its clean
exit at `--max-frames` plus the normal shutdown lines, and the result says the
count was not observed rather than pretending it was.

---

## What each result says, and what it does not

One JSON per entry (`<id>@<core>-<hash>.json`), one row in `results.csv`, one
table in `summary.txt`.

| field | source |
| --- | --- |
| `fps.mean` | the counterbalanced emulator frame count ÷ measured wall time |
| `fps.min`, `fps.max` | the two pair estimates (not a per-second series) |
| `frame_time_ms.mean/min/max` | the same, inverted |
| `frame_time_ms.p50/p95/p99` | **null**, with a `source` saying why |
| `frames.observed` | per pass, RetroArch's `Frames pushed` (delivered) or `null` (raw, see above) |
| `frames.dropped_b1` | RetroArch's threaded-video dropped count |
| `dropped_pct` | dropped ÷ (pushed + dropped), emulator's counts |
| `nominal_fps`, `speed_ratio` | the core's declared rate, and achieved ÷ declared |
| `time.pair1_s`, `pair2_s`, `error_bound_pct`, `spread_pct` | the measured bracket |
| `pairs` | each pair's fps and interval, so the bound can be checked by hand |
| `monitor` | RetroArch's `Average monitor Hz` when the build logs it |
| `window_sampling` | CPU/GPU Hz and °C over the two measured passes |
| `background` | load average and the heaviest other processes over the window |
| `config_changes` | anything RetroArch tried to write into its own tree |

RetroArch 1.22.2 does not log per-frame times; the numbers exist only in its
on-screen statistics overlay, which is drawn, not written, and its network
command interface at UDP 55355 answers `GET_STATUS` with play state and content
name only. The harness records `null` and states the reason in the field.
`parse.py` already accepts a `[FrameTime] <ms>` line if a future build logs
one.

### What the bound does and does not cover

`error_bound_pct` is **within a run**: it is measured from how far the two
counterbalanced estimates disagree. It covers start-up jitter and a thermal
trend across that run. It does not cover the history two separate runs
inherit — page cache, ambient temperature, a service that started between
them. On this device two complete runs of the same synthetic content differed
by 0.6 % while each run's own bound was below 0.7 %; a delta of a few tenths
of a percent needs repeating before it means anything. The compare table says
"inside bound" on such rows and prints both bounds.

---

## Comparing two runs

```
tools/perf/run.py --compare results/rocknix results/zyperos
```

Prints both firmwares, then a **setup** block (profile, config sha256, display
session source, video driver, renderer, CPU governor, panel refresh, declared
rate). A difference in anything except the firmware itself makes every delta
unsafe, and the tool refuses them all, naming each difference.

Per row it prints the core on each side (`nestopia -> fceumm` when they
differ), both rates, both measured bounds, and the delta. A delta is printed
only when the two runs are alike in core, declared rate, video driver,
renderer, status and the global setup; otherwise the row says `REFUSED` and
why. The summary gives the median and mean over the rows that survived, and
never averages a failed entry as zero.

---

## Building a list from the test-games page

```
tools/perf/gen_list.py --out tools/perf/roms.tsv
```

`docs/devices/rg35xxsp-testgames.md` names games by title, not by file. The
generator parses its per-system tables, reads `es_systems.cfg` from the device,
and matches each title against the files actually in that system's ROM
directory (normalised titles, region tags counted, exact set names for
arcade/Neo Geo). A title with no file is reported and left out.

The core it writes is empty, so the device's own default is used at run time —
the document advises cores for a different build (`fceumm` where this ROCKNIX
launches `nestopia`, `mednafen_*` where it launches `beetle_*`).
`--doc-cores` writes the document's cores instead and prints each mismatch.

Flags: `--offline --list-games` (parse only, no device), `--offline-roms DIR`
(match against a local `DIR/<system>/<file>` tree), `--role Baseline|A|B|smoke`.

---

## Device requirements and isolation

* SSH to the device as root with a key and `python3` on it (ROCKNIX 20261001
  has 3.14.7). `--device root@host` changes the target.
* A running graphical session. The runner finds the front-end process and
  inherits its `WAYLAND_DISPLAY` / `XDG_RUNTIME_DIR` / `DISPLAY` / `SDL_*`, so
  the same code works on a firmware that runs X11; the session source is
  recorded in every result.
* RetroArch at `/usr/bin/retroarch`, config at
  `/storage/.config/retroarch/retroarch.cfg`, cores under `/tmp/cores` (with
  `/usr/lib/libretro` and the others as fallbacks), `es_systems.cfg` under
  `/usr/config/emulationstation/`. All are probed, not assumed.

Per run, in `/storage/.perf/runs/<id>/`:

* the config is **copied** there and the copy is what `-c` names;
* save, state, screenshot, playlist, core-option and **log** directories all
  point into the scratch directory (`log_dir` is set as well as `--log-file`);
  `content_runtime_log`, `history_list_enable`, `cheevos_enable` and
  `core_info_cache_enable` are off;
* `XDG_CONFIG_HOME` and `XDG_CACHE_HOME` point into the scratch directory, so
  a shader or Mesa cache lands there;
* the one path a build still writes from its compiled-in data directory,
  `/storage/.config/retroarch/config/<core>/<core>.opt`, is snapshot before the
  run and restored byte-for-byte (content and mtime). That restore runs on the
  normal path, on an exception, **and on SIGINT, SIGTERM and SIGHUP** (Ctrl-C
  or a dropped SSH channel), through an idempotent `atexit`/signal handler.
  A file the snapshot could not take (past its size cap, or unreadable) is
  never deleted: only paths that did not exist at snapshot time are removed.
  `config_changes` lists exactly what the run touched; a normal run shows the
  file created and removed, or `[]`.

Pass logs are copied home under `<out>/logs/<id>/` as the evidence behind the
numbers. The device scratch directory is removed after every entry, failed
ones included (`--keep-device` leaves it).

---

## Tests

```
python3 tools/perf/test_parse.py      # or: make check-perf
```

Twelve tests over `fixtures/`: a complete pass, a short pass, a log that ends
in a segfault (both a non-zero and a zero exit), a log with no frame count, a
truncated log, a build with different renderer wording, and the snapshot
restore never deleting a file it could not snapshot. These run in `make check`
as `check-perf`.

---

## Verified on the device, 2026-11-30

Device `roque`, ROCKNIX 20261001, kernel 7.2.0, RetroArch 1.22.2, wayland
session inherited from EmulationStation.

* **No commercial ROMs on the device.** Every system directory under
  `/storage/roms` is empty; the only content is in `ports`, `backup` and
  `pico-8`. No real game was measured. The synthetic content below is a
  pipeline test, not a game.
* **Self-test, same content twice** (15-byte CHIP-8, `jaxe`): A **58.11 fps**
  ±0.02 %, B **58.13 fps** ±0.01 % — a delta of **+0.04 %**. Repeating the
  same pair during the fix gave deltas of 0.04 % to 0.63 %, so each run's
  within-run bound is not a run-to-run bound; repeat a sub-percent delta. The
  deliberately missing ROM is `failed` on both sides with its reason, not a
  zero.
* **Counterbalancing on show** (300-frame window): the two pair estimates were
  **58.52** and **57.97 fps**, spread 0.94 %, so the run reports 58.24 ±0.47 %
  instead of one order's biased number.
* **Different cores must refuse the delta.** The minimal NES ROM on
  `nestopia` measured **60.32 fps** ±0.05 %; on `fceumm`, **60.30 fps**
  ±0.07 %. `--compare` printed `nestopia -> fceumm`, `REFUSED`, and
  "core differs" — it did not turn a 0.03 % core difference into a firmware
  claim.
* **A truncated pass is rejected.** `--timeout 1` gave
  `status: truncated`, "pass prime did not finish 60 frames in time", and no
  rate.
* **A segfault log is rejected on the device.** The fixture fed through
  `device.py checklog` was refused with `RetroArch exited -11` when the exit
  status carried it, and with "log shows a crash (segmentation fault)" when
  the exit was 0 but the log ended in the fault.
* **`raw`:** 3925.89 fps over the two pairs (28 616 measured frames), ±1.41 %;
  the rate is 65× the core's declared 60, so fast-forward demonstrably
  engaged.
* **Isolation:** after a full self-test,
  `find /storage/.config /storage/playlists /storage/cores -newer <marker>
  -type f` printed nothing.
* **Device away:** an unreachable address fails in about 8 s with "device … is
  not answering", changes nothing, writes nothing.
* **Plumbing:** `python3 -m py_compile tools/perf/*.py`,
  `python3 tools/perf/test_parse.py` (12 tests) and `make check-perf` pass;
  `python3 tools/building-doc.py --check` passes with the new check row.

### Not verified

* No real game: there was no ROM to run. The list generator was exercised
  against a synthetic 60-file ROM tree (56 of 59 titles matched; the three
  misses are the page's deliberately vague rows).
* No ZyperOS side: the firmware is not installed, so no cross-firmware table
  has been produced. `--compare` was exercised on two ROCKNIX runs and on the
  different-core pair above.
* Frame-time percentiles: not reported by this build of RetroArch.
* GPU frequency under a real 3D load: the synthetic never left the GPU's
  lowest operating point.
* The drift rejection at 5 %: the two pair estimates never disagreed by more
  than ~2 % on this device, so that branch is tested by construction (and the
  restore/validation branches by the fixtures), not by a real thermal run.
* Slow heavy cores (N64, Dreamcast, PSP): no content; raw mode's calibration on
  such a core is untested. A core slower than ~20 fps cannot finish the
  600-frame anchor within the default timeout, which fails with a reason.

---

## Files

| file | part |
| --- | --- |
| `run.py` | host side: list, SSH, JSON/CSV/summary, `--compare`, `--verify`, `--dry-run`, `--self-test` |
| `device.py` | device side: probe, resolve, five passes, clocks/temps/load, restore |
| `passcheck.py` | the rules a pass must satisfy before it may produce a rate |
| `parse.py` | reads RetroArch's log |
| `gen_list.py` | builds a list from the test-games page and the device's files |
| `test_parse.py`, `fixtures/` | the unit tests and their logs |
| `roms.example.tsv` | the list format |
| `results/` | output (git-ignored) |

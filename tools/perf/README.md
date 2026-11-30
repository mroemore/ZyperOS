# tools/perf — a measuring stick for the RG35XX SP

The same ROMs, the same method, run first on ROCKNIX and later on ZyperOS, so
the two sets of numbers can be compared honestly. Each run is measured on the
device, from the frame count RetroArch itself reports, with the firmware,
kernel, core, driver, CPU/GPU clock and die temperature recorded beside it.

```
tools/perf/run.py --list tools/perf/roms.tsv --out results/rocknix
tools/perf/run.py --compare results/rocknix results/zyperos
```

Nothing is installed on the device by hand: the runner copies `device.py` and
`parse.py` to `/storage/.perf/harness/` and runs them with the device's own
`python3`. It never edits the user's RetroArch configuration, never writes
outside `/storage/.perf/`, and every call has a timeout; a device that has
gone away produces a failed result with a reason, not a hang and not a zero.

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
| `core` | a libretro short name. **Empty means the core that firmware itself launches for that system** — read from `es_systems.cfg` at run time. That is the honest default and is what makes the two firmwares comparable as shipped. |
| `rom` | absolute, or relative to the system's ROM directory on the device |
| `args` | optional extra RetroArch options, shell-quoted, placed before the content path |

`roms.example.tsv` is a six-line example. `gen_list.py` writes a real list from
`docs/devices/rg35xxsp-testgames.md` (below).

Re-running an entry overwrites its file: results are named from the id
(`system/basename[@core]`) plus a short hash, so a second run of the same entry
replaces the first rather than piling up.

---

## What a run does

For each entry the device half makes three launches of the same content with
RetroArch directly (not through EmulationStation):

| pass | frames | purpose |
| --- | --- | --- |
| prime | `--prime` (60) | warm the page cache and the shader cache, discarded |
| A | `--window` (900) | the short side of the timing bracket |
| B | `2 × --window` | pass A plus the measured window |

Every launch pays the same fixed start-up cost (display, shader, GL context),
so

```
(t_B − t_A)  =  wall time of exactly --window frames
rate         =  --window / (t_B − t_A)
```

Both frame counts are RetroArch's own `--max-frames`; the wall time is bracketed
around the process with a monotonic clock. The start-up cost cancels because it
appears identically on both sides. The result records `wall_a_s`, `wall_b_s`,
`measured_s` and an `error_bound_pct` (0.1 s of start-up difference as a share
of the measured interval), so the reader can see how much the number is worth.
At the default window that is about 15 s and about 0.7 %.

A second, independent check of the same method on this device: single runs of
300 / 600 / 1200 / 2400 frames took 6.336 / 11.453 / 21.706 / 42.264 s, i.e.
17.06 / 17.09 / 17.13 ms a frame — 58.6 / 58.5 / 58.4 fps. The harness's
difference of the 300- and 600-frame runs is 58.5 fps. The slope and the
difference agree, so the method is not inventing the plateau it reports.

After each pass the device reads back what RetroArch wrote:

* `Threaded video stats: Frames pushed: N, Frames dropped: M, …` — the
  emulator's own dropped-frame count (threaded video only);
* the core's declared timing (`Geometry: 128x64 … FPS: 60.00`), used as the
  nominal rate and for `speed_ratio`;
* video driver, GL vendor/renderer/version, screen and viewport resolution,
  audio start-up, and any load errors.

While pass B runs, a sampler reads `/sys` four times a second: the CPU
`scaling_cur_freq` of every policy, the GPU devfreq `cur_freq`, and every
thermal zone (cpu, gpu, ddr, ve). Every pass is sampled, so the sampling cost is
the same on both sides of the bracket and cancels with the start-up cost.

### `delivered` and `raw`

* `delivered` (default) uses the device's own settings: vsync on, threaded
  video on, the system governor. It answers "what does a player see". On an
  easy core it reports the panel's 60 Hz, and the differences between firmwares
  then show up in dropped frames, in temperature and in clock behaviour rather
  than in the rate.
* `raw` turns vsync and threaded video off and asks RetroArch for
  fast-forward, so the core runs as fast as it can. It answers "how much
  headroom is there", which is the sensitive measure for light systems. It is
  not what a player sees. Because a fast core can finish a normal window in a
  fraction of a second, `raw` first sizes the measured pass from two short
  calibration passes (target: about 10 s); if the interval still comes out
  under 2 s the result is marked failed with a reason instead of reporting a
  rate the bracket cannot support.

---

## What each result says, and what it does not

One JSON per entry (`<slug>-<hash>.json`), one row in `results.csv`, one table
in `summary.txt`. The fields that matter:

| field | source |
| --- | --- |
| `fps.mean` | emulator frame count ÷ measured wall time |
| `fps.min`, `fps.max` | **null**: RetroArch 1.22.2 reports counts, not a per-second series |
| `frame_time_ms.mean` | `1000 / fps.mean` |
| `frame_time_ms.p50/p95/p99` | **null**, with a `source` saying why |
| `frames.pushed_b`, `frames.dropped_b` | RetroArch's threaded-video statistics |
| `dropped_pct` | dropped ÷ (pushed + dropped), emulator's counts |
| `nominal_fps`, `speed_ratio` | the core's declared rate, and achieved ÷ declared |
| `time.*` | the wall-clock bracket and its error bound |
| `passes.B.sampling` | CPU/GPU Hz and °C, mean/min/max, plus the raw samples |
| `config_changes` | anything RetroArch tried to write into its own tree; normally `[]` |

RetroArch **does not log per-frame times** in this build. The numbers exist
only in its on-screen statistics overlay (`FrameTime`, `Deviation`,
`Frames`), which is drawn, not written, and its network command interface at
UDP 55355 answers `GET_STATUS` with play state and content name only — no FPS
and no frame counter. Rather than scrape an overlay, the harness records
`null` and states the reason in the field itself. `parse.py` already accepts a
`[FrameTime] <ms>` line if a future build logs one, so percentiles can be
filled in without changing the runner.

The same applies to `min`/`max` FPS: an average over a fixed number of frames is
what the emulator can state; a per-second series is not available.

### Why the numbers are honest

* The frame count is RetroArch's, not inferred from CPU load.
* The two-point bracket removes start-up, and the residual is printed.
* A run that could not be measured is `status: failed`/`truncated` with a
  `reason`; it never becomes a zero. A missing ROM fails before anything is
  launched.
* Temperature and clock samples make thermal throttling visible: if a delta
  between firmwares is really a difference in sustained clocks, `cpu_mhz_max`
  and the temperature text show it.

---

## Comparing two runs

```
tools/perf/run.py --compare results/rocknix results/zyperos
```

Prints both sides' firmware, kernel, RetroArch version and profile, then one row
per id with A fps, B fps, delta, dropped frames and peak CPU temperature. It
warns when the two sides used different profiles, and notes when they are the
same firmware (a repeatability check rather than a comparison). Ids present on
one side only are listed; failed entries keep their `failed` status and are
counted, never averaged in.

Positive delta means B is faster. The table is the point of the tool: ROCKNIX
numbers measured today and ZyperOS numbers measured later, same ROMs, same
method.

### Checking the harness itself

```
tools/perf/run.py --self-test --out results/selftest
```

writes the 15-byte synthetic CHIP-8 ROM into `/storage/.perf/synthetic/` on the
device, measures it twice with `jaxe`, adds a deliberately missing ROM to show
the failure path, and then runs `--compare` on the two sets. It halves
`--window` for speed, so its repeatability figures are noisier than a real
list's.

---

## Building a list from the test-games page

```
tools/perf/gen_list.py --out tools/perf/roms.tsv
```

`docs/devices/rg35xxsp-testgames.md` names games by title, not by file. The
generator parses its per-system tables (role, game, core …), reads
`es_systems.cfg` from the device, and matches each title against the files that
are actually in that system's ROM directory (normalised titles, region tags
counted in the score, exact set names for arcade/Neo Geo). A title with no file
is reported and left out — a list entry for a ROM that is not there only
produces a failed run later.

The core it writes is the firmware's own default per system, not the document's
suggestion: the document advises cores for a different build (`fceumm` where
this ROCKNIX launches `nestopia`, `mednafen_*` where it launches `beetle_*`).
`--doc-cores` writes the document's cores instead and prints each mismatch.

Useful flags: `--offline --list-games` (parse only, no device),
`--offline-roms DIR` (match against a local `DIR/<system>/<file>` tree),
`--role Baseline|A|B|smoke`.

---

## Device requirements and isolation

* SSH to the device as root with a key, and `python3` on it (ROCKNIX 20261001
  has 3.14.7). `--device root@host` changes the target.
* A running graphical session (EmulationStation). The runner finds the
  front-end process and inherits its `WAYLAND_DISPLAY`/`XDG_RUNTIME_DIR`/
  `SDL_*`, so the same code works on a firmware that runs X11 instead; the
  session source is recorded in every result.
* RetroArch at `/usr/bin/retroarch`, config at
  `/storage/.config/retroarch/retroarch.cfg`, cores under `/tmp/cores` (with
  `/usr/lib/libretro` and the others as fallbacks), `es_systems.cfg` under
  `/usr/config/emulationstation/`. All are probed, not assumed.

Isolation, per run, in a scratch directory `/storage/.perf/runs/<id>/`:

* the config is **copied** there and the copy is what `-c` names, so a build
  that rewrites its config rewrites the copy;
* `savefile_directory`, `savestate_directory`, `screenshot_directory`,
  `playlist_directory`, `core_options_path` and `log_dir` all point into the
  scratch directory; `content_runtime_log`, `history_list_enable`,
  `cheevos_enable` and `core_info_cache_enable` are off;
* `XDG_CONFIG_HOME` points into the scratch directory;
* the one path a build still writes from its compiled-in data directory,
  `/storage/.config/retroarch/config/<core>/<core>.opt`, is snapshot before the
  run and restored byte-for-byte after it (content and mtime). The result's
  `config_changes` lists what RetroArch tried to write; a normal run shows the
  file created and removed, or `[]` if nothing differed.

The pass logs are copied home under `<out>/logs/<id>/` as the evidence behind
the numbers, and the device scratch directory is removed afterwards
(`--keep-device` leaves it).

---

## Verified on the device, 2026-11-30

Device `roque`, ROCKNIX 20261001, kernel 7.2.0, RetroArch 1.22.2, wayland
session inherited from EmulationStation.

* **No commercial ROMs on the device.** Every system directory under
  `/storage/roms` is empty; the only content is in `ports`, `backup` and
  `pico-8`. So no real game could be measured, and none was. The self-test
  below is synthetic on purpose.
* **Synthetic content:** a 15-byte CHIP-8 program (draw a block, redraw it in a
  loop) run by the device's `jaxe` core. It is a pipeline test, not a game.
* **Repeatability, delivered, the same synthetic twice:** twelve runs across
  windows of 300–900 frames measured 57.91–58.51 fps. Same-window pairs
  differed by 0.06 % to 0.60 %, all inside the error bound printed in each
  result (0.1 s of start-up difference over the measured interval, about 1 %
  at the default window). **A delta smaller than roughly 1 % between two
  firmwares is noise unless repeated**, which is what `error_bound_pct` is
  there to say. The independent four-point slope above puts `jaxe` at
  ~58.5 fps, i.e. 97.5 % of its declared 60 — the harness reports the core's
  real rate, not the declared one.
* **Dropped frames:** 0–2 per window in the threaded pipeline, from
  RetroArch's own count.
* **Clocks and heat:** CPU 480–1416 MHz under the system's `ondemand` governor
  (mean 769–869 MHz on this trivial load), GPU pinned at its 420 MHz floor,
  CPU die 39–41 °C.
* **`raw`:** 3941 fps over a 9.04 s measured interval (35 643 frames) on the
  same synthetic; the core is almost free, which is exactly what makes it
  useful for validating the method, not for judging the SoC.
* **Isolation:** after a full run, `find /storage/.config /storage/playlists
  /storage/cores -newer <marker> -type f` printed nothing.
* **Device away:** a run against an unreachable address fails in about 8 s with
  "device … is not answering", changes nothing, writes nothing.

### Not verified

* No real game: there was no ROM to run. The list generator was exercised
  against a synthetic 60-file ROM tree instead (56 of 59 titles matched; the
  three misses are the page's deliberately vague rows "any `.mgw`", "any cart",
  "a 0.78-era set").
* No ZyperOS side: the firmware is not installed, so no cross-firmware table
  has been produced yet. The compare mode was exercised by comparing two
  ROCKNIX runs of the same content.
* Frame-time percentiles, minimum and maximum FPS: not reported by this build
  of RetroArch (see above), so the fields are `null` with the reason.
* GPU frequency behaviour under a real 3D load: the synthetic never left the
  GPU's lowest operating point.
* Two-pass runs of slow cores (N64, Dreamcast, PSP): no content to try, so the
  timeout and truncation paths were exercised only by construction, not on real
  heavy content.

---

## Files

| file | part |
| --- | --- |
| `run.py` | host side: reads the list, drives SSH, writes JSON/CSV/summary, `--compare`, `--verify`, `--dry-run`, `--self-test` |
| `device.py` | device side: probe, resolve, run the passes, sample clocks and temperatures, restore what RetroArch writes |
| `parse.py` | reads RetroArch's log; the only place that knows its wording |
| `gen_list.py` | builds a list from `docs/devices/rg35xxsp-testgames.md` and the files on the device |
| `roms.example.tsv` | the list format |
| `results/` | output (git-ignored) |

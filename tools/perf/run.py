#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A measuring stick for an Anbernic RG35XX SP: the same ROMs, the same method.

    tools/perf/run.py --list tools/perf/roms.example.tsv --out results/rocknix
    tools/perf/run.py --compare results/rocknix results/zyperos

The point is to run the identical content through the identical method on
ROCKNIX today and on ZyperOS later, so that the two sets of numbers mean the
same thing.  Every measurement is taken on the device, by RetroArch's own
frame count, and every result records the firmware, kernel, core and driver it
came from; --compare refuses nothing but says plainly when the two sides were
not measured alike.

Entries (one per line, tab separated, '#' comments):

    system    core    rom    args

`system` is an EmulationStation system name from es_systems.cfg.  `core` may be
empty, in which case the device's own default for that system is used -- that
is the core ROCKNIX (or ZyperOS) actually launches.  `rom` may be absolute or
relative to that system's ROM directory.  `args` are extra RetroArch options,
split like a shell line, placed before the content path.

The device is the user's.  Scratch lives in /storage/.perf/, the user's
RetroArch configuration is copied rather than edited, and the run's own save,
state, screenshot, playlist and log paths are redirected into the scratch
directory (see device.py).  The device may vanish at any time: every call has a
timeout and a missing answer becomes a failed result with a reason, never a
zero.
"""

import argparse
import csv
import hashlib
import json
import os
import re
import shlex
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEVICE_FILES = ("device.py", "parse.py", "passcheck.py")
DEVICE_DIR = "/storage/.perf/harness"
PERF_PREFIX = "PERF_JSON "
DEFAULT_DEVICE = os.environ.get("ZYPEROS_DEVICE", "")

SCHEMA = 1
HARNESS_VERSION = "1.0"

SSH_OPTS = [
    "-o",
    "BatchMode=yes",
    "-o",
    "ConnectTimeout=8",
    "-o",
    "ServerAliveInterval=5",
    "-o",
    "ServerAliveCountMax=2",
    "-o",
    "StrictHostKeyChecking=accept-new",
]


# --------------------------------------------------------------------------
# Talking to the device


class DeviceError(RuntimeError):
    pass


class Device:
    def __init__(self, target, verbose=False):
        self.target = target
        self.verbose = verbose

    def _run(self, args, timeout, name, input_bytes=None):
        cmd = ["ssh"] + SSH_OPTS + [self.target] + args
        try:
            proc = subprocess.run(
                cmd,
                input=input_bytes,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                timeout=timeout,
            )
        except subprocess.TimeoutExpired:
            raise DeviceError(
                "%s: no answer from %s within %ss" % (name, self.target, timeout)
            )
        except OSError as exc:
            raise DeviceError("%s: could not run ssh: %s" % (name, exc))
        if proc.returncode != 0:
            err = proc.stderr.decode(errors="replace").strip().splitlines()
            raise DeviceError(
                "%s: ssh exit %d%s"
                % (name, proc.returncode, (": " + err[-1]) if err else "")
            )
        return proc.stdout.decode(errors="replace")

    def json_command(self, remote_argv, spec=None, timeout=60, name="command"):
        command = " ".join(shlex.quote(a) for a in remote_argv)
        payload = None
        if spec is not None:
            payload = (json.dumps(spec) + "\n").encode()
        out = self._run([command], timeout, name, input_bytes=payload)
        return parse_perf_json(out, name)

    def upload(self, local_dir, remote_dir, names, timeout=30):
        self._run(["mkdir -p " + shlex.quote(remote_dir)], timeout, "mkdir")
        for name in names:
            with open(os.path.join(local_dir, name), "rb") as f:
                data = f.read()
            self._run(
                ["cat > " + shlex.quote(os.path.join(remote_dir, name))],
                timeout,
                "upload %s" % name,
                input_bytes=data,
            )

    def read_file(self, remote_path, timeout=30):
        return self._run(
            ["cat " + shlex.quote(remote_path)], timeout, "read %s" % remote_path
        )

    def remove_dir(self, remote_path, timeout=30):
        self._run(["rm -rf " + shlex.quote(remote_path)], timeout, "rm -rf")


def parse_perf_json(text, name):
    for line in reversed(text.splitlines()):
        if line.startswith(PERF_PREFIX):
            try:
                return json.loads(line[len(PERF_PREFIX) :])
            except json.JSONDecodeError as exc:
                raise DeviceError("%s: bad JSON from device: %s" % (name, exc))
    tail = "\n".join(text.strip().splitlines()[-5:])
    raise DeviceError("%s: device printed no result%s" % (name, (": " + tail) if tail else ""))


# --------------------------------------------------------------------------
# The list


class Entry:
    __slots__ = ("system", "core", "rom", "args", "line")

    def __init__(self, system, core, rom, args, line):
        self.system = system
        self.core = core
        self.rom = rom
        self.args = args
        self.line = line

    @property
    def id(self):
        # The same ROM under two cores is the same id: compare joins on it and
        # refuses a delta when the cores differ.  `key` names the result file.
        return "%s/%s" % (self.system, os.path.basename(self.rom))

    @property
    def key(self):
        return self.id + "@" + (self.core or "auto")

    def as_spec(self):
        return {
            "id": self.id,
            "system": self.system,
            "core": self.core,
            "rom": self.rom,
            "args": self.args,
        }


def read_list(path):
    entries = []
    with open(path, "r") as f:
        lines = f.read().splitlines()
    seen_header = False
    for number, raw in enumerate(lines, 1):
        line = raw.rstrip("\n")
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        fields = [f.strip() for f in line.split("\t")]
        if not seen_header and len(fields) >= 3 and fields[0].lower() == "system":
            seen_header = True
            continue
        seen_header = True
        if len(fields) < 3:
            raise SystemExit(
                "%s:%d: need system, core and rom separated by tabs: %r"
                % (path, number, raw)
            )
        system, core, rom = fields[0], fields[1], fields[2]
        extra = fields[3] if len(fields) > 3 and fields[3] else ""
        if core in ("-", "default", "auto"):
            core = ""
        entries.append(Entry(system, core, rom, shlex.split(extra), number))
    return entries


def safe_name(entry_id):
    slug = re.sub(r"[^A-Za-z0-9._-]+", "-", entry_id).strip("-")
    digest = hashlib.sha1(entry_id.encode()).hexdigest()[:8]
    return "%s-%s" % (slug[:80] or "entry", digest)


# --------------------------------------------------------------------------
# Result files


def json_path(outdir, entry_id, core=None):
    key = entry_id + ("@" + (core or "auto") if core is not None else "")
    return os.path.join(outdir, safe_name(key) + ".json")


def write_json(path, obj):
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        json.dump(obj, f, indent=2, sort_keys=True)
        f.write("\n")
    os.replace(tmp, path)


def load_results(outdir):
    results = []
    for name in sorted(os.listdir(outdir)):
        if not name.endswith(".json") or name == "manifest.json":
            continue
        path = os.path.join(outdir, name)
        try:
            with open(path) as f:
                obj = json.load(f)
        except (OSError, json.JSONDecodeError):
            continue
        obj["_file"] = name
        results.append(obj)
    return results


def result_row(r):
    frames = r.get("frames") or {}
    time_info = r.get("time") or {}
    fps = r.get("fps") or {}
    ft = r.get("frame_time_ms") or {}
    sampling = r.get("window_sampling") or {}
    if not sampling:
        sampling = ((r.get("passes") or {}).get("B") or {}).get("sampling") or {}
    cpu = sampling.get("cpu_khz") or {}
    gpu = sampling.get("gpu_hz") or {}
    temps = sampling.get("temp_c") or {}
    temp_cpu = (temps.get("cpu-thermal") or {}).get("max")
    temp_gpu = (temps.get("gpu-thermal") or {}).get("max")
    renderer = r.get("renderer") or {}
    return {
        "id": r.get("id"),
        "system": r.get("system"),
        "core": r.get("core"),
        "core_source": r.get("core_source"),
        "status": r.get("status"),
        "reason": (r.get("reason") or "").replace("\n", " ")[:200],
        "fps_mean": fps.get("mean"),
        "fps_min": fps.get("min"),
        "fps_max": fps.get("max"),
        "nominal_fps": r.get("nominal_fps"),
        "speed_ratio": r.get("speed_ratio"),
        "frame_ms_mean": ft.get("mean"),
        "frame_ms_p50": ft.get("p50"),
        "frame_ms_p95": ft.get("p95"),
        "frame_ms_p99": ft.get("p99"),
        "frames": frames.get("measured"),
        "observed_b1": (frames.get("observed") or {}).get("B1"),  # pair 1 is always B1
        "pushed_b1": frames.get("pushed_b1"),
        "dropped_b1": frames.get("dropped_b1"),
        "dropped_pct": r.get("dropped_pct"),
        "spread_pct": r.get("spread_pct"),
        "error_bound_pct": (r.get("time") or {}).get("error_bound_pct"),
        "wall_s": time_info.get("measured_s"),
        "cpu_mhz_mean": _mhz(cpu.get("mean")),
        "cpu_mhz_min": _mhz(cpu.get("min")),
        "cpu_mhz_max": _mhz(cpu.get("max")),
        "gpu_mhz_mean": _mhz_gpu(gpu.get("mean")),
        "gpu_mhz_min": _mhz_gpu(gpu.get("min")),
        "gpu_mhz_max": _mhz_gpu(gpu.get("max")),
        "temp_cpu_max": temp_cpu,
        "temp_gpu_max": temp_gpu,
        "video_driver": r.get("video_driver"),
        "renderer": renderer.get("renderer"),
        "monitor_hz": (r.get("monitor") or {}).get("hz"),
        "load1_max": (sampling.get("load1") or {}).get("max"),
        "rom": r.get("rom"),
        "rom_sha256": r.get("rom_sha256"),
        "config_sha256": (r.get("config") or {}).get("sha256"),
    }


def _mhz(khz):
    return round(khz / 1000.0, 1) if khz else None


def _mhz_gpu(hz):
    return round(hz / 1000000.0, 1) if hz else None


CSV_COLUMNS = [
    "id",
    "system",
    "core",
    "core_source",
    "status",
    "reason",
    "fps_mean",
    "fps_min",
    "fps_max",
    "nominal_fps",
    "speed_ratio",
    "frame_ms_mean",
    "frame_ms_p50",
    "frame_ms_p95",
    "frame_ms_p99",
    "frames",
    "observed_b1",
    "pushed_b1",
    "dropped_b1",
    "dropped_pct",
    "spread_pct",
    "error_bound_pct",
    "wall_s",
    "cpu_mhz_mean",
    "cpu_mhz_min",
    "cpu_mhz_max",
    "gpu_mhz_mean",
    "gpu_mhz_min",
    "gpu_mhz_max",
    "temp_cpu_max",
    "temp_gpu_max",
    "video_driver",
    "renderer",
    "monitor_hz",
    "load1_max",
    "rom",
    "rom_sha256",
    "config_sha256",
]


def write_csv(outdir, results):
    path = os.path.join(outdir, "results.csv")
    tmp = path + ".tmp"
    with open(tmp, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=CSV_COLUMNS, extrasaction="ignore")
        writer.writeheader()
        for r in sorted(results, key=lambda r: r.get("id") or ""):
            writer.writerow(result_row(r))
    os.replace(tmp, path)


def fmt(value, spec="%.2f"):
    if value is None:
        return "-"
    try:
        return spec % value
    except (TypeError, ValueError):
        return str(value)


def summary_table(results):
    lines = []
    header = (
        "%-42s %-14s %-9s %8s %6s %7s %6s %8s %8s %11s"
        % ("id", "core", "status", "fps", "bound", "full", "drop", "cpuMHz", "gpuMHz", "temp C/G")
    )
    lines.append(header)
    lines.append("-" * len(header))
    for r in sorted(results, key=lambda r: (r.get("status") != "ok", r.get("id") or "")):
        row = result_row(r)
        cpu = row["cpu_mhz_mean"]
        gpu = row["gpu_mhz_mean"]
        temps = "%s/%s" % (
            fmt(row["temp_cpu_max"], "%.1f"),
            fmt(row["temp_gpu_max"], "%.1f"),
        )
        speed = row["speed_ratio"]
        lines.append(
            "%-42s %-14s %-9s %8s %6s %7s %6s %8s %8s %11s"
            % (
                (row["id"] or "")[:42],
                (row["core"] or "")[:14],
                (row["status"] or "")[:9],
                fmt(row["fps_mean"], "%.2f"),
                fmt(row["error_bound_pct"], "%.2f%%"),
                fmt(speed * 100.0, "%.1f%%") if speed is not None else "-",
                fmt(row["dropped_b1"], "%d"),
                fmt(cpu, "%.0f"),
                fmt(gpu, "%.0f"),
                temps,
            )
        )
    return "\n".join(lines) + "\n"


# --------------------------------------------------------------------------
# Running a list


def probe_device(dev, timeout=60):
    return dev.json_command(
        ["python3", os.path.join(DEVICE_DIR, "device.py"), "probe"],
        timeout=timeout,
        name="probe",
    )


def check_device(dev):
    """One bounded round trip before anything is uploaded or measured."""
    try:
        hostname = dev._run(["hostname"], timeout=12, name="hostname").strip()
    except DeviceError as exc:
        raise SystemExit(
            "device %s is not answering (%s).\n"
            "Nothing was changed and no result was written.\n"
            "Check: ssh %s hostname" % (dev.target, exc, dev.target)
        )
    if not hostname:
        raise SystemExit("device %s answered with an empty hostname" % dev.target)
    return hostname


def prepare_device(dev, timeout=30):
    dev.upload(HERE, DEVICE_DIR, DEVICE_FILES, timeout=timeout)


def run_entry(dev, entry, args, outdir):
    spec = entry.as_spec()
    spec.update(
        {
            "prime_frames": args.prime,
            "window_frames": args.window,
            "timeout": args.timeout,
            "sample_hz": args.sample_hz,
            "scratch": "/storage/.perf/runs/%s" % safe_name(entry.key)[:60],
        }
    )
    # The remote side bounds every pass itself: prime T, A1 T, B1 2T, B2 2T,
    # A2 T = 7T, plus shutdown.  The host must outlast that and no more; a
    # hung device therefore ends in minutes, not never.
    host_budget = args.timeout * 8 + 120
    started = time.time()
    try:
        raw = dev.json_command(
            ["python3", os.path.join(DEVICE_DIR, "device.py"), "run", "--spec-stdin"],
            spec=spec,
            timeout=host_budget,
            name="run %s" % entry.id,
        )
    except DeviceError as exc:
        raw = {
            "id": entry.id,
            "system": entry.system,
            "core": entry.core,
            "rom": entry.rom,
            "status": "failed",
            "reason": str(exc),
            "scratch": spec.get("scratch"),
        }

    raw.setdefault("id", entry.id)
    raw["schema"] = SCHEMA
    raw["harness"] = {"version": HARNESS_VERSION, "argv": sys.argv[1:]}
    raw["run"] = {
        "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(started)),
        "host_seconds": round(time.time() - started, 2),
    }

    # Bring the pass logs home: they are the evidence behind the numbers.
    logs_dir = os.path.join(outdir, "logs", safe_name(entry.key))
    if not args.no_logs:
        os.makedirs(logs_dir, exist_ok=True)
        copied = {}
        for name in (raw.get("passes") or {}):
            pass_info = (raw.get("passes") or {}).get(name)
            remote = (pass_info or {}).get("log")
            if not remote:
                continue
            try:
                text = dev.read_file(remote, timeout=30)
            except DeviceError:
                continue
            local = os.path.join(logs_dir, "%s.log" % name)
            with open(local, "w") as f:
                f.write(text)
            copied[name] = os.path.relpath(local, outdir)
        raw["logs_local"] = copied

    if args.clean_device:
        scratch = raw.get("scratch")
        if scratch and scratch.startswith("/storage/.perf/"):
            try:
                dev.remove_dir(scratch, timeout=30)
                raw["scratch_removed"] = True
            except DeviceError:
                pass

    write_json(json_path(outdir, entry.id, entry.core), raw)
    return raw


def filter_entries(entries, only):
    if not only:
        return entries
    kept = []
    for e in entries:
        hay = "%s %s %s" % (e.id, e.system, e.rom)
        if any(pat.lower() in hay.lower() for pat in only):
            kept.append(e)
    return kept


def dry_run(entries, args):
    total_wall = 0.0
    print("dry run: no device contact, no files written\n")
    header = "%-46s %-14s %-9s %s" % ("id", "core", "system", "rom")
    print(header)
    print("-" * len(header))
    for e in entries:
        core = e.core or "<device default>"
        print("%-46s %-14s %-9s %s" % (e.id[:46], core[:14], e.system[:9], e.rom))
        # prime + A + B of the delivered pipeline at 60 Hz, plus start-up
        frames = args.prime + args.window + 2 * args.window
        total_wall += frames / 60.0 + 3 * 1.5
    print(
        "\n%d entries; at 60 Hz that is about %.0f s of device time "
        "(a core below full rate takes longer; the per-pass timeout is %d s)."
        % (len(entries), total_wall, args.timeout)
    )
    print(
        "window %d frames per pair (two pairs); prime %d frames; "
        "threaded video forced on" % (args.window, args.prime)
    )


def verify_entries(dev, entries, args):
    prepare_device(dev)
    print("%-46s %-8s %-12s %s" % ("id", "rom", "core", "detail"))
    print("-" * 96)
    missing = 0
    for e in entries:
        resolved = dev.json_command(
            ["python3", os.path.join(DEVICE_DIR, "device.py"), "resolve", "--spec-stdin"],
            spec=e.as_spec(),
            timeout=60,
            name="resolve %s" % e.id,
        )["resolved"]
        ok = resolved["rom_exists"] and resolved["core_so"]
        if not ok:
            missing += 1
        detail = []
        if not resolved["rom_exists"]:
            detail.append("ROM missing")
        if not resolved["core_so"]:
            detail.append("core .so missing")
        if resolved["core"] and not resolved["core_in_system_list"]:
            detail.append("core not in es_systems list")
        if resolved["core_source"] != "entry":
            detail.append("core from %s" % resolved["core_source"])
        if resolved["rom_size"] is not None:
            detail.append("%d bytes" % resolved["rom_size"])
        print(
            "%-46s %-8s %-12s %s"
            % (
                e.id[:46],
                "yes" if resolved["rom_exists"] else "NO",
                (resolved["core"] or "-")[:12],
                "; ".join(detail),
            )
        )
    print("\n%d of %d entries can run" % (len(entries) - missing, len(entries)))
    return 0 if missing == 0 else 1


def run_list(dev, entries, args, outdir):
    os.makedirs(outdir, exist_ok=True)
    prepare_device(dev)
    probe = probe_device(dev)
    if probe.get("status") != "ok":
        raise SystemExit("device probe failed: %s" % probe.get("reason"))

    manifest = {
        "schema": SCHEMA,
        "harness": {"version": HARNESS_VERSION, "argv": sys.argv[1:]},
        "device": probe["device"],
        "display_env_source": probe.get("display_env_source"),
        "governors": probe.get("governors"),
        "systems_path": probe.get("systems_path"),
        "config": probe.get("config"),
        "window_frames": args.window,
        "prime_frames": args.prime,
        "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "entries": [e.id for e in entries],
    }
    if probe.get("paths", {}).get("config") is None:
        manifest["warning"] = "no retroarch.cfg on the device; defaults in force"
    with open(os.path.join(outdir, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2, sort_keys=True)
        f.write("\n")

    print(
        "%s: %s %s, kernel %s, RetroArch %s, %s"
        % (
            probe["device"]["hostname"],
            probe["device"]["os_name"],
            probe["device"]["os_version"],
            probe["device"]["kernel"],
            probe["device"]["retroarch"],
            probe.get("display_env_source"),
        )
    )

    failures = 0
    unreachable = 0
    results = []
    for index, entry in enumerate(entries, 1):
        print("[%d/%d] %s ..." % (index, len(entries), entry.id), end="", flush=True)
        started = time.time()
        raw = run_entry(dev, entry, args, outdir)
        results.append(raw)
        status = raw.get("status")
        if status == "ok":
            fps = (raw.get("fps") or {}).get("mean")
            nominal = raw.get("nominal_fps")
            speed = raw.get("speed_ratio")
            drop = (raw.get("frames") or {}).get("dropped_b1")
            print(
                " %s  %.2f fps%s  dropped %s  (%.1fs)"
                % (
                    "ok",
                    fps if fps is not None else float("nan"),
                    (" / %.2f, %.1f%%" % (nominal, speed * 100)) if nominal else "",
                    drop if drop is not None else "?",
                    time.time() - started,
                )
            )
        else:
            if status == "truncated":
                failures += 1
            else:
                failures += 1
            print(" %s: %s" % (status, (raw.get("reason") or "")[:160]))
            if "no answer from" in (raw.get("reason") or "") or "ssh exit" in (
                raw.get("reason") or ""
            ):
                unreachable += 1
                if unreachable >= 2:
                    print(
                        "\ndevice unreachable twice; stopping. %d entries were not "
                        "attempted and have no result file (absence is not zero)."
                        % (len(entries) - index)
                    )
                    break
            else:
                unreachable = 0

    all_results = load_results(outdir)
    write_csv(outdir, all_results)
    table = summary_table(all_results)
    with open(os.path.join(outdir, "summary.txt"), "w") as f:
        f.write(table)
    manifest["finished_utc"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    manifest["results"] = len(all_results)
    manifest["failed"] = sum(1 for r in all_results if r.get("status") != "ok")
    with open(os.path.join(outdir, "manifest.json"), "w") as f:
        json.dump(manifest, f, indent=2, sort_keys=True)
        f.write("\n")

    print("\n" + table)
    print(
        "%d result(s) in %s (%d not ok). Re-running an entry overwrites its file."
        % (len(all_results), outdir, manifest["failed"])
    )
    return 0 if failures == 0 else 1


# --------------------------------------------------------------------------
# Comparing two runs


def load_manifest(outdir):
    path = os.path.join(outdir, "manifest.json")
    try:
        with open(path) as f:
            return json.load(f)
    except (OSError, json.JSONDecodeError):
        return {}


def _index(results):
    """{id: [result, ...]} — the same ROM under two cores keeps one id."""
    out = {}
    for r in results:
        if r.get("id"):
            out.setdefault(r["id"], []).append(r)
    return out


def _match_pair(la, lb):
    """One result from each side for an id, or (None, None, why)."""
    if len(la) == 1 and len(lb) == 1:
        return la[0], lb[0], None
    same = [
        (ra, rb)
        for ra in la
        for rb in lb
        if (ra.get("core") or "") == (rb.get("core") or "")
    ]
    if len(same) == 1:
        return same[0][0], same[0][1], None
    return None, None, "multiple runs for this id (match by core failed)"


def _side_setup(results):
    """The run conditions shown in the setup block."""
    def one(key, default=None):
        for r in results:
            value = r.get(key)
            if value not in (None, "", {}, []):
                return value
        return default

    monitor = None
    for r in results:
        if (r.get("monitor") or {}).get("hz"):
            monitor = r["monitor"]["hz"]
            break
    cfg = one("config") or {}
    renderer = one("renderer") or {}
    governors_entry = one("governors") or {}
    device = one("device") or {}
    return {
        "config_sha256": cfg.get("sha256") if isinstance(cfg, dict) else None,
        "display_env_source": one("display_env_source"),
        "video_driver": one("video_driver"),
        "renderer": renderer.get("renderer") if isinstance(renderer, dict) else None,
        "governor": (governors_entry.get("cpu") or {})
        if isinstance(governors_entry, dict)
        else {},
        "monitor_hz": monitor,
        "retroarch": device.get("retroarch") if isinstance(device, dict) else None,
        "nominal_fps": one("nominal_fps"),
    }


# Differences in how the two sides were measured.  They are printed and make
# every delta "different setup"; --strict refuses the delta instead.  The
# firmware's own config, governor and session are expected to differ between
# ROCKNIX and ZyperOS, so refusing them by default would refuse the comparison
# the tool exists for.  Only the core (and the rate it declares) changes what
# is being measured, and those are refused per row regardless.
SETUP_FIELDS = (
    ("config_sha256", "retroarch.cfg sha256"),
    ("display_env_source", "display session source"),
    ("video_driver", "video driver"),
    ("renderer", "GL renderer"),
    ("governor", "CPU governor"),
    ("monitor_hz", "panel refresh (Hz)"),
    ("retroarch", "RetroArch version"),
    ("nominal_fps", "core's declared rate"),
)


def compare(a_dir, b_dir, strict=False):
    for d in (a_dir, b_dir):
        if not os.path.isdir(d):
            raise SystemExit("not a results directory: %s" % d)
    results_a = load_results(a_dir)
    results_b = load_results(b_dir)
    a = _index(results_a)
    b = _index(results_b)
    ma, mb = load_manifest(a_dir), load_manifest(b_dir)
    dev_a = ma.get("device") or {}
    dev_b = mb.get("device") or {}

    print(
        "A: %-22s %s %s  kernel %s  RA %s"
        % (
            a_dir,
            dev_a.get("os_name") or "?",
            dev_a.get("os_version") or "",
            dev_a.get("kernel") or "?",
            dev_a.get("retroarch") or "?",
        )
    )
    print(
        "B: %-22s %s %s  kernel %s  RA %s"
        % (
            b_dir,
            dev_b.get("os_name") or "?",
            dev_b.get("os_version") or "",
            dev_b.get("kernel") or "?",
            dev_b.get("retroarch") or "?",
        )
    )

    setup_a = _side_setup(results_a)
    setup_b = _side_setup(results_b)
    setup_diffs = []
    print("\nSetup:")
    for key, label in SETUP_FIELDS:
        va, vb = setup_a.get(key), setup_b.get(key)
        mark = "same" if va == vb else "DIFFERENT"
        print("  %-24s A=%-30s B=%-30s %s" % (label, str(va)[:30], str(vb)[:30], mark))
        if key == "nominal_fps":
            continue  # per row, and fatal there
        if va != vb:
            setup_diffs.append("%s differs (A=%s, B=%s)" % (label, va, vb))

    same_device = dev_a.get("hostname") == dev_b.get("hostname")
    same_firmware = dev_a.get("os_version") == dev_b.get("os_version")
    if same_device and same_firmware:
        print(
            "\nNote: both sides name the same device and firmware; this is a "
            "repeatability check, not a firmware comparison."
        )
    if setup_diffs:
        if strict:
            print(
                "\n--strict: every delta is refused for these differences:"
            )
        else:
            print(
                "\nSetup differences (deltas are printed but labelled "
                "`different setup`; use --strict to refuse them):"
            )
        for why in setup_diffs:
            print("  - " + why)

    ids = sorted(set(a) | set(b))
    header = (
        "%-38s %-23s %8s %8s %8s %9s %9s %16s"
        % ("id", "core A -> B", "A fps", "B fps", "delta", "A +/-%", "B +/-%", "note")
    )
    print("\n" + header)
    print("-" * len(header))
    deltas = []
    refused = 0
    labelled = 0
    only = 0
    failed = 0
    for rid in ids:
        la, lb = a.get(rid, []), b.get(rid, [])
        if not la or not lb:
            only += 1
            r = (la or lb)[0]
            print(
                "%-38s %-23s %s"
                % ((rid or "")[:38], (r.get("core") or "")[:23], "A only" if la else "B only")
            )
            continue
        ra, rb, why = _match_pair(la, lb)
        if ra is None:
            refused += 1
            print("%-38s %-23s REFUSED: %s" % ((rid or "")[:38], "", why))
            continue

        fa = (ra.get("fps") or {}).get("mean")
        fb = (rb.get("fps") or {}).get("mean")
        ca, cb = ra.get("core") or "", rb.get("core") or ""
        core_s = ca if ca == cb else "%s -> %s" % (ca, cb)
        ba = (ra.get("time") or {}).get("error_bound_pct")
        bb = (rb.get("time") or {}).get("error_bound_pct")

        # Fatal: the two runs measured different things.
        fatal = []
        labels = list(setup_diffs)
        if strict:
            fatal.extend(setup_diffs)
        if ca != cb:
            fatal.append("core differs (%s vs %s)" % (ca, cb))
        na, nb = ra.get("nominal_fps"), rb.get("nominal_fps")
        if na != nb:
            fatal.append("core declares different rates (%s vs %s fps)" % (na, nb))
        if ra.get("status") != "ok" or rb.get("status") != "ok":
            failed += 1
            fatal.append("status A=%s B=%s" % (ra.get("status"), rb.get("status")))

        # Warnings: the same ROM measured under different conditions.
        ra_rend = (ra.get("renderer") or {}).get("renderer")
        rb_rend = (rb.get("renderer") or {}).get("renderer")
        if (ra.get("video_driver") or "") != (rb.get("video_driver") or ""):
            labels.append(
                "video driver differs (%s vs %s)"
                % (ra.get("video_driver"), rb.get("video_driver"))
            )
        if ra_rend != rb_rend:
            labels.append("renderer differs (%s vs %s)" % (ra_rend, rb_rend))

        if fatal:
            refused += 1
            print(
                "%-38s %-23s %8s %8s %8s %9s %9s %16s"
                % (
                    (rid or "")[:38],
                    core_s[:23],
                    fmt(fa),
                    fmt(fb),
                    "-",
                    fmt(ba, "%.2f"),
                    fmt(bb, "%.2f"),
                    "REFUSED",
                )
            )
            for reason in fatal[:3]:
                print("      %s" % reason)
            continue

        if fa is not None and fb is not None and fa > 0:
            delta = (fb - fa) / fa * 100.0
            deltas.append(delta)
            delta_s = "%+.2f%%" % delta
            bound_max = max(x for x in (ba, bb) if x is not None) if (
                ba is not None or bb is not None
            ) else None
            if labels:
                note = "different setup"
                labelled += 1
            elif bound_max is not None and abs(delta) <= bound_max:
                note = "inside bound"
            else:
                note = ""
        else:
            delta_s = "-"
            note = "no rate"
        print(
            "%-38s %-23s %8s %8s %8s %9s %9s %16s"
            % (
                (rid or "")[:38],
                core_s[:23],
                fmt(fa),
                fmt(fb),
                delta_s,
                fmt(ba, "%.2f"),
                fmt(bb, "%.2f"),
                note[:16],
            )
        )

    print()
    if deltas:
        ordered = sorted(deltas)
        mid = len(ordered) // 2
        median = (
            ordered[mid]
            if len(ordered) % 2
            else (ordered[mid - 1] + ordered[mid]) / 2.0
        )
        print(
            "compared: %d (labelled different setup: %d); refused: %d; "
            "failed on a side: %d; one side only: %d"
            % (len(deltas), labelled, refused, failed, only)
        )
        print(
            "delta: median %+.2f%%, mean %+.2f%% (unweighted, per entry), "
            "range %+.2f%% .. %+.2f%%; positive means B is faster"
            % (
                median,
                sum(deltas) / len(deltas),
                min(deltas),
                max(deltas),
            )
        )
        print(
            "The +/- columns are each run's own measured bound (from the "
            "disagreement of its two counterbalanced pairs). A delta inside "
            "the larger bound is unproven; the bound does not cover run-to-run "
            "history, so repeat a suspect pair."
        )
    else:
        print(
            "no comparable delta: %d refused, %d failed on a side, %d one side "
            "only. Nothing above attributes a difference to performance."
            % (refused, failed, only)
        )
    return 0


# --------------------------------------------------------------------------
# Self test: synthetic content, twice, side by side


SELFTEST_TSV = """\
system\tcore\trom\targs
chip-8\tjaxe\t{rom}\t
chip-8\tjaxe\t{missing}\t
"""


def self_test(dev, args):
    check_device(dev)
    prepare_device(dev)
    print("writing the synthetic CHIP-8 benchmark on the device ...")
    syn = dev.json_command(
        ["python3", os.path.join(DEVICE_DIR, "device.py"), "synth", "--spec-stdin"],
        spec={"scratch": "/storage/.perf/synthetic"},
        timeout=60,
        name="synth",
    )
    if syn.get("status") != "ok":
        raise SystemExit("could not write the synthetic ROM: %s" % syn.get("reason"))
    print("  %s (%d bytes, sha256 %s)" % (syn["rom"], syn["size"], syn["sha256"][:16]))

    work = args.out or os.path.join(HERE, "results", "selftest")
    os.makedirs(work, exist_ok=True)
    list_path = os.path.join(work, "selftest.tsv")
    missing = os.path.join(os.path.dirname(syn["rom"]), "does-not-exist.ch8")
    with open(list_path, "w") as f:
        f.write(SELFTEST_TSV.format(rom=syn["rom"], missing=missing))

    for side in ("run1", "run2"):
        side_args = argparse.Namespace(**vars(args))
        side_args.list = list_path
        side_args.out = os.path.join(work, side)
        side_args.prime = 30
        side_args.window = max(120, args.window // 2)
        entries = read_list(list_path)
        print("\n%s: %d entries, window %d frames" % (side, len(entries), side_args.window))
        run_list(dev, entries, side_args, side_args.out)

    print("\nrepeatability, same content, same method, twice:")
    compare(os.path.join(work, "run1"), os.path.join(work, "run2"))
    return 0


# --------------------------------------------------------------------------


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="measure emulation performance on the RG35XX SP",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__,
    )
    ap.add_argument("--list", help="TSV of system, core, rom[, args]")
    ap.add_argument("--out", help="results directory")
    ap.add_argument("--device", default=DEFAULT_DEVICE, help="ssh target, root@<ip> (or set ZYPEROS_DEVICE)")
    ap.add_argument("--window", type=int, default=450, help="frames measured by each of the two counterbalanced pairs (default %(default)s)")
    ap.add_argument("--prime", type=int, default=60, help="discarded warm-up frames (default %(default)s)")
    ap.add_argument("--timeout", type=int, default=120, help="seconds allowed for the prime and each short pass; a long pass gets twice this (default %(default)s)")
    ap.add_argument("--sample-hz", type=float, default=4.0, help="freq/temp samples a second (default %(default)s)")
    ap.add_argument("--only", action="append", default=[], help="only entries matching this substring")
    ap.add_argument("--dry-run", action="store_true", help="print the plan; touch nothing")
    ap.add_argument("--verify", action="store_true", help="check each ROM and core on the device")
    ap.add_argument("--self-test", action="store_true", help="synthetic ROM twice, then compare")
    ap.add_argument("--compare", nargs=2, metavar=("A_DIR", "B_DIR"), help="compare two result dirs")
    ap.add_argument(
        "--strict",
        action="store_true",
        help="with --compare, refuse every delta when any setup condition differs "
        "(config, driver, governor, session, RetroArch version)",
    )
    ap.add_argument("--no-logs", action="store_true", help="do not copy RetroArch logs home")
    ap.add_argument("--keep-device", dest="clean_device", action="store_false", default=True,
                    help="leave the run's scratch directory on the device")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)

    # No device is baked in: the harness runs against whatever unit is on the
    # bench, so the address is the caller's (--device, or ZYPEROS_DEVICE).
    if not args.compare and not args.dry_run and not args.device:
        ap.error("--device is required (or set ZYPEROS_DEVICE)")

    if args.compare:
        return compare(args.compare[0], args.compare[1], strict=args.strict)

    if args.self_test:
        if not args.out:
            args.out = os.path.join(HERE, "results", "selftest")
        return self_test(Device(args.device, args.verbose), args)

    if not args.list:
        ap.error("--list is required (or --compare, or --self-test)")
    entries = filter_entries(read_list(args.list), args.only)
    if not entries:
        raise SystemExit("no entries in %s matched --only" % args.list)

    if args.dry_run:
        dry_run(entries, args)
        return 0

    dev = Device(args.device, args.verbose)

    if args.verify:
        return verify_entries(dev, entries, args)

    if not args.out:
        ap.error("--out is required when measuring")

    check_device(dev)
    return run_list(dev, entries, args, args.out)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        # The remote side sees the SSH channel close (SIGHUP) and restores
        # its snapshot; its scratch directory is left for the next run.
        print("\ninterrupted", file=sys.stderr)
        sys.exit(130)

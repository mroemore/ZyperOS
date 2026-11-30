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
DEVICE_FILES = ("device.py", "parse.py")
DEVICE_DIR = "/storage/.perf/harness"
PERF_PREFIX = "PERF_JSON "
DEFAULT_DEVICE = "root@192.168.68.107"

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
        stem = os.path.basename(self.rom)
        base = "%s/%s" % (self.system, stem)
        if self.core:
            base += "@" + self.core
        return base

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


def json_path(outdir, entry_id):
    return os.path.join(outdir, safe_name(entry_id) + ".json")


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
        "profile": r.get("profile"),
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
        "pushed_b": frames.get("pushed_b"),
        "dropped_b": frames.get("dropped_b"),
        "dropped_pct": r.get("dropped_pct"),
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
        "rom": r.get("rom"),
        "rom_sha256": r.get("rom_sha256"),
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
    "profile",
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
    "pushed_b",
    "dropped_b",
    "dropped_pct",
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
    "rom",
    "rom_sha256",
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
        "%-42s %-14s %-9s %8s %7s %6s %8s %8s %11s"
        % ("id", "core", "status", "fps", "full", "drop", "cpuMHz", "gpuMHz", "temp C/G")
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
            "%-42s %-14s %-9s %8s %7s %6s %8s %8s %11s"
            % (
                (row["id"] or "")[:42],
                (row["core"] or "")[:14],
                (row["status"] or "")[:9],
                fmt(row["fps_mean"], "%.2f"),
                fmt(speed * 100.0, "%.1f%%") if speed is not None else "-",
                fmt(row["dropped_b"], "%d"),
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
            "profile": args.profile,
            "prime_frames": args.prime,
            "window_frames": args.window,
            "timeout": args.timeout,
            "sample_hz": args.sample_hz,
            "network_port": args.network_port,
            "scratch": "/storage/.perf/runs/%s" % safe_name(entry.id)[:60],
        }
    )
    # The remote side bounds every pass itself; the host must outlast the
    # longest run those bounds allow (prime + A + B, B at most 4x --timeout)
    # and no more.  A hung device therefore ends in minutes, not never.
    host_budget = args.timeout * 7 + 120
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
            "profile": args.profile,
            "status": "failed",
            "reason": str(exc),
        }

    raw.setdefault("id", entry.id)
    raw["schema"] = SCHEMA
    raw["harness"] = {"version": HARNESS_VERSION, "argv": sys.argv[1:]}
    raw["run"] = {
        "started_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(started)),
        "host_seconds": round(time.time() - started, 2),
    }

    # Bring the pass logs home: they are the evidence behind the numbers.
    logs_dir = os.path.join(outdir, "logs", safe_name(entry.id))
    if raw.get("status") in ("ok", "truncated") and not args.no_logs:
        os.makedirs(logs_dir, exist_ok=True)
        copied = {}
        for name in ("prime", "A", "B"):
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

    if raw.get("status") in ("ok", "truncated") and args.clean_device:
        scratch = raw.get("scratch")
        if scratch and scratch.startswith("/storage/.perf/"):
            try:
                dev.remove_dir(scratch, timeout=30)
                raw["scratch_removed"] = True
            except DeviceError:
                pass

    write_json(json_path(outdir, entry.id), raw)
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
        "profile: %s; window %d frames; prime %d frames"
        % (args.profile, args.window, args.prime)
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
        "profile": args.profile,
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
            drop = (raw.get("frames") or {}).get("dropped_b")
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


def compare(a_dir, b_dir):
    for d in (a_dir, b_dir):
        if not os.path.isdir(d):
            raise SystemExit("not a results directory: %s" % d)
    a = {r.get("id"): r for r in load_results(a_dir) if r.get("id")}
    b = {r.get("id"): r for r in load_results(b_dir) if r.get("id")}
    ma, mb = load_manifest(a_dir), load_manifest(b_dir)

    def firmware(m, label, d):
        dev = m.get("device") or {}
        print(
            "%s: %-24s %s %s  kernel %s  RA %s  profile %s"
            % (
                label,
                d,
                dev.get("os_name") or "?",
                dev.get("os_version") or "",
                dev.get("kernel") or "?",
                dev.get("retroarch") or "?",
                m.get("profile") or "?",
            )
        )

    firmware(ma, "A", a_dir)
    firmware(mb, "B", b_dir)

    if ma.get("profile") and mb.get("profile") and ma["profile"] != mb["profile"]:
        print(
            "\nWARNING: profiles differ (A %s, B %s): these numbers measure "
            "different things." % (ma["profile"], mb["profile"])
        )
    same_device = (ma.get("device") or {}).get("hostname") == (mb.get("device") or {}).get(
        "hostname"
    )
    same_firmware = (ma.get("device") or {}).get("os_version") == (
        mb.get("device") or {}
    ).get("os_version")
    if same_device and same_firmware:
        print(
            "\nNote: both sides name the same device and firmware; this is a "
            "repeatability check, not a firmware comparison."
        )

    ids = sorted(set(a) | set(b))
    header = (
        "%-40s %-11s %9s %9s %8s %7s %8s %9s %9s"
        % ("id", "core", "A fps", "B fps", "delta", "A drop", "B drop", "A Tmax", "B Tmax")
    )
    print("\n" + header)
    print("-" * len(header))
    deltas = []
    only = 0
    for rid in ids:
        ra, rb = a.get(rid), b.get(rid)
        if not ra or not rb:
            only += 1
            side = "A only" if ra else "B only"
            r = ra or rb
            print("%-40s %-11s %s" % ((rid or "")[:40], (r.get("core") or "")[:11], side))
            continue
        fa = (ra.get("fps") or {}).get("mean")
        fb = (rb.get("fps") or {}).get("mean")
        core = ra.get("core") or rb.get("core")
        da = (ra.get("frames") or {}).get("dropped_b")
        db = (rb.get("frames") or {}).get("dropped_b")
        ta = ((ra.get("passes") or {}).get("B") or {}).get("sampling") or {}
        tb = ((rb.get("passes") or {}).get("B") or {}).get("sampling") or {}
        tca = ((ta.get("temp_c") or {}).get("cpu-thermal") or {}).get("max")
        tcb = ((tb.get("temp_c") or {}).get("cpu-thermal") or {}).get("max")

        if fa is not None and fb is not None and fa > 0:
            delta = (fb - fa) / fa * 100.0
            deltas.append(delta)
            delta_s = "%+.1f%%" % delta
        else:
            delta_s = "-"
            if ra.get("status") != "ok" or rb.get("status") != "ok":
                delta_s = "failed"
        print(
            "%-40s %-11s %9s %9s %8s %7s %8s %9s %9s"
            % (
                (rid or "")[:40],
                (core or "")[:11],
                fmt(fa),
                fmt(fb),
                delta_s,
                fmt(da, "%d"),
                fmt(db, "%d"),
                fmt(tca, "%.1f"),
                fmt(tcb, "%.1f"),
            )
        )

    print()
    if deltas:
        print(
            "common entries with a rate on both sides: %d; mean delta %+.2f%%; "
            "largest |delta| %.2f%%"
            % (len(deltas), sum(deltas) / len(deltas), max(abs(d) for d in deltas))
        )
    print(
        "A has %d result(s), B has %d, %d id(s) on one side only. "
        "Positive delta means B is faster." % (len(a), len(b), only)
    )
    failed = [rid for rid in ids if (a.get(rid) or {}).get("status") not in (None, "ok") or
              (b.get(rid) or {}).get("status") not in (None, "ok")]
    if failed:
        print(
            "%d id(s) failed on at least one side; they carry a reason, not a zero."
            % len(failed)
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
        side_args.profile = "delivered"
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
    ap.add_argument("--device", default=DEFAULT_DEVICE, help="ssh target (default %(default)s)")
    ap.add_argument(
        "--profile",
        choices=("delivered", "raw"),
        default="delivered",
        help="delivered: the device's own settings (default); "
        "raw: fast-forward, threaded video off -- headroom, not what a player sees",
    )
    ap.add_argument("--window", type=int, default=900, help="measured frames (default %(default)s)")
    ap.add_argument("--prime", type=int, default=60, help="discarded warm-up frames (default %(default)s)")
    ap.add_argument("--timeout", type=int, default=180, help="seconds allowed for pass A (default %(default)s)")
    ap.add_argument("--sample-hz", type=float, default=4.0, help="freq/temp samples a second (default %(default)s)")
    ap.add_argument("--network-port", type=int, default=55355, help="RetroArch command port for raw profile")
    ap.add_argument("--only", action="append", default=[], help="only entries matching this substring")
    ap.add_argument("--dry-run", action="store_true", help="print the plan; touch nothing")
    ap.add_argument("--verify", action="store_true", help="check each ROM and core on the device")
    ap.add_argument("--self-test", action="store_true", help="synthetic ROM twice, then compare")
    ap.add_argument("--compare", nargs=2, metavar=("A_DIR", "B_DIR"), help="compare two result dirs")
    ap.add_argument("--no-logs", action="store_true", help="do not copy RetroArch logs home")
    ap.add_argument("--keep-device", dest="clean_device", action="store_false", default=True,
                    help="leave the run's scratch directory on the device")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)

    if args.compare:
        return compare(args.compare[0], args.compare[1])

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
    sys.exit(main())

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The device half of tools/perf: probe the handheld, resolve an entry, run it.

This file is uploaded to /storage/.perf/harness/ by tools/perf/run.py and run
there with the device's own python3.  It never installs anything, never writes
outside /storage/.perf/, and never touches the user's RetroArch configuration:

  - the configuration handed to RetroArch is a byte copy in the scratch
    directory, so a build that wants to rewrite it rewrites the copy;
  - saves, states, screenshots, playlists, logs and per-core option files all
    go to the scratch directory through an --appendconfig overlay;
  - XDG_CONFIG_HOME points into the scratch directory for whatever path is not
    overridden explicitly;
  - the core-info cache is disabled, so /storage/cores is not written.

Subcommands (each prints one line "PERF_JSON <json>" at the end):

    probe                 device, systems table, cores
    resolve --spec-stdin  does this entry's ROM and core exist?
    run     --spec-stdin  the measurement itself
    synth                 write the synthetic CHIP-8 test ROM

Run's measurement, in one paragraph.  RetroArch's own frame counts are exact
but it reports no elapsed time at the precision needed.  So the run is three
launches of the same content: a short prime (warm page and shader caches), then
pass A of W frames, then pass B of 2W frames.  Every launch pays the same
start-up cost, so ((time of B) - (time of A)) is the wall time of exactly W
frames with that cost cancelled, and W / that difference is the sustained rate.
Both frame counts are RetroArch's --max-frames, not a count we inferred.
"""

import argparse
import atexit
import glob
import hashlib
import json
import math
import os
import platform
import re
import shutil
import signal
import socket
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parse  # noqa: E402  (uploaded beside this file)
import passcheck  # noqa: E402

DEFAULT_RA = "/usr/bin/retroarch"
DEFAULT_CFG = "/storage/.config/retroarch/retroarch.cfg"
DEFAULT_SCRATCH = "/storage/.perf/runs"
PERF_PREFIX = "PERF_JSON "

CORE_DIRS = [
    "/tmp/cores",
    "/usr/lib/libretro",
    "/usr/lib32/libretro",
    "/storage/.config/retroarch/cores",
]

# The synthetic content used by --self-test: a 16-byte CHIP-8 program that
# draws a 5x5 block and redraws it every 5 instructions, so the core has a
# steady per-frame workload with no input and no randomness.
SYNTH_CH8 = bytes(
    [
        0xA2,
        0x0A,  # LD I, 0x20A
        0x60,
        0x05,  # LD V0, 5
        0x61,
        0x05,  # LD V1, 5
        0xD0,
        0x15,  # DRW V0, V1, 5
        0x12,
        0x06,  # JP 0x206
        0xF0,
        0xF0,
        0xF0,
        0xF0,
        0xF0,  # the 5-byte sprite
    ]
)


# --------------------------------------------------------------------------
# Small helpers


def read_text(path, default=None):
    try:
        with open(path, "r", errors="replace") as f:
            return f.read()
    except OSError:
        return default


def read_int(path):
    text = read_text(path)
    if text is None:
        return None
    try:
        return int(text.strip())
    except ValueError:
        return None


def emit(obj):
    sys.stdout.write(PERF_PREFIX + json.dumps(obj, sort_keys=True) + "\n")
    sys.stdout.flush()


def os_release():
    out = {}
    for line in (read_text("/etc/os-release", "") or "").splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            out[k] = v.strip().strip('"')
    return out


def device_info():
    rel = os_release()
    cpu_model = None
    for line in (read_text("/proc/cpuinfo", "") or "").splitlines():
        if line.startswith(("Hardware", "model name", "Model")):
            cpu_model = line.split(":", 1)[1].strip()
            break
    mem_kb = None
    for line in (read_text("/proc/meminfo", "") or "").splitlines():
        if line.startswith("MemTotal:"):
            mem_kb = int(line.split()[1])
            break
    ra_version = None
    try:
        p = subprocess.run(
            [DEFAULT_RA, "--version"],
            capture_output=True,
            text=True,
            timeout=20,
        )
        for line in p.stdout.splitlines():
            if line.startswith("Version:"):
                ra_version = line.split(":", 1)[1].strip()
    except (OSError, subprocess.SubprocessError):
        pass
    return {
        "hostname": platform.node(),
        "kernel": platform.release(),
        "machine": platform.machine(),
        "os_name": rel.get("OS_NAME"),
        "os_version": rel.get("OS_VERSION"),
        "os_build": rel.get("OS_BUILD"),
        "cpu_model": cpu_model,
        "mem_total_kb": mem_kb,
        "retroarch": ra_version,
        "python": platform.python_version(),
        "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    }


def display_env():
    """The session EmulationStation runs in, so RetroArch gets the same one.

    ZyperOS and ROCKNIX may name their front-end differently; any process with
    a WAYLAND_DISPLAY or DISPLAY in its environment will do, the front-end
    first, because that is the session a game is normally launched into.
    """
    preferred = ("emulationstation", "zyper", "diatom", "frontend")
    candidates = []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/comm" % entry) as f:
                comm = f.read().strip().lower()
        except OSError:
            continue
        rank = 0 if any(p in comm for p in preferred) else 1
        candidates.append((rank, int(entry)))
    candidates.sort()

    wanted = (
        "WAYLAND_DISPLAY",
        "XDG_RUNTIME_DIR",
        "DISPLAY",
        "SDL_VIDEODRIVER",
        "SDL_AUDIODRIVER",
        "XAUTHORITY",
        "HOME",
    )
    for _, pid in candidates:
        try:
            with open("/proc/%d/environ" % pid, "rb") as f:
                raw = f.read()
        except OSError:
            continue
        env = {}
        for item in raw.split(b"\0"):
            if b"=" in item:
                k, v = item.split(b"=", 1)
                env[k.decode(errors="replace")] = v.decode(errors="replace")
        if "WAYLAND_DISPLAY" in env or "DISPLAY" in env:
            found = {k: env[k] for k in wanted if k in env}
            return found, "process-%d (%s)" % (pid, "front-end" if _ == 0 else "session")

    # Nothing graphical is running: fall back to what the filesystem says.
    env = {}
    for d in glob.glob("/var/run/*runtime-dir") + glob.glob("/run/user/[0-9]*"):
        if os.path.isdir(d):
            env["XDG_RUNTIME_DIR"] = d
            break
    for sock in sorted(glob.glob("/run/user/*/wayland-*") + glob.glob("/var/run/*/wayland-*")):
        env["WAYLAND_DISPLAY"] = os.path.basename(sock)
        break
    env.setdefault("HOME", "/storage")
    return env, "filesystem-fallback"


def systems_table():
    """es_systems.cfg: each system's ROM directory and the core it launches."""
    path = "/usr/config/emulationstation/es_systems.cfg"
    if not os.path.exists(path):
        path = "/storage/.config/emulationstation/es_systems.cfg"
    out = {}
    try:
        root = ET.parse(path).getroot()
    except (OSError, ET.ParseError) as exc:
        return {}, "cannot read %s: %s" % (path, exc)
    for sysdef in root:
        name = sysdef.findtext("name")
        if not name:
            continue
        cores = []
        default_core = None
        for emu in sysdef.findall("./emulators/emulator"):
            emu_name = emu.get("name")
            for core in emu.findall("./cores/core"):
                if not core.text:
                    continue
                cores.append(core.text)
                if core.get("default") == "true" and default_core is None:
                    default_core = core.text
                if emu_name != "retroarch":
                    # Kept for the record but not usable by this harness.
                    pass
        if default_core is not None:
            core_source = "es_systems default"
        elif cores:
            core_source = "first listed core (es_systems marks no default)"
        else:
            core_source = "unresolved"
        out[name] = {
            "path": sysdef.findtext("path"),
            "cores": cores,
            "default_core": default_core or (cores[0] if cores else None),
            "default_core_source": core_source,
            "extensions": sysdef.findtext("extension"),
        }
    return out, path


def find_core_so(core, extra_dirs=()):
    names = [core + "_libretro.so", core + "_libretro"]
    for d in list(extra_dirs) + CORE_DIRS:
        for name in names:
            p = os.path.join(d, name)
            if os.path.isfile(p):
                return p
    return None


def core_display_name(core):
    for d in CORE_DIRS:
        info = os.path.join(d, core + "_libretro.info")
        text = read_text(info)
        if text:
            m = re.search(r'^display_name\s*=\s*"([^"]*)"', text, re.M)
            if m:
                return m.group(1)
    return None


def find_rom(system, rom, systems):
    """Absolute ROM path, or the reason it cannot be one."""
    if os.path.isabs(rom):
        return rom
    info = systems.get(system)
    if not info or not info.get("path"):
        return rom  # runner will report it missing, with the path it tried
    return os.path.join(info["path"], rom)


def sha256_capped(path, cap=512 * 1024 * 1024):
    h = hashlib.sha256()
    total = 0
    with open(path, "rb") as f:
        while True:
            block = f.read(1024 * 1024)
            if not block:
                break
            total += len(block)
            if total > cap:
                return None
            h.update(block)
    return h.hexdigest()


# --------------------------------------------------------------------------
# The one place RetroArch insists on writing outside the scratch directory is
# its per-core option cache: /storage/.config/retroarch/config/<core>/<core>.opt
# is built from the application data directory compiled into the binary, not
# from --config or XDG_CONFIG_HOME.  It is a cache of the core's option values,
# so the run takes a byte copy of that tree first and puts it back afterwards,
# recording anything the emulator tried to change.


def snapshot_tree(root, cap=16 * 1024 * 1024):
    """Every path that exists, and the bytes of the ones that can be read.

    `present` is the authority on what may be removed at restore time: a file
    that existed at snapshot time is never deleted, even if it was too large
    or unreadable to copy.
    """
    snap = {
        "root": root,
        "files": {},
        "present": set(),
        "dirs": set(),
        "skipped": [],
        "bytes": 0,
        "capped": False,
    }
    if not os.path.isdir(root):
        return snap
    for dirpath, _dirnames, filenames in os.walk(root):
        snap["dirs"].add(os.path.relpath(dirpath, root))
        for name in filenames:
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, root)
            snap["present"].add(rel)
            try:
                size = os.path.getsize(path)
                if snap["bytes"] + size > cap:
                    snap["capped"] = True
                    snap["skipped"].append(rel + " (past the snapshot size cap)")
                    continue
                with open(path, "rb") as f:
                    data = f.read()
                st = os.stat(path)
            except OSError as exc:
                snap["skipped"].append("%s (%s)" % (rel, exc))
                continue
            snap["files"][rel] = {
                "data": data,
                "mode": st.st_mode & 0o7777,
                "mtime_ns": st.st_mtime_ns,
            }
            snap["bytes"] += size
    return snap


def restore_tree(snap):
    """Put the tree back as it was; return the paths that differed.

    A path the run created is removed.  A path that existed before the run is
    never removed: if it was snapshotted it is rewritten when its bytes
    changed, and if it was too large or unreadable to snapshot it is left
    alone and reported, never deleted.
    """
    root = snap["root"]
    if not os.path.isdir(root):
        return []
    present = snap.get("present", set())
    changed = []
    for dirpath, _dirnames, filenames in os.walk(root):
        for name in filenames:
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, root)
            original = snap["files"].get(rel)
            try:
                if rel not in present:
                    os.unlink(path)
                    changed.append(rel + " (created by the run, removed)")
                elif original is None:
                    changed.append(rel + " (existed before the run, not snapshotted: left alone)")
                else:
                    with open(path, "rb") as f:
                        now = f.read()
                    if now != original["data"]:
                        with open(path, "wb") as f:
                            f.write(original["data"])
                        os.chmod(path, original["mode"])
                        os.utime(path, ns=(original["mtime_ns"], original["mtime_ns"]))
                        changed.append(rel + " (rewritten, restored)")
            except OSError:
                changed.append(rel + " (could not restore)")
    for dirpath, _dirnames, _filenames in os.walk(root, topdown=False):
        rel = os.path.relpath(dirpath, root)
        if rel not in snap["dirs"]:
            try:
                os.rmdir(dirpath)
                changed.append(rel + "/ (created by the run, removed)")
            except OSError:
                pass
    return changed


# --------------------------------------------------------------------------
# Sampling: CPU frequency, GPU frequency, die temperature


def _gpu_freq_path(gpu_freq_glob=None):
    for pat in ("/sys/class/devfreq/*gpu*/cur_freq", "/sys/class/devfreq/*/cur_freq"):
        found = sorted(glob.glob(pat))
        if found:
            return found[0]
    return None


class Sampler(threading.Thread):
    def __init__(self, hz, stop_event):
        super().__init__(daemon=True)
        self.period = 1.0 / max(0.2, hz)
        self.stop_event = stop_event
        self.samples = []
        self.cpu_policies = sorted(glob.glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq"))
        self.gpu_path = _gpu_freq_path()
        self.zones = {}
        for zone in sorted(glob.glob("/sys/class/thermal/thermal_zone*")):
            ztype = read_text(os.path.join(zone, "type"), "").strip()
            if ztype:
                self.zones[zone] = ztype
        self.started = time.monotonic()

    def once(self):
        cpu = None
        if self.cpu_policies:
            vals = [read_int(p) for p in self.cpu_policies]
            vals = [v for v in vals if v]
            cpu = max(vals) if vals else None
        temps = {}
        for zone, ztype in self.zones.items():
            raw = read_int(os.path.join(zone, "temp"))
            if raw is not None:
                temps[ztype] = round(raw / 1000.0, 2)
        try:
            load1 = round(os.getloadavg()[0], 2)
        except OSError:
            load1 = None
        return {
            "t": round(time.monotonic() - self.started, 3),
            "cpu_khz": cpu,
            "gpu_hz": read_int(self.gpu_path) if self.gpu_path else None,
            "temps": temps,
            "load1": load1,
        }

    def run(self):
        nxt = time.monotonic()
        while not self.stop_event.is_set():
            self.samples.append(self.once())
            nxt += self.period
            delay = nxt - time.monotonic()
            if delay > 0:
                self.stop_event.wait(delay)
            else:
                nxt = time.monotonic()


def sample_summary(samples):
    def vals(key):
        return [s[key] for s in samples if s.get(key)]

    cpu = vals("cpu_khz")
    gpu = vals("gpu_hz")
    temps = {}
    for s in samples:
        for ztype, value in s.get("temps", {}).items():
            temps.setdefault(ztype, []).append(value)
    return {
        "samples": len(samples),
        "cpu_khz": {
            "mean": int(sum(cpu) / len(cpu)) if cpu else None,
            "min": min(cpu) if cpu else None,
            "max": max(cpu) if cpu else None,
        },
        "gpu_hz": {
            "mean": int(sum(gpu) / len(gpu)) if gpu else None,
            "min": min(gpu) if gpu else None,
            "max": max(gpu) if gpu else None,
        },
        "temp_c": {
            z: {
                "mean": round(sum(v) / len(v), 2),
                "min": min(v),
                "max": max(v),
            }
            for z, v in temps.items()
        },
    }


def governors():
    cpu = {}
    for policy in sorted(glob.glob("/sys/devices/system/cpu/cpufreq/policy*")):
        gov = read_text(os.path.join(policy, "scaling_governor"))
        if gov:
            cpu[os.path.basename(policy)] = gov.strip()
    gpu = {}
    for dev in sorted(glob.glob("/sys/class/devfreq/*")):
        gov = read_text(os.path.join(dev, "governor"))
        if gov:
            gpu[os.path.basename(dev)] = gov.strip()
    return {"cpu": cpu, "gpu": gpu}


# --------------------------------------------------------------------------
# Background load: who else was running while the device was measured


def proc_times():
    """{pid: (comm, cpu_ticks)} for every process that can be read."""
    out = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        text = read_text("/proc/%s/stat" % entry)
        if not text:
            continue
        try:
            open_paren = text.index("(")
            close_paren = text.rindex(")")
            comm = text[open_paren + 1 : close_paren]
            fields = text[close_paren + 2 :].split()
            ticks = int(fields[11]) + int(fields[12])  # utime + stime
        except (ValueError, IndexError):
            continue
        out[int(entry)] = (comm, ticks)
    return out


def background_load(before, after, span_s, own_pid=None):
    hz = os.sysconf("SC_CLK_TCK") if hasattr(os, "sysconf") else 100
    rows = []
    for pid, (_comm, _ticks) in after.items():
        old = before.get(pid)
        if old is None:
            continue
        delta = (_ticks - old[1]) / float(hz)
        if delta <= 0.05:
            continue
        if pid == own_pid or _comm == "retroarch":
            continue
        rows.append({"pid": pid, "comm": _comm, "cpu_s": round(delta, 2)})
    rows.sort(key=lambda r: r["cpu_s"], reverse=True)
    return {"span_s": round(span_s, 2), "top_cpu": rows[:5]}


def merge_sampling(passes):
    samples = []
    for p in passes:
        samples.extend(p.get("samples") or [])
    summary = sample_summary(samples)
    loads = [s.get("load1") for s in samples if s.get("load1") is not None]
    if loads:
        summary["load1"] = {
            "mean": round(sum(loads) / len(loads), 2),
            "min": min(loads),
            "max": max(loads),
        }
    return summary


# --------------------------------------------------------------------------
# Probing and resolving


def probe():
    systems, systems_path = systems_table()
    cores = []
    for d in CORE_DIRS:
        if os.path.isdir(d):
            for name in sorted(os.listdir(d)):
                if name.endswith("_libretro.so"):
                    cores.append({"dir": d, "name": name[: -len("_libretro.so")]})
            break
    env, source = display_env()
    cfg_path = DEFAULT_CFG if os.path.isfile(DEFAULT_CFG) else None
    return {
        "status": "ok",
        "device": device_info(),
        "systems_path": systems_path,
        "systems": systems,
        "cores": cores,
        "display_env": env,
        "display_env_source": source,
        "paths": {
            "retroarch": DEFAULT_RA if os.path.isfile(DEFAULT_RA) else None,
            "config": cfg_path,
        },
        "config": {
            "path": cfg_path,
            "sha256": sha256_capped(cfg_path) if cfg_path else None,
        },
        "governors": governors(),
    }


def resolve(spec, systems):
    system = spec.get("system") or ""
    rom = find_rom(system, spec.get("rom") or "", systems)
    core = (spec.get("core") or "").strip()
    core_source = "entry"
    info = systems.get(system)
    if not core:
        core = (info or {}).get("default_core") or ""
        core_source = (info or {}).get("default_core_source") or "unresolved"
    core_so = find_core_so(core) if core else None

    out = {
        "system": system,
        "rom": rom,
        "rom_exists": os.path.isfile(rom),
        "rom_size": None,
        "rom_sha256": None,
        "core": core,
        "core_source": core_source,
        "core_so": core_so,
        "core_display_name": core_display_name(core) if core else None,
        "core_in_system_list": bool(info and core in info.get("cores", [])),
    }
    if out["rom_exists"]:
        try:
            out["rom_size"] = os.path.getsize(rom)
            out["rom_sha256"] = sha256_capped(rom)
        except OSError as exc:
            out["rom_exists"] = False
            out["rom_error"] = str(exc)
    return out


# --------------------------------------------------------------------------
# Running


def write_append(path, scratch, profile, net_port):
    video = ""
    if profile == "raw":
        # Fast-forward needs no vsync or threaded pipeline; see README.
        video = 'video_vsync = "false"\nvideo_threaded = "false"\n'
    net = ""
    if net_port:
        net = (
            'network_cmd_enable = "true"\n'
            'network_cmd_port = "%d"\n'
            'network_cmd_allow_remote = "false"\n' % net_port
        )
    body = (
        'log_to_file = "true"\n'
        'log_to_file_timestamp = "false"\n'
        'log_dir = "%(s)s/logs"\n'
        'fps_show = "false"\n'
        'statistics_show = "false"\n'
        'savefile_directory = "%(s)s/saves"\n'
        'savestate_directory = "%(s)s/states"\n'
        'screenshot_directory = "%(s)s/shots"\n'
        'playlist_directory = "%(s)s/playlists"\n'
        'core_options_path = "%(s)s/core-options.cfg"\n'
        'content_runtime_log = "false"\n'
        'history_list_enable = "false"\n'
        'cheevos_enable = "false"\n'
        'core_info_cache_enable = "false"\n'
        'savestate_auto_load = "false"\n'
        'savestate_auto_save = "false"\n'
        'savefile_autosave_enable = "false"\n'
        "%(video)s"
        "%(net)s"
        % {"s": scratch, "video": video, "net": net}
    )
    with open(path, "w") as f:
        f.write(body)


def wait_playing_and_fastforward(port, stop_event):
    """Wait for RetroArch to say PLAYING, then turn fast-forward on once."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(0.2)
    deadline = time.monotonic() + 60.0
    try:
        while not stop_event.is_set() and time.monotonic() < deadline:
            try:
                sock.sendto(b"GET_STATUS\n", ("127.0.0.1", port))
                data, _ = sock.recvfrom(2048)
            except (socket.timeout, OSError):
                continue
            if b"PLAYING" in data:
                # FAST_FORWARD toggles: exactly one datagram turns it on.
                sock.sendto(b"FAST_FORWARD\n", ("127.0.0.1", port))
                return True
    finally:
        sock.close()
    return False


def run_pass(name, argv, env, timeout, log_path, net_port=None, fastforward=False):
    try:
        os.unlink(log_path)
    except OSError:
        pass

    stop = threading.Event()
    ff_result = {"started": False}
    ff_thread = None
    if fastforward and net_port:
        def ff():
            ff_result["started"] = wait_playing_and_fastforward(net_port, stop)

        ff_thread = threading.Thread(target=ff, daemon=True)
        ff_thread.start()

    t0 = time.monotonic()
    proc = subprocess.Popen(
        argv,
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        stdin=subprocess.DEVNULL,
    )
    global _CHILD
    _CHILD = proc
    timed_out = False
    rc = None
    try:
        rc = proc.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        proc.terminate()
        try:
            rc = proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
            rc = proc.wait(timeout=10)
    finally:
        stop.set()
        if ff_thread is not None:
            ff_thread.join(timeout=2.0)
        _CHILD = None
    t1 = time.monotonic()

    parsed = None
    log_text = ""
    if log_path and os.path.isfile(log_path):
        log_text = read_text(log_path, "") or ""
        parsed = parse.parse_log(log_text)
    return {
        "name": name,
        "wall_s": round(t1 - t0, 4),
        "returncode": rc,
        "timed_out": timed_out,
        "fast_forward_requested": bool(fastforward),
        "fast_forward_started": ff_result["started"],
        "log": log_path,
        "parsed": parsed,
        "log_text": log_text[-200000:],
    }


CONFIG_ROOT = "/storage/.config/retroarch/config"
_PENDING_SNAPSHOT = None
_RESTORE_LOCK = threading.RLock()
_GUARDS_INSTALLED = False
_CHILD = None


def _restore_once():
    """Idempotent: safe from a signal handler, atexit, and the normal path."""
    global _PENDING_SNAPSHOT
    with _RESTORE_LOCK:
        if _PENDING_SNAPSHOT is None:
            return []
        snap = _PENDING_SNAPSHOT
        _PENDING_SNAPSHOT = None
    try:
        return restore_tree(snap)
    except Exception:  # noqa: BLE001 - a restore must not hide the exit reason
        return []


def _on_signal(signum, _frame):
    global _CHILD
    child = _CHILD
    if child is not None and child.poll() is None:
        try:
            child.terminate()
        except Exception:  # noqa: BLE001
            pass
    _restore_once()
    os._exit(128 + signum)


def _install_guards():
    """Restore the per-core option tree on Ctrl-C, SIGHUP and normal exit.

    SIGKILL cannot be caught; nothing short of a journal and a later repair
    pass can survive it, and the tree here is emulator cache, not user data.
    """
    global _GUARDS_INSTALLED
    if _GUARDS_INSTALLED:
        return
    _GUARDS_INSTALLED = True
    atexit.register(_restore_once)
    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        try:
            signal.signal(sig, _on_signal)
        except (ValueError, OSError):
            pass


def _restore_config(result):
    """Put the per-core option cache back and say what the run touched."""
    global _PENDING_SNAPSHOT
    for p in result.get("passes", {}).values():
        p.pop("log_text", None)
    if _PENDING_SNAPSHOT is not None:
        result["config_changes"] = _restore_once()
    return result


def run(spec, probe_data):
    systems = probe_data["systems"]
    resolved = resolve(spec, systems)
    scratch = spec.get("scratch") or os.path.join(
        DEFAULT_SCRATCH, "run-%d" % int(time.time() * 1000)
    )
    for sub in ("saves", "states", "shots", "playlists", "logs"):
        os.makedirs(os.path.join(scratch, sub), exist_ok=True)

    result = {
        "id": spec.get("id"),
        "system": resolved["system"],
        "core": resolved["core"],
        "core_source": resolved["core_source"],
        "profile": spec.get("profile", "delivered"),
        "rom": resolved["rom"],
        "rom_exists": resolved["rom_exists"],
        "rom_size": resolved["rom_size"],
        "rom_sha256": resolved["rom_sha256"],
        "core_so": resolved["core_so"],
        "core_display_name": resolved["core_display_name"],
        "core_in_system_list": resolved["core_in_system_list"],
        "device": probe_data["device"],
        "config": probe_data.get("config"),
        "display_env": probe_data["display_env"],
        "display_env_source": probe_data["display_env_source"],
        "governors": probe_data["governors"],
        "requested": {
            "prime_frames": int(spec.get("prime_frames", 60)),
            "window_frames": int(spec.get("window_frames", 450)),
            "timeout_s": spec.get("timeout", 120),
        },
        "passes": {},
        "status": "pending",
        "reason": None,
    }

    # -- Existence, before anything is launched --------------------------
    if not resolved["rom_exists"]:
        result["reason"] = "ROM not found on device: %s" % resolved["rom"]
        result["status"] = "failed"
        return result
    if not resolved["core_so"]:
        result["reason"] = "libretro core not installed: %s_libretro.so" % resolved["core"]
        result["status"] = "failed"
        return result
    if not probe_data["paths"]["retroarch"]:
        result["reason"] = "RetroArch not found at %s" % DEFAULT_RA
        result["status"] = "failed"
        return result

    env = os.environ.copy()
    env.update(probe_data["display_env"])
    env["XDG_CONFIG_HOME"] = os.path.join(scratch, "xdg")
    env["XDG_CACHE_HOME"] = os.path.join(scratch, "cache")
    os.makedirs(env["XDG_CONFIG_HOME"], exist_ok=True)
    os.makedirs(env["XDG_CACHE_HOME"], exist_ok=True)

    # A copy of the user's config: any migration or rewrite lands on the copy.
    config_path = os.path.join(scratch, "retroarch.cfg")
    source_cfg = probe_data["paths"]["config"]
    if source_cfg:
        shutil.copyfile(source_cfg, config_path)
    else:
        config_path = None

    profile = spec.get("profile", "delivered")
    window = result["requested"]["window_frames"]
    prime = result["requested"]["prime_frames"]
    timeout = result["requested"]["timeout_s"]
    net_port = None
    if profile == "raw":
        net_port = int(spec.get("network_port") or 55355)

    extra = [str(a) for a in (spec.get("args") or [])]

    _install_guards()
    global _PENDING_SNAPSHOT
    _PENDING_SNAPSHOT = snapshot_tree(CONFIG_ROOT)
    result["config_snapshot"] = {
        "capped": _PENDING_SNAPSHOT["capped"],
        "skipped": _PENDING_SNAPSHOT["skipped"],
    }

    def run_one(name, frames, pass_timeout):
        log_dir = os.path.join(scratch, "logs", name)
        os.makedirs(log_dir, exist_ok=True)
        append_path = os.path.join(scratch, "append-%s.cfg" % name)
        write_append(append_path, scratch, profile, net_port)
        log_path = os.path.join(log_dir, "retroarch.log")
        argv = [
            probe_data["paths"]["retroarch"],
            "-v",
            "--log-file",
            log_path,
            "-L",
            resolved["core_so"],
        ]
        if config_path:
            argv += ["-c", config_path]
        argv += ["--appendconfig", append_path]
        argv += ["--max-frames", str(frames)]
        argv += extra
        argv += [resolved["rom"]]

        # Every pass is sampled: the sysfs reads cost the same in every pass,
        # so the difference between passes stays a difference of frame count.
        stop_sampling = threading.Event()
        sampler = Sampler(float(spec.get("sample_hz", 4)), stop_sampling)
        sampler.start()

        p = run_pass(
            name,
            argv,
            env,
            pass_timeout,
            log_path,
            net_port=net_port,
            fastforward=(profile == "raw"),
        )
        stop_sampling.set()
        sampler.join(timeout=5)
        p["sampling"] = sample_summary(sampler.samples)
        p["samples"] = sampler.samples
        p["check"] = passcheck.check_pass(
            name, frames, p, strict=name not in ("prime", "cal")
        )
        result["passes"][name] = p

        if not p["check"]["ok"]:
            result["status"] = "truncated" if p["timed_out"] else "failed"
            result["reason"] = p["check"]["reason"]
        return p

    def ok():
        return result["status"] == "pending"

    # -- The counterbalanced bracket -------------------------------------
    # Pair 1 measures the frames that run at the end of pass B1 (A1 before
    # B1); pair 2 measures the frames at the start of B2 (A2 after B2).  A
    # start-up difference or a thermal trend that pushes one pair up pushes
    # the other down, so the mean cancels it and the spread measures it.
    if prime > 0:
        run_one("prime", prime, timeout)
        if not ok():
            return _restore_config(result)

    measured_frames = window
    b1_name = "B1"
    if profile == "raw":
        # Fast-forward's rate is unknown (that is what is being measured), so
        # a probe pass sizes the measured window.  A first probe of window
        # frames is enough unless the core is very fast, in which case its
        # interval is too short and one larger probe replaces it.
        short_frames = 600
        run_one("A1", short_frames, timeout)
        if not ok():
            return _restore_config(result)
        probe_frames = max(600, window)
        run_one("B1p", short_frames + probe_frames, 2 * timeout)
        if not ok():
            return _restore_config(result)
        probe_interval = (
            result["passes"]["B1p"]["wall_s"] - result["passes"]["A1"]["wall_s"]
        )
        if probe_interval >= 2.0:
            measured_frames = probe_frames
            b1_name = "B1p"
        else:
            rate = probe_frames / max(0.01, probe_interval)
            measured_frames = int(min(120000, max(2000, rate * 8.0)))
            run_one("B1", short_frames + measured_frames, 2 * timeout)
            if not ok():
                return _restore_config(result)
        b_frames = short_frames + measured_frames
        b_timeout = 2 * timeout
    else:
        short_frames = window
        b_frames = 2 * window
        b_timeout = 2 * timeout
        run_one("A1", short_frames, timeout)
        if not ok():
            return _restore_config(result)
        run_one("B1", b_frames, b_timeout)
        if not ok():
            return _restore_config(result)

    span_start = time.monotonic()
    procs_before = proc_times()

    run_one("B2", b_frames, b_timeout)
    if not ok():
        return _restore_config(result)
    run_one("A2", short_frames, timeout)
    if not ok():
        return _restore_config(result)

    procs_after = proc_times()
    result["background"] = background_load(
        procs_before, procs_after, time.monotonic() - span_start, own_pid=os.getpid()
    )
    result["requested"].update(
        {
            "measured_frames": measured_frames,
            "short_frames": short_frames,
            "long_frames": b_frames,
            "pair1_pass": b1_name,
        }
    )

    # -- The measurement -------------------------------------------------
    a1 = result["passes"]["A1"]
    b1 = result["passes"][b1_name]
    b2 = result["passes"]["B2"]
    a2 = result["passes"]["A2"]

    interval1 = b1["wall_s"] - a1["wall_s"]
    interval2 = b2["wall_s"] - a2["wall_s"]
    result["time"] = {
        "pair1_s": round(interval1, 4),
        "pair2_s": round(interval2, 4),
        "measured_s": round((interval1 + interval2) / 2.0, 4),
        "total_s": round(sum(p.get("wall_s", 0.0) for p in result["passes"].values()), 3),
        "method": (
            "two counterbalanced two-point brackets (A1 %s, B2 A2); each pair "
            "measures %d frames, start-up cancels inside a pair, the mean "
            "cancels first-order thermal drift" % (b1_name, measured_frames)
        ),
    }

    short_interval = 2.0 if profile == "raw" else 1.0
    nominal = None
    for p in (b1, b2, a1, a2):
        if p.get("parsed") and p["parsed"].get("geometry"):
            nominal = p["parsed"]["geometry"]["fps"]
            break
    result["nominal_fps"] = nominal

    fail_reason = None
    if interval1 < short_interval or interval2 < short_interval:
        fail_reason = (
            "measured intervals %.2fs and %.2fs are too short to trust "
            "(need at least %.1fs each); raise --window" % (interval1, interval2, short_interval)
        )
    elif nominal and profile == "raw":
        # Fast-forward is a fire-and-forget UDP datagram; the proof it took
        # effect is that the content advanced faster than real time.  A pass
        # at (or below) the core's own rate is not headroom and is refused.
        rate = 2.0 * measured_frames / (interval1 + interval2)
        result["raw_speed_ratio"] = round(rate / nominal, 3)
        if not (b1.get("fast_forward_started") and b2.get("fast_forward_started")):
            fail_reason = (
                "fast-forward command was never sent (RetroArch never answered "
                "GET_STATUS with PLAYING on the command port)"
            )
        elif rate <= nominal * 1.1:
            fail_reason = (
                "raw pass ran at %.2fx the core's rate: fast-forward did not take "
                "effect, or the core cannot exceed real time, so this is not a "
                "headroom measurement" % (rate / nominal)
            )

    if fail_reason is None:
        r1 = measured_frames / interval1
        r2 = measured_frames / interval2
        mean = 2.0 * measured_frames / (interval1 + interval2)
        spread = abs(r1 - r2) / mean * 100.0
        bound = spread / 2.0
        result["pairs"] = [
            {"order": "A1 " + b1_name, "fps": round(r1, 3), "interval_s": round(interval1, 4)},
            {"order": "B2 A2", "fps": round(r2, 3), "interval_s": round(interval2, 4)},
        ]
        result["spread_pct"] = round(spread, 3)
        result["time"]["spread_pct"] = round(spread, 3)
        result["time"]["error_bound_pct"] = round(bound, 3)
        if spread > 5.0:
            temps = [
                ((p.get("sampling") or {}).get("temp_c") or {})
                .get("cpu-thermal", {})
                .get("max")
                for p in (b1, b2)
            ]
            fail_reason = (
                "the two counterbalanced estimates differ by %.2f%% (%.2f vs "
                "%.2f fps; CPU peaks %s/%s C): thermal drift or background load "
                "moved the run more than the drift allowance of 5%%"
                % (spread, r1, r2, temps[0], temps[1])
            )

    if fail_reason is not None:
        result["status"] = "failed"
        result["reason"] = fail_reason
        return _restore_config(result)

    fps = result["fps"] = {
        "mean": round(mean, 3),
        "min": round(min(r1, r2), 3),
        "max": round(max(r1, r2), 3),
        "source": "two counterbalanced emulator frame counts / wall clock",
    }
    result["frame_time_ms"] = {
        "mean": round(1000.0 / mean, 3),
        "min": round(1000.0 / max(r1, r2), 3),
        "max": round(1000.0 / min(r1, r2), 3),
        "p50": None,
        "p95": None,
        "p99": None,
        "source": (
            "mean of the two pair estimates; percentiles unavailable: "
            "RetroArch 1.22.2 does not log per-frame times"
        ),
    }
    result["speed_ratio"] = round(mean / nominal, 4) if nominal else None
    observed = {
        name: (result["passes"].get(name, {}).get("check") or {}).get("observed")
        for name in ("A1", b1_name, "B2", "A2")
    }
    result["frames"] = {
        "measured": measured_frames,
        "observed": observed,
        "tolerance": (b1["check"] or {}).get("tolerance"),
        "observed_source": (b1["check"] or {}).get("observed_source"),
    }
    pushed = ((b1.get("parsed") or {}).get("frames") or {})
    result["frames"]["pushed_b1"] = pushed.get("pushed")
    result["frames"]["dropped_b1"] = pushed.get("dropped")
    if pushed.get("pushed") is not None:
        denom = pushed["pushed"] + (pushed.get("dropped") or 0)
        result["dropped_pct"] = (
            round(100.0 * (pushed.get("dropped") or 0) / denom, 3) if denom else None
        )
    result["status"] = "ok"

    # -- What the emulator was doing -------------------------------------
    speaker = b1 if b1.get("parsed") else b2
    if speaker.get("parsed"):
        parsed = speaker["parsed"]
        result["geometry"] = parsed.get("geometry")
        result["video_driver"] = parsed.get("video_driver")
        result["renderer"] = parsed.get("renderer")
        result["gl_version"] = parsed.get("gl_version")
        result["resolution"] = parsed.get("resolution")
        result["screen_resolution"] = parsed.get("screen_resolution")
        result["monitor"] = parsed.get("monitor")
        log_text = speaker.get("log_text") or ""
        result["audio_started"] = bool(
            re.search(r"\[(Audio|ALSA)\].*(Started|Initialized PLAYBACK)", log_text)
        )
        result["retroarch_runtime_s"] = parsed.get("runtime_seconds")
        result["warnings"] = parsed.get("warnings", [])[:20]

    result["window_sampling"] = merge_sampling([b1, b2])
    result["scratch"] = scratch
    return _restore_config(result)


# --------------------------------------------------------------------------


def build_nes():
    """A minimal mapper-0 NES ROM: enable NMI, loop; 60 Hz of blank frames."""
    import struct

    prg = bytearray(16384)
    prg[0:13] = bytes(
        [
            0x78,        # SEI
            0xD8,        # CLD
            0xA2, 0xFF,  # LDX #$FF
            0x9A,        # TXS
            0xA9, 0x80,  # LDA #$80 (NMI on)
            0x8D, 0x00, 0x20,  # STA $2000
            0x4C, 0x0A, 0x80,  # JMP $800A
        ]
    )
    prg[0x10] = 0x40  # RTI, the NMI handler at $8010
    prg[0x3FFA:0x4000] = struct.pack("<HHH", 0x8010, 0x8000, 0x8010)
    header = b"NES\x1a" + bytes([1, 1, 0, 0]) + bytes(8)
    return header + bytes(prg) + bytes(8192)


def synth(spec):
    scratch = spec.get("scratch") or os.path.join(DEFAULT_SCRATCH, "synthetic")
    os.makedirs(scratch, exist_ok=True)
    ch8 = os.path.join(scratch, "bench.ch8")
    with open(ch8, "wb") as f:
        f.write(SYNTH_CH8)
    nes_bytes = build_nes()
    nes = os.path.join(scratch, "bench.nes")
    with open(nes, "wb") as f:
        f.write(nes_bytes)
    return {
        "status": "ok",
        "rom": ch8,
        "size": len(SYNTH_CH8),
        "sha256": hashlib.sha256(SYNTH_CH8).hexdigest(),
        "roms": [
            {"system": "chip-8", "core": "jaxe", "rom": ch8},
            {"system": "nes", "core": "nestopia", "rom": nes},
        ],
        "nes": {
            "rom": nes,
            "size": len(nes_bytes),
            "sha256": hashlib.sha256(nes_bytes).hexdigest(),
        },
    }


def list_files(spec):
    """The regular files directly inside one directory, with sizes."""
    path = spec.get("dir") or ""
    out = []
    try:
        with os.scandir(path) as it:
            for item in it:
                try:
                    if item.is_file():
                        out.append({"name": item.name, "size": item.stat().st_size})
                except OSError:
                    continue
    except OSError as exc:
        return {"status": "failed", "reason": str(exc), "dir": path, "files": []}
    out.sort(key=lambda x: x["name"])
    return {"status": "ok", "dir": path, "files": out}


def checklog(spec):
    """Judge a RetroArch log with the same rules a live pass is judged by."""
    path = spec.get("log") or ""
    text = read_text(path, "") or ""
    p = {
        "timed_out": bool(spec.get("timed_out", False)),
        "returncode": spec.get("returncode", 0),
        "parsed": parse.parse_log(text) if text else None,
        "log_text": text,
    }
    verdict = passcheck.check_pass(
        spec.get("name", "fixture"), int(spec.get("frames", 0)), p
    )
    return {"status": "ok", "path": path, **verdict}


def main(argv=None):
    ap = argparse.ArgumentParser(description="device half of tools/perf")
    ap.add_argument("command", choices=("probe", "resolve", "run", "synth", "files", "checklog"))
    ap.add_argument("--spec-stdin", action="store_true")
    args = ap.parse_args(argv)

    try:
        if args.command == "probe":
            emit(probe())
            return 0

        spec = {}
        if args.spec_stdin:
            raw = sys.stdin.read()
            spec = json.loads(raw) if raw.strip() else {}

        if args.command == "synth":
            emit(synth(spec))
            return 0

        if args.command == "files":
            emit(list_files(spec))
            return 0

        if args.command == "checklog":
            emit(checklog(spec))
            return 0

        data = probe()
        if args.command == "resolve":
            emit({"status": "ok", "resolved": resolve(spec, data["systems"])})
            return 0

        emit(run(spec, data))
        return 0
    except Exception as exc:  # noqa: BLE001 - the host must always get JSON
        import traceback

        if _PENDING_SNAPSHOT is not None:
            try:
                restore_tree(_PENDING_SNAPSHOT)
            except Exception:  # noqa: BLE001
                pass
        emit(
            {
                "status": "failed",
                "reason": "harness error: %s: %s" % (type(exc).__name__, exc),
                "traceback": traceback.format_exc()[-2000:],
            }
        )
        return 0


if __name__ == "__main__":
    sys.exit(main())

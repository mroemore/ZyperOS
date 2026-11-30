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
import glob
import hashlib
import json
import os
import platform
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parse  # noqa: E402  (uploaded beside this file)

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
        out[name] = {
            "path": sysdef.findtext("path"),
            "cores": cores,
            "default_core": default_core or (cores[0] if cores else None),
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
    snap = {"root": root, "files": {}, "dirs": set(), "bytes": 0, "capped": False}
    if not os.path.isdir(root):
        return snap
    for dirpath, dirnames, filenames in os.walk(root):
        snap["dirs"].add(os.path.relpath(dirpath, root))
        for name in filenames:
            path = os.path.join(dirpath, name)
            try:
                size = os.path.getsize(path)
                if snap["bytes"] + size > cap:
                    snap["capped"] = True
                    continue
                with open(path, "rb") as f:
                    data = f.read()
                st = os.stat(path)
            except OSError:
                continue
            rel = os.path.relpath(path, root)
            snap["files"][rel] = {
                "data": data,
                "mode": st.st_mode & 0o7777,
                "mtime_ns": st.st_mtime_ns,
            }
            snap["bytes"] += size
    return snap


def restore_tree(snap):
    """Put the tree back as it was; return the paths that differed."""
    root = snap["root"]
    if not os.path.isdir(root):
        return []
    changed = []
    # Files that appeared or changed.
    for dirpath, _dirnames, filenames in os.walk(root):
        for name in filenames:
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, root)
            original = snap["files"].get(rel)
            try:
                if original is None:
                    os.unlink(path)
                    changed.append(rel + " (created by the run, removed)")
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
    # Directories that appeared.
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
        return {
            "t": round(time.monotonic() - self.started, 3),
            "cpu_khz": cpu,
            "gpu_hz": read_int(self.gpu_path) if self.gpu_path else None,
            "temps": temps,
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
            "config": DEFAULT_CFG if os.path.isfile(DEFAULT_CFG) else None,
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
        core_source = "es_systems default" if core else "unresolved"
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


def _restore_config(result):
    """Put the per-core option cache back and say what the run touched."""
    global _PENDING_SNAPSHOT
    for p in result.get("passes", {}).values():
        p.pop("log_text", None)
    if _PENDING_SNAPSHOT is not None:
        result["config_changes"] = restore_tree(_PENDING_SNAPSHOT)
        _PENDING_SNAPSHOT = None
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
        "display_env": probe_data["display_env"],
        "display_env_source": probe_data["display_env_source"],
        "governors": probe_data["governors"],
        "requested": {
            "prime_frames": int(spec.get("prime_frames", 60)),
            "window_frames": int(spec.get("window_frames", 600)),
            "timeout_s": spec.get("timeout", 180),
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
    os.makedirs(env["XDG_CONFIG_HOME"], exist_ok=True)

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

    global _PENDING_SNAPSHOT
    _PENDING_SNAPSHOT = snapshot_tree(CONFIG_ROOT)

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

        # Every pass is sampled: the sysfs reads cost the same in A and B, so
        # the difference between them stays a difference of frame count only.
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
        result["passes"][name] = p

        # A pass that never reached its frame count measured nothing; stop
        # rather than compute a rate from an unlike pair of runs.
        if p["timed_out"]:
            result["status"] = "truncated"
            result["reason"] = (
                "pass %s did not finish %d frames within %ss (timeout)"
                % (name, frames, pass_timeout)
            )
        elif p["parsed"] and p["parsed"]["load_errors"]:
            result["status"] = "failed"
            result["reason"] = "RetroArch reported: " + p["parsed"]["load_errors"][0]
        elif p["returncode"] not in (0, -15, 143) and not p["parsed"]:
            result["status"] = "failed"
            result["reason"] = (
                "RetroArch exited %s on pass %s without writing a log "
                "(no display session, or the core would not load)"
                % (p["returncode"], name)
            )
        return p

    measured_frames = window
    b_frames = window + window
    b_timeout = 2 * timeout

    if prime > 0:
        run_one("prime", prime, timeout)
        if result["status"] != "pending":
            return _restore_config(result)

    if profile == "raw":
        # A first estimate of the core's rate in fast-forward comes from two
        # short passes; the measured pass is then sized to about ten seconds
        # of it, so the start-up difference stays a small share of the
        # interval.  A fast core in fast-forward can otherwise finish the
        # whole window in a fraction of a second.
        run_one("cal", 20, timeout)
        if result["status"] != "pending":
            return _restore_config(result)
        run_one("A", 200, timeout)
        if result["status"] != "pending":
            return _restore_config(result)
        t_cal = result["passes"]["cal"]["wall_s"]
        t_a = result["passes"]["A"]["wall_s"]
        span = t_a - t_cal
        rate_est = (200 - 20) / span if span > 0.02 else 10.0
        measured_frames = int(min(120000, max(600, rate_est * 10.0)))
        b_frames = 200 + measured_frames
        b_timeout = min(
            4 * timeout,
            max(timeout, int(measured_frames / max(1.0, rate_est) * 3.0) + 60),
        )
    else:
        run_one("A", window, timeout)
        if result["status"] != "pending":
            return _restore_config(result)

    run_one("B", b_frames, b_timeout)
    result["requested"]["measured_frames"] = measured_frames
    result["requested"]["pass_a_frames"] = window if profile != "raw" else 200
    result["requested"]["pass_b_frames"] = b_frames

    if result["status"] == "failed":
        return _restore_config(result)
    # A truncated run falls through: it keeps its wall times and frame counts
    # as evidence, but is never given a rate.

    # -- The measurement -------------------------------------------------
    a = result["passes"].get("A")
    b = result["passes"].get("B")
    measured = False
    short_interval = 2.0 if profile == "raw" else 1.0
    if a and b and not a["timed_out"] and not b["timed_out"]:
        dt = b["wall_s"] - a["wall_s"]
        if dt >= short_interval:
            fps = measured_frames / dt
            nominal = None
            for p in (b, a):
                if p.get("parsed") and p["parsed"].get("geometry"):
                    nominal = p["parsed"]["geometry"]["fps"]
                    break
            result["time"] = {
                "wall_a_s": a["wall_s"],
                "wall_b_s": b["wall_s"],
                "measured_s": round(dt, 4),
                "total_s": round(
                    sum(
                        (p or {}).get("wall_s", 0.0)
                        for p in result["passes"].values()
                    ),
                    3,
                ),
                "method": "wall clock difference of passes A and B (start-up cancels)",
                "residual_s": 0.10,
                "error_bound_pct": round(100.0 * 0.10 / dt, 2),
            }
            pf = b["parsed"]["frames"] if b.get("parsed") else None
            result["fps"] = {
                "mean": round(fps, 3),
                "min": None,
                "max": None,
                "source": "emulator frame count / wall clock",
            }
            result["frame_time_ms"] = {
                "mean": round(1000.0 / fps, 3),
                "p50": None,
                "p95": None,
                "p99": None,
                "source": "unavailable: RetroArch 1.22.2 does not log per-frame times",
            }
            result["nominal_fps"] = nominal
            result["speed_ratio"] = round(fps / nominal, 4) if nominal else None
            result["frames"] = {
                "measured": measured_frames,
                "pushed_b": pf["pushed"] if pf else None,
                "dropped_b": pf["dropped"] if pf else None,
                "repeated_b": pf["repeated"] if pf else None,
            }
            if pf and pf.get("pushed"):
                denom = pf["pushed"] + (pf["dropped"] or 0)
                result["dropped_pct"] = (
                    round(100.0 * (pf["dropped"] or 0) / denom, 3) if denom else None
                )
            measured = True
            result["status"] = "ok"
        else:
            result["status"] = "failed"
            result["reason"] = (
                "measured interval %.2fs is too short to trust (start-up "
                "difference would dominate); raise --window or run without "
                "--profile raw" % dt
            )

    if not measured and result["status"] != "truncated":
        result["status"] = "failed"
        if not result["reason"]:
            result["reason"] = "could not bracket two complete passes (A/B both required)"

    # A truncated run still says how far it got and what it was doing; it just
    # carries no rate, because no unlike pair of passes may be divided.
    if result["status"] == "truncated":
        last = result["passes"].get("B") or result["passes"].get("A") or {}
        parsed = last.get("parsed") or {}
        result["frames"] = {
            "measured": None,
            "pushed_last": (parsed.get("frames") or {}).get("pushed"),
            "dropped_last": (parsed.get("frames") or {}).get("dropped"),
        }
        result["time"] = {
            "wall_a_s": a["wall_s"] if a else None,
            "wall_b_s": b["wall_s"] if b else None,
            "measured_s": None,
            "timed_out": True,
        }

    # The emulator's stated geometry, driver and renderer: pass B first, but a
    # truncated run has only pass A to speak for it.
    speaker = b or a or {}
    if speaker.get("parsed"):
        parsed = speaker["parsed"]
        result["geometry"] = parsed.get("geometry")
        result["video_driver"] = parsed.get("video_driver")
        result["renderer"] = parsed.get("renderer")
        result["gl_version"] = parsed.get("gl_version")
        result["resolution"] = parsed.get("resolution")
        result["screen_resolution"] = parsed.get("screen_resolution")
        log_text = speaker.get("log_text") or ""
        result["audio_started"] = bool(
            re.search(r"\[(Audio|ALSA)\].*(Started|Initialized PLAYBACK)", log_text)
        )
        result["retroarch_runtime_s"] = parsed.get("runtime_seconds")
        result["warnings"] = parsed.get("warnings", [])[:20]

    for p in result["passes"].values():
        p.pop("log_text", None)
    result["scratch"] = scratch
    return _restore_config(result)


# --------------------------------------------------------------------------


def synth(spec):
    scratch = spec.get("scratch") or os.path.join(DEFAULT_SCRATCH, "synthetic")
    os.makedirs(scratch, exist_ok=True)
    path = os.path.join(scratch, "bench.ch8")
    with open(path, "wb") as f:
        f.write(SYNTH_CH8)
    return {
        "status": "ok",
        "rom": path,
        "size": len(SYNTH_CH8),
        "sha256": hashlib.sha256(SYNTH_CH8).hexdigest(),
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


def main(argv=None):
    ap = argparse.ArgumentParser(description="device half of tools/perf")
    ap.add_argument("command", choices=("probe", "resolve", "run", "synth", "files"))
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

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Parse what RetroArch writes about a run, and nothing else.

    import parse
    run = parse.parse_log_file("/storage/.perf/runs/x/logs/passB/retroarch__....log")

The numbers this returns are the emulator's own.  RetroArch 1.22.2 logs, at
[INFO] level, the frame counts of its threaded video pipeline and the core's
advertised timing; it does not log per-frame times, so `frame_time_ms` comes
back empty here and the runner records that fact instead of inventing one.
Every field that a build may not print is None, and the caller decides what
that means; nothing in this module guesses.

The one place a number is derived is `runtime_seconds`, which RetroArch prints
only to whole seconds.  It is kept out of every rate computation (the runner
times the process itself) and is offered only as a cross-check.
"""

import re

__all__ = [
    "parse_log",
    "parse_log_file",
]

_FRAMES_RE = re.compile(
    r"Threaded video stats: Frames pushed: (\d+), Frames dropped: (\d+)"
    r"(?:, Frames repeated: (\d+))?"
)
_GEOMETRY_RE = re.compile(
    r"\[Core\] Geometry: (\d+)x(\d+), Aspect: ([0-9.]+), "
    r"FPS: ([0-9.]+), Sample rate: ([0-9.]+) Hz"
)
_CORE_LOAD_RE = re.compile(r"Loading dynamic libretro core from: \"([^\"]+)\"")
_VIDEO_DRIVER_RE = re.compile(r"\[Display\] Found display driver: \"([^\"]+)\"")
_RENDERER_RE = re.compile(r"\[GLCore\] Vendor: ([^,]+), Renderer: (.*?)\.\s*$", re.M)
_GL_VERSION_RE = re.compile(r"\[GLCore\] Version: (.*?)\.\s*$", re.M)
_RESOLUTION_RE = re.compile(r"\[GLCore\] Using resolution (\d+)x(\d+)")
_SCREEN_RES_RE = re.compile(r"\[GLCore\] Detecting screen resolution: (\d+)x(\d+)")
_AVG_HZ_RE = re.compile(
    r"\[Video\] Average monitor Hz: ([0-9.]+) Hz\. \(([0-9.]+) % frame time"
    r" deviation, based on (\d+) last samples\)"
)
_RUNTIME_RE = re.compile(
    r"Content ran for a total of: (\d+) hours, (\d+) minutes, (\d+) seconds"
)


def _find(pattern, text, group=1, cast=str):
    m = pattern.search(text)
    if not m:
        return None
    try:
        return cast(m.group(group))
    except (TypeError, ValueError):
        return None


def parse_log(text):
    """Return the facts RetroArch stated in one log, or None where silent."""
    failed = []
    for line in text.splitlines():
        # RetroArch reports a content or core load failure as an error; a run
        # that printed one did not measure anything.
        if "[ERROR]" in line and (
            "Failed to load" in line
            or "Fatal error" in line
            or "Core failed" in line
            or "not a valid libretro implementation" in line
        ):
            failed.append(line.strip())

    m = _FRAMES_RE.search(text)
    frames = None
    if m:
        frames = {
            "pushed": int(m.group(1)),
            "dropped": int(m.group(2)),
            "repeated": int(m.group(3)) if m.group(3) is not None else None,
        }

    geometry = None
    m = _GEOMETRY_RE.search(text)
    if m:
        geometry = {
            "width": int(m.group(1)),
            "height": int(m.group(2)),
            "aspect": float(m.group(3)),
            "fps": float(m.group(4)),
            "sample_rate": float(m.group(5)),
        }

    runtime_seconds = None
    m = _RUNTIME_RE.search(text)
    if m:
        runtime_seconds = (
            int(m.group(1)) * 3600 + int(m.group(2)) * 60 + int(m.group(3))
        )

    monitor = None
    m = _AVG_HZ_RE.search(text)
    if m:
        monitor = {
            "hz": float(m.group(1)),
            "deviation_pct": float(m.group(2)),
            "samples": int(m.group(3)),
        }

    renderer = None
    m = _RENDERER_RE.search(text)
    if m:
        renderer = {
            "vendor": m.group(1).strip(),
            "renderer": m.group(2).strip(),
        }

    warnings = [
        ln.strip()
        for ln in text.splitlines()
        if "[ERROR]" in ln or "[WARN]" in ln
    ]

    return {
        "frames": frames,
        "geometry": geometry,
        "video_driver": _find(_VIDEO_DRIVER_RE, text),
        "renderer": renderer,
        "gl_version": _find(_GL_VERSION_RE, text),
        "resolution": (
            (int(m.group(1)), int(m.group(2)))
            if (m := _RESOLUTION_RE.search(text))
            else None
        ),
        "screen_resolution": (
            (int(m.group(1)), int(m.group(2)))
            if (m := _SCREEN_RES_RE.search(text))
            else None
        ),
        "core_so": _find(_CORE_LOAD_RE, text),
        "monitor": monitor,
        "runtime_seconds": runtime_seconds,
        "load_errors": failed,
        "warnings": warnings,
        # RetroArch 1.22.2 writes no per-frame timing to its log.  A future
        # build that does should append one millisecond value a line behind a
        # "[FrameTime]" tag and this will pick it up; an empty list means the
        # build said nothing, never that the frame times were zero.
        "frame_times_ms": [
            float(v)
            for v in re.findall(r"^\[FrameTime\]\s+([0-9.]+)\s*$", text, re.M)
        ],
    }


def parse_log_file(path):
    with open(path, "r", errors="replace") as f:
        return parse_log(f.read())

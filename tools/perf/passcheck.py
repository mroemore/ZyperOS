#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Is a RetroArch pass a complete, trustworthy measurement?

Pure functions only, so the rules can be tested without a device (see
test_parse.py).  device.py calls check_pass() after every launch and refuses
to compute a rate from a pass that does not pass.

The rules exist because RetroArch flushes its log continuously: a core that
segfaults mid-run leaves a log that looks like a shorter run, and a rate
computed from the requested frame count would then be inflated by however
much of the run was missing.  The observed count is the emulator's own
`Frames pushed`, and it is compared against what was asked for before the
pass counts.  A pass whose frames cannot be observed may not produce a rate
at all: the "content ran for" line is wall-clock play time, not a frame
count, so it cannot stand in for one.
"""

__all__ = ["check_pass", "crash_in_log", "observed_frames"]

# A crash the front-end survived long enough to write about.  The process exit
# status is the primary signal (a segfault kills RetroArch, rc != 0); these
# markers catch a wrapper or a build that logs the fault and exits 0.
CRASH_MARKERS = (
    "segmentation fault",
    "segfault",
    "core dumped",
    "illegal instruction",
    "bus error",
    "aborted (core dumped)",
    "terminate called",
    "[core] fatal error",
    "fatal error: ",
    "signal 11",
    "signal 6",
)

# `Frames pushed` is short of what --max-frames asked for: the last frame is
# not handed to the video thread, and the first frames of a short pass are
# dropped while the video thread initialises (0-14 observed on this device).
# The allowance catches a gross early end (a 900-frame pass that pushed 300)
# without pretending the count is exact.
PUSHED_TOLERANCE = 20


def crash_in_log(text):
    """The crash marker found in a log, or None."""
    if not text:
        return None
    low = text.lower()
    for marker in CRASH_MARKERS:
        if marker in low:
            return marker
    return None


def observed_frames(parsed, requested=0):
    """(count, source, tolerance) from an emulator log, or (None, why, 0).

    Only RetroArch's threaded-video statistics carry a frame count.  The
    `Content ran for a total of` line is wall-clock play time, not emulated
    frames, so it cannot be multiplied by the core's rate; it is used only to
    prove the run reached its normal shutdown.
    """
    if not parsed:
        return None, "no parsed log", 0
    frames = parsed.get("frames") or {}
    if frames.get("pushed") is not None:
        tolerance = max(PUSHED_TOLERANCE, int(round(0.01 * max(1, requested))))
        return int(frames["pushed"]), "retroarch frames pushed", tolerance
    return None, "threaded video off: RetroArch reports no frame count", 0


def check_pass(name, requested, p, strict=True):
    """Judge one launch.

    `p` is run_pass()'s dict: timed_out, returncode, parsed, log_text.
    `strict` is true for every pass whose frames a rate is computed from: such
    a pass must report an observed frame count.  The discarded prime pass may
    be accepted on a clean exit alone.

    Returns {ok, reason, observed, observed_source, tolerance}.
    """
    out = {
        "ok": False,
        "reason": None,
        "observed": None,
        "observed_source": None,
        "tolerance": None,
    }

    if p.get("timed_out"):
        out["reason"] = "pass %s did not finish %d frames in time" % (name, requested)
        return out
    rc = p.get("returncode")
    if rc != 0:
        out["reason"] = "RetroArch exited %s on pass %s (not a clean exit)" % (rc, name)
        return out

    parsed = p.get("parsed")
    if not parsed:
        out["reason"] = (
            "pass %s wrote no RetroArch log (no display session, or the core "
            "would not load)" % name
        )
        return out

    errors = parsed.get("load_errors") or []
    if errors:
        out["reason"] = "RetroArch reported: " + errors[0]
        return out

    crash = crash_in_log(p.get("log_text"))
    if crash:
        out["reason"] = "pass %s log shows a crash (%s)" % (name, crash)
        return out

    count, source, tol = observed_frames(parsed, requested)
    out["observed"] = count
    out["observed_source"] = source
    out["tolerance"] = tol
    if count is None:
        if strict:
            # The rate is frames over time; without an observed count it would
            # be the requested count over time, which a short pass inflates.
            # There is no safe accepting branch for a measured pass.
            out["reason"] = (
                "pass %s reported no frame count (%s); a measured pass must be "
                "one whose count can be observed" % (name, source)
            )
            return out
        clean_shutdown = (
            parsed.get("geometry") is not None
            and parsed.get("runtime_seconds") is not None
        )
        if clean_shutdown:
            out["observed_source"] = "not reported; discarded pass, clean exit"
            out["ok"] = True
        else:
            out["reason"] = (
                "pass %s: %s, and the log does not show a completed run"
                % (name, source)
            )
        return out

    if strict and abs(count - requested) > tol:
        out["reason"] = (
            "pass %s observed %d frames, requested %d (tolerance %d): the pass "
            "ended early or ran more than it was asked to" % (name, count, requested, tol)
        )
        return out

    out["ok"] = True
    return out

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Unit tests for the parts of tools/perf that need no device.

    python3 tools/perf/test_parse.py

The fixtures are RetroArch logs with the shapes that matter: a complete pass,
a pass that stopped early, a log that ends in a segfault, a log with no frame
count at all, and a build whose renderer line has different wording.
"""

import os
import shutil
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import device  # noqa: E402
import parse  # noqa: E402
import passcheck  # noqa: E402

FIX = os.path.join(HERE, "fixtures")


def fixture(name):
    with open(os.path.join(FIX, name), "r") as f:
        return f.read()


def passdict(text, rc=0, timed_out=False):
    return {
        "timed_out": timed_out,
        "returncode": rc,
        "parsed": parse.parse_log(text) if text else None,
        "log_text": text,
    }


class ParseTest(unittest.TestCase):
    def test_normal_log(self):
        p = parse.parse_log(fixture("normal.log"))
        self.assertEqual(p["frames"]["pushed"], 449)
        self.assertEqual(p["frames"]["dropped"], 1)
        self.assertEqual(p["geometry"]["fps"], 60.0)
        self.assertEqual(p["video_driver"], "glcore")
        self.assertEqual(p["renderer"]["renderer"], "Mali-G31 MC1 (Panfrost)")
        self.assertEqual(p["screen_resolution"], (640, 480))
        self.assertEqual(p["runtime_seconds"], 7)

    def test_other_wording_degrades_to_null_not_crash(self):
        p = parse.parse_log(fixture("other_wording.log"))
        self.assertEqual(p["geometry"]["fps"], 60.0)
        self.assertIsNone(p["renderer"])
        self.assertIsNone(p["video_driver"])
        self.assertEqual(p["frames"]["dropped"], 3)

    def test_truncated_log_has_no_frame_count(self):
        p = parse.parse_log(fixture("truncated.log"))
        self.assertIsNone(p["frames"])
        self.assertIsNone(p["runtime_seconds"])


class CheckPassTest(unittest.TestCase):
    def test_complete_pass_accepted(self):
        v = passcheck.check_pass(
            "A1", 450, passdict(fixture("normal.log"))
        )
        self.assertTrue(v["ok"], v["reason"])
        self.assertEqual(v["observed"], 449)

    def test_short_pass_rejected(self):
        v = passcheck.check_pass(
            "B1", 900, passdict(fixture("short.log"))
        )
        self.assertFalse(v["ok"])
        self.assertIn("observed 299", v["reason"])

    def test_segfault_with_nonzero_exit_rejected(self):
        v = passcheck.check_pass(
            "B1", 1200, passdict(fixture("segfault.log"), rc=-11)
        )
        self.assertFalse(v["ok"])
        self.assertIn("exited -11", v["reason"])

    def test_segfault_with_zero_exit_rejected_by_marker(self):
        v = passcheck.check_pass(
            "B1", 1200, passdict(fixture("segfault.log"), rc=0)
        )
        self.assertFalse(v["ok"])
        self.assertIn("crash", v["reason"])

    def test_no_frame_count_rejected(self):
        v = passcheck.check_pass(
            "B1", 900, passdict(fixture("truncated.log"))
        )
        self.assertFalse(v["ok"])
        self.assertIn("reported no frame count", v["reason"])

    def test_measured_pass_without_a_count_is_refused(self):
        # Even a clean, complete-looking log is not enough without an observed
        # count: the rate would fall back to the requested count.
        v = passcheck.check_pass(
            "B1", 35843, passdict(fixture("raw_runtime.log"))
        )
        self.assertFalse(v["ok"])
        self.assertIsNone(v["observed"])
        self.assertIn("reported no frame count", v["reason"])

    def test_discarded_pass_without_a_count_is_accepted(self):
        # The prime pass produces no rate, so a clean exit is enough there.
        v = passcheck.check_pass(
            "prime", 60, passdict(fixture("raw_runtime.log")), strict=False
        )
        self.assertTrue(v["ok"], v["reason"])

    def test_timeout_rejected(self):
        v = passcheck.check_pass(
            "B1", 900, passdict("", timed_out=True)
        )
        self.assertFalse(v["ok"])
        self.assertIn("did not finish", v["reason"])


class RestoreSafetyTest(unittest.TestCase):
    """I3: a file the snapshot could not take is never deleted."""

    def setUp(self):
        self.root = os.path.join(HERE, "test-scratch", "config")
        shutil.rmtree(os.path.join(HERE, "test-scratch"), ignore_errors=True)
        os.makedirs(os.path.join(self.root, "JAXE"))

    def tearDown(self):
        shutil.rmtree(os.path.join(HERE, "test-scratch"), ignore_errors=True)

    def test_unsnapshotted_file_is_left_alone(self):
        big = os.path.join(self.root, "JAXE", "JAXE.opt")
        with open(big, "wb") as f:
            f.write(b"user options, too large for the test cap")
        snap = device.snapshot_tree(self.root, cap=4)
        self.assertTrue(snap["capped"])
        with open(big, "wb") as f:
            f.write(b"rewritten by the emulator")
        created = os.path.join(self.root, "JAXE", "NEW.opt")
        with open(created, "wb") as f:
            f.write(b"created by the emulator")
        device.restore_tree(snap)
        self.assertTrue(os.path.exists(big), "existing file was deleted")
        self.assertFalse(os.path.exists(created), "created file was not removed")

    def test_deleted_file_is_recreated(self):
        path = os.path.join(self.root, "JAXE", "JAXE.opt")
        with open(path, "wb") as f:
            f.write(b"original")
        snap = device.snapshot_tree(self.root)
        os.unlink(path)
        device.restore_tree(snap)
        with open(path, "rb") as f:
            self.assertEqual(f.read(), b"original")

    def test_symlink_is_replaced_not_followed(self):
        outside = os.path.join(HERE, "test-scratch", "outside.txt")
        with open(outside, "wb") as f:
            f.write(b"outside")
        path = os.path.join(self.root, "JAXE", "JAXE.opt")
        with open(path, "wb") as f:
            f.write(b"original")
        snap = device.snapshot_tree(self.root)
        os.unlink(path)
        os.symlink(outside, path)
        device.restore_tree(snap)
        self.assertFalse(os.path.islink(path))
        with open(path, "rb") as f:
            self.assertEqual(f.read(), b"original")
        with open(outside, "rb") as f:
            self.assertEqual(f.read(), b"outside")

    def test_changed_file_is_restored_byte_for_byte(self):
        path = os.path.join(self.root, "JAXE", "JAXE.opt")
        with open(path, "wb") as f:
            f.write(b"original")
        snap = device.snapshot_tree(self.root)
        with open(path, "wb") as f:
            f.write(b"changed")
        device.restore_tree(snap)
        with open(path, "rb") as f:
            self.assertEqual(f.read(), b"original")


if __name__ == "__main__":
    unittest.main(verbosity=2)

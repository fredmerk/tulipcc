# SPDX-License-Identifier: MIT
"""Pure host tests for footprint accounting; no repository builds required."""
import tempfile
import unittest
from pathlib import Path
import footprint


class FootprintTests(unittest.TestCase):
    def test_digest_and_named_files(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory) / "fixture.bin"
            p.write_bytes(b"abc")
            value = footprint.named_files(["app=" + str(p)])["app"]
            self.assertEqual(value["bytes"], 3)
            self.assertEqual(value["sha256"],
                             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
            with self.assertRaises(ValueError):
                footprint.named_files(["app=" + str(p), "app=" + str(p)])

    def test_slot_accounting(self):
        artifacts = {"app": {"bytes": 3348160}}
        result = footprint.make_metrics("esp32-TULIP4_R11", artifacts, 3735552)
        self.assertEqual(result["ota_free_bytes"], 387392)
        self.assertEqual(footprint.make_metrics("esp32-TULIP4_R11", artifacts, 10)["ota_free_bytes"], -3348150)
        with self.assertRaises(ValueError):
            footprint.make_metrics("esp32-TULIP4_R11", artifacts, None)

    def test_desktop_requires_executable(self):
        with self.assertRaises(ValueError):
            footprint.make_metrics("windows-x64", {}, None)
        self.assertEqual(footprint.make_metrics("windows-x64", {"exe": {"bytes": 7}}, None), {"exe_bytes": 7})

    def test_series_separation(self):
        def row(target, profile, size, dirty=False, bootstrap=None):
            return dict(target=target, profile_id=profile,
                        tracked_worktree_dirty=dirty, reviewed_bootstrap_fingerprint=bootstrap,
                        metrics={"app_bytes": size})
        records = [row("esp", None, 100), row("esp", "a", 110),
                   row("esp", "b", 200), row("esp", "a", 120, True),
                   row("esp", "a", 105), row("windows", "a", 7),
                   row("esp", "patch", 110, True, "hash"),
                   row("esp", "patch", 101, True, "hash")]
        deltas = [delta for _, _, delta in footprint.trend(records, "app_bytes")]
        self.assertEqual(deltas, [None, None, None, None, -5, None, None, -9])

    def test_profile_digest_canonical(self):
        self.assertEqual(footprint.digest_json({"a": 1, "b": 2}),
                         footprint.digest_json({"b": 2, "a": 1}))


if __name__ == "__main__":
    unittest.main()

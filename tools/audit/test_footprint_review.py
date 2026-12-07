# SPDX-License-Identifier: MIT
import unittest
from footprint_review import review


def sample(day, size, profile="p", dirty=False, bootstrap=None, slot=1000000):
    return dict(schema=1, captured_at="2026-12-%02d" % day, revision=str(day),
                stage="test", target="esp32-TULIP4_R11", profile_id=profile,
                tracked_worktree_dirty=dirty, reviewed_bootstrap_fingerprint=bootstrap,
                metrics=dict(app_bytes=size, ota_slot_bytes=slot, ota_free_bytes=slot-size))


def apps(*records):
    return [r for r in review(records) if r["metric"] == "app_bytes"]


class ReviewTests(unittest.TestCase):
    def test_baseline_and_exact_thresholds(self):
        a, b = apps(sample(1, 800000), sample(2, 832768))
        self.assertIsNone(a["delta_bytes"])
        self.assertEqual(b["delta_bytes"], 32768)
        self.assertIn("APP_GROWTH_GE_1_PERCENT", b["flags"])
        self.assertIn("OTA_MARGIN_LOSS_GE_32_KIB", b["flags"])

    def test_profile_and_dirty_isolation(self):
        rows = apps(sample(1, 800000, None), sample(2, 810000),
                    sample(3, 840000, "other"), sample(4, 850000, dirty=True),
                    sample(5, 800000))
        self.assertEqual([r["delta_bytes"] for r in rows], [None, None, None, None, -10000])

    def test_reviewed_bootstrap(self):
        a, b = apps(sample(1, 800000, dirty=True, bootstrap="hash"),
                    sample(2, 800001, dirty=True, bootstrap="hash"))
        self.assertEqual(b["delta_bytes"], 1)

    def test_headroom_and_overflow(self):
        a, b, c = apps(sample(1, 900000), sample(2, 900001), sample(3, 1000001))
        self.assertNotIn("OTA_HEADROOM", a["flags"])
        self.assertIn("OTA_HEADROOM_LT_10_PERCENT", b["flags"])
        self.assertIn("OTA_OVERFLOW", c["flags"])

    def test_inconsistent_slot(self):
        r = sample(1, 800000)
        r["metrics"]["ota_free_bytes"] = 1
        with self.assertRaises(ValueError):
            list(review([r]))

    def test_windows_series(self):
        rows = [dict(schema=1, captured_at="2026-12-0%d" % d, revision=str(d),
                     stage="test", target="windows-x64", profile_id="p",
                     tracked_worktree_dirty=False, metrics={"exe_bytes": v})
                for d, v in [(1, 1000), (2, 950)]]
        self.assertEqual(list(review(rows))[1]["delta_bytes"], -50)


if __name__ == "__main__":
    unittest.main()

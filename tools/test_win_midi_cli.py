"""Verify the offline WinMM test CLI and linked launcher's evidence checks."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from test_noju_controls import run_with_evidence


ROOT = Path(__file__).resolve().parents[1]


class WinMmCliTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = Path(cls.enterClassContext(tempfile.TemporaryDirectory()))
        toolchain = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN", ROOT / ".idf/host/w64devkit/bin"))
        cls.env = dict(os.environ, PATH=str(toolchain.resolve()) + os.pathsep + os.environ["PATH"])
        cls.ordinary = directory / "test_win_midi.exe"
        cls.baseline = directory / "test_win_midi_baseline.exe"
        for binary, flags in ((cls.ordinary, []), (cls.baseline, ["-DWIN_MIDI_BASELINE"])):
            subprocess.run([
                str(toolchain.resolve() / "gcc.exe"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                *flags, "tools/test_win_midi.c", "tulip/shared/modula/midi_settings.c", "-o", str(binary), "-lwinmm", "-luser32",
            ], cwd=ROOT, env=cls.env, check=True, timeout=30)

    def invoke(self, binary, *args):
        return subprocess.run([str(binary), *args], capture_output=True, env=self.env, timeout=30)

    def test_rejects_invalid_invocations(self):
        for binary, args in (
            (self.ordinary, ["--typo"]),
            (self.ordinary, ["--baseline"]),
            (self.ordinary, ["--input-change-audio"]),
            (self.ordinary, ["--input-disconnect", "extra"]),
            (self.baseline, ["--baseline-device", "0"]),
            (self.baseline, ["--baseline-device", "junk", "0"]),
        ):
            with self.subTest(args=args):
                result = self.invoke(binary, *args)
                self.assertEqual(result.returncode, 2, result)
                self.assertEqual(result.stdout, b"")
                self.assertRegex(result.stderr, rb"^(Unsupported WinMM test mode|Invalid WinMM baseline device index)")

    def test_default(self):
        result = self.invoke(self.ordinary)
        self.assertEqual(result.returncode, 0, result)
        self.assertIn(b"PASS: MIDI preference validation, unique restore, override, removal, clear and failure", result.stdout)
        self.assertEqual(result.stdout.splitlines()[-1], b"PASS: WinMM scenario default")

    def test_standalone_opt_in(self):
        for scenario in ("--input-disconnect", "--input-change-unconfirmed",
                         "--retained-close", "--late-rx-retained-input"):
            with self.subTest(scenario=scenario):
                result = self.invoke(self.ordinary, scenario)
                self.assertEqual(result.returncode, 0, result)
                self.assertEqual(result.stdout.splitlines()[-1], f"PASS: WinMM scenario {scenario}".encode())

    def test_synthetic_baseline(self):
        result = self.invoke(self.baseline, "--baseline")
        self.assertEqual(result.returncode, 0, result)
        for case in (b"idle", b"normal", b"burst"):
            self.assertEqual(sum(line.startswith(case + b" seconds=")
                                 for line in result.stdout.splitlines()), 1)
        self.assertEqual(result.stdout.splitlines()[-1], b"PASS: WinMM scenario --baseline")
        # Preserve the benchmark counters when this case runs inside a profile.
        print(result.stdout.decode("ascii", errors="replace"), end="", flush=True)


class LauncherEvidenceTests(unittest.TestCase):
    def test_missing_wrong_or_duplicate_evidence(self):
        for output in ("", "PASS: WinMM scenario default",
                       "PASS: WinMM scenario --input-disconnect\nPASS: WinMM scenario --input-disconnect"):
            with self.subTest(output=output), self.assertRaises(RuntimeError):
                run_with_evidence([sys.executable, "-c", f"print({output!r})"],
                                  (b"PASS: WinMM scenario --input-disconnect",))

    def test_exit_status_is_required_even_with_evidence(self):
        with self.assertRaises(subprocess.CalledProcessError) as error:
            run_with_evidence([sys.executable, "-c", "print('expected evidence'); raise SystemExit(77)"],
                              (b"expected evidence",))
        self.assertEqual(error.exception.returncode, 77)

    def test_accepts_matching_evidence(self):
        self.assertEqual(run_with_evidence([sys.executable, "-c", "print('expected evidence')"],
                                          (b"expected evidence",)), [b"expected evidence"])


if __name__ == "__main__":
    unittest.main(verbosity=2)

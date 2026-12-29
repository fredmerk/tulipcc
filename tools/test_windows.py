"""Native Windows smoke tests. Storage tests use temporary executable copies.

Runs the real SDL/AMY executable, including audio device initialization.
Does not prove audible output, MIDI hardware, or real-time deadlines.
"""
import ctypes
import json
import os
from pathlib import Path
import queue
import shutil
import subprocess
import tempfile
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = Path(os.environ.get("MODULA_WINDOWS_TEST_OUTPUT", ROOT / "tulip/windows/build-standard/native"))
EXE = OUTPUT / "tulip.exe"
ENV = dict(os.environ)
DEVICE_ARGS = []
if "M0_PLAYBACK_DEVICE" in ENV:
    DEVICE_ARGS.extend(["-d", ENV["M0_PLAYBACK_DEVICE"]])
if "M0_CAPTURE_DEVICE" in ENV:
    DEVICE_ARGS.extend(["-C", ENV["M0_CAPTURE_DEVICE"]])
AUDIO_SKIP = os.environ.get("MODULA_WINDOWS_AUDIO_SKIP", "")


class NativeStorageSmoke(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not EXE.is_file():
            raise FileNotFoundError(f"Build with Build-Desktop.ps1 first: {EXE}")

    def setUp(self):
        copy = tempfile.TemporaryDirectory(prefix="storage-\N{LATIN SMALL LETTER A WITH DIAERESIS}-", dir=OUTPUT)
        self.addCleanup(copy.cleanup)
        directory = Path(copy.name)
        self.exe = directory / EXE.name
        self.data = directory / "data"
        shutil.copy2(EXE, self.exe)
        shutil.copy2(EXE.with_name("SDL2.dll"), directory)

    def run_native(self, *args):
        return subprocess.run([str(self.exe), *args], cwd=OUTPUT,
                              env=dict(ENV, SDL_VIDEODRIVER="invalid-tulip-test-driver"),
                              capture_output=True, timeout=10)

    def test_binary_round_trip_preserves_existing_files_and_cleans_up(self):
        result = self.run_native("--native-storage-test")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(b"Native storage check passed", result.stdout)
        self.assertEqual(list(self.data.iterdir()), [])
        existing = self.data / "existing.bin"
        existing.write_bytes(b"existing data")

        result = self.run_native("--native-storage-test")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(list(self.data.iterdir()), [existing])
        self.assertEqual(existing.read_bytes(), b"existing data")

    def test_normal_startup_rejects_file_in_place_of_storage_directory(self):
        self.data.write_bytes(b"existing data")
        result = self.run_native()
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(b"Unable to initialize native storage directory", result.stderr)
        self.assertEqual(self.data.read_bytes(), b"existing data")


class NativeLvglSmoke(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not EXE.is_file():
            raise FileNotFoundError(f"Build with Build-Desktop.ps1 first: {EXE}")

    def test_identity(self):
        result = subprocess.run([str(EXE), "--build-info"], capture_output=True,
                                check=True, timeout=10)
        identity = json.loads(result.stdout)
        self.assertEqual(identity, json.loads((OUTPUT / "build_identity.json").read_text()))
        self.assertEqual(identity["version"], (ROOT / "VERSION").read_text().strip())
        self.assertEqual(identity["target"], "windows-x86_64")

    def test_native_mode_requires_video_and_rejects_python(self):
        for args, env, status, message in (
            *(([opt, bad], ENV, 2, b"Invalid device index")
              for opt in ("-d", "-C") for bad in ("", "-2", "128", "256", "1x", "9999999999999999999999")),
            (["-c", "raise RuntimeError"], ENV, 2, b"Incompatible native execution options"),
            ([], dict(ENV, SDL_VIDEODRIVER="invalid-tulip-test-driver"), 1,
             b"Unable to initialize native LVGL display"),
        ):
            result = subprocess.run([str(EXE), *DEVICE_ARGS, *args],
                                    cwd=EXE.parent, env=env,
                                    capture_output=True, timeout=15)
            self.assertEqual(result.returncode, status, result.stdout + result.stderr)
            self.assertIn(message, result.stderr)

    def test_audio_start_failure_reaches_shutdown(self):
        result = subprocess.run([str(EXE), "-d", "127", "--native-midi-test"],
                                cwd=EXE.parent, env=ENV,
                                capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(b"Invalid audio device", result.stderr)
        self.assertIn(b"Unable to start native audio", result.stderr)
        self.assertIn(b"Native LVGL stopped", result.stdout)
        self.assertNotIn(b"Native instrument noju active", result.stdout)
        self.assertNotIn(b"Native MIDI ready", result.stdout)

    @unittest.skipIf(AUDIO_SKIP, AUDIO_SKIP)
    def test_midi_with_native_lvgl(self):
        result = subprocess.run([str(EXE), *DEVICE_ARGS, "--native-midi-test"],
                                cwd=EXE.parent, env=ENV,
                                capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(b"Native MIDI ready", result.stdout)
        markers = (b"Native instrument noju active (channel 1, initialization patch, voices 6)",
                   b"Native MIDI Note On", b"Native MIDI Note Off", b"Native MIDI release recovery",
                   b"Native instrument unloaded (channel 1 voices 0)", b"Native LVGL stopped")
        offset = 0
        for marker in markers:
            self.assertIn(marker, result.stdout[offset:])
            offset = result.stdout.index(marker, offset) + len(marker)

    @unittest.skipIf(AUDIO_SKIP, AUDIO_SKIP)
    def test_mouse_controls_and_close_during_note(self):
        from ctypes.wintypes import RECT

        user32 = ctypes.windll.user32
        callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
        user32.PostMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]
        user32.GetClientRect.argtypes = [ctypes.c_void_p, ctypes.POINTER(RECT)]
        user32.MoveWindow.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
                                     ctypes.c_int, ctypes.c_int, ctypes.c_bool]
        process = subprocess.Popen([str(EXE), *DEVICE_ARGS, "--native-midi-test"],
                                   cwd=EXE.parent, env=ENV,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        lines = queue.Queue()
        output = []

        def read_output():
            for line in process.stdout:
                output.append(line)
                lines.put(line)

        def wait_for(marker):
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                try:
                    if marker in lines.get(timeout=max(0, deadline - time.monotonic())):
                        return
                except queue.Empty:
                    break
            self.fail(f"Missing {marker!r} from {output!r}")

        reader = threading.Thread(target=read_output)
        reader.start()
        try:
            wait_for(b"Native MIDI ready")
            windows = []

            @callback_type
            def find_window(hwnd, _):
                pid = ctypes.c_ulong()
                user32.GetWindowThreadProcessId(ctypes.c_void_p(hwnd), ctypes.byref(pid))
                if pid.value == process.pid and user32.IsWindowVisible(ctypes.c_void_p(hwnd)):
                    windows.append(hwnd)
                return True

            user32.EnumWindows(find_window, 0)
            self.assertTrue(windows, "No native LVGL window")
            hwnd = windows[0]
            self.assertTrue(user32.MoveWindow(hwnd, 50, 50, 800, 500, True))
            rect = RECT()
            self.assertTrue(user32.GetClientRect(hwnd, ctypes.byref(rect)))
            scale = min(rect.right / 1024, rect.bottom / 600)

            def click(x, y):
                x = round(x * scale + (rect.right - 1024 * scale) / 2)
                y = round(y * scale + (rect.bottom - 600 * scale) / 2)
                position = x | (y << 16)
                # SDL's Win32 button handler uses the last mouse motion position.
                self.assertTrue(user32.PostMessageW(hwnd, 0x200, 0, position))  # WM_MOUSEMOVE
                self.assertTrue(user32.PostMessageW(hwnd, 0x201, 1, position))  # WM_LBUTTONDOWN
                self.assertTrue(user32.PostMessageW(hwnd, 0x202, 0, position))  # WM_LBUTTONUP

            wait_for(b"Native MIDI Note On")
            click(770, 36)  # Slider minimum, within the expanded hit area.
            wait_for(b"Native LVGL volume 0%")
            click(919, 32)  # Restore button.
            wait_for(b"Native LVGL volume 100%")
            self.assertTrue(user32.PostMessageW(hwnd, 0x10, 0, 0))  # WM_CLOSE
            self.assertEqual(process.wait(timeout=10), 0)
            reader.join(timeout=3)
            self.assertIn(b"Native LVGL stopped", b"".join(output))
            self.assertIn(b"Native instrument unloaded (channel 1 voices 0)", b"".join(output))
            self.assertNotIn(b"Native MIDI Note Off", b"".join(output))
        finally:
            if process.poll() is None:
                process.kill()
            process.wait(timeout=5)
            reader.join(timeout=3)
            process.stdout.close()
            process.stderr.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)

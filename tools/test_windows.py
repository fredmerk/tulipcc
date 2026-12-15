"""Native Windows M0 smoke tests. Uses an isolated HOME below build-standard.

Runs the real SDL/AMY/VM executable, including audio device initialization.
Does not prove audible output, MIDI hardware, or real-time deadlines.
"""
import ctypes
import json
import os
from pathlib import Path
import queue
import shutil
import struct
import subprocess
import tempfile
import threading
import time
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "tulip/windows/build-standard"
EXE = OUTPUT / "tulip.exe"
NATIVE_EXE = OUTPUT / "native/tulip.exe"
HOME = OUTPUT / "m1-003-test-home"
ENV = dict(os.environ, HOME=HOME.as_posix())
DEVICE_ARGS = ["-d", os.environ.get("M0_PLAYBACK_DEVICE", "0"),
               "-C", os.environ.get("M0_CAPTURE_DEVICE", "0")]
MIDI_ARGS = []
for option, variable in (("--midi-in", "M0_MIDI_IN"), ("--midi-out", "M0_MIDI_OUT")):
    if variable in os.environ:
        MIDI_ARGS.extend((option, os.environ[variable]))


class NativeStorageSmoke(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not NATIVE_EXE.is_file():
            raise unittest.SkipTest("Build with Build-Desktop.ps1 -NativeLvgl first")

    def setUp(self):
        copy = tempfile.TemporaryDirectory(prefix="storage-\N{LATIN SMALL LETTER A WITH DIAERESIS}-", dir=OUTPUT)
        self.addCleanup(copy.cleanup)
        directory = Path(copy.name)
        self.exe = directory / NATIVE_EXE.name
        self.data = directory / "data"
        shutil.copy2(NATIVE_EXE, self.exe)
        shutil.copy2(NATIVE_EXE.with_name("SDL2.dll"), directory)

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


class WindowsSmoke(unittest.TestCase):
    def test_native_midi_without_vm(self):
        result = subprocess.run(
            [str(EXE), *DEVICE_ARGS, "--native-midi-test"],
            cwd=OUTPUT, env=ENV, capture_output=True, timeout=15,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        for marker in (b"Native MIDI ready (VM disabled)", b"Native MIDI Note On",
                       b"Native MIDI Note Off", b"Native MIDI release recovery"):
            self.assertIn(marker, result.stdout)

    def test_native_defaults_and_python_midi_observer(self):
        self.run_code("""
import midi, time, tulip
assert tulip.native_midi_defaults
assert midi.config.channel_info(1) == (0, 6)
assert midi.config.channel_info(10) == (384, 1)
messages = []
midi.add_callback(lambda data: messages.append(tuple(data)))
tulip.midi_local(bytes((0x90, 60, 64)))
time.sleep_ms(120)
tulip.midi_local(bytes((0x80, 60, 0)))
time.sleep_ms(120)
assert messages == [(0x90, 60, 64), (0x80, 60, 0)], messages
""")

    @classmethod
    def setUpClass(cls):
        data = HOME / "Documents/tulipcc"
        (data / "user").mkdir(parents=True, exist_ok=True)
        shutil.copytree(ROOT / "tulip/fs/tulip", data / "sys", dirs_exist_ok=True)

    def run_code(self, code, expected=0):
        result = subprocess.run([str(EXE), *DEVICE_ARGS, "-c", code], cwd=OUTPUT, env=ENV,
                                capture_output=True, timeout=40)
        self.assertEqual(result.returncode, expected,
                         (result.stdout + result.stderr).decode(errors="replace"))
        return result.stdout.decode(errors="replace")

    def test_identity(self):
        result = subprocess.run([str(EXE), "--build-info"], capture_output=True,
                                check=True, timeout=10)
        identity = json.loads(result.stdout)
        self.assertEqual(identity, json.loads((OUTPUT / "build_identity.json").read_text()))
        self.assertEqual(identity["version"], (ROOT / "VERSION").read_text().strip())
        self.assertEqual(identity["target"], "windows-x86_64")

    def test_imports_and_exit_status(self):
        self.assertIn("M0_IMPORTS_OK", self.run_code(
            "import tulip, lvgl, amy; print('M0_IMPORTS_OK')"))
        self.run_code("raise ValueError('M0 expected failure')", 1)
        self.run_code("raise SystemExit(7)", 7)
        self.assertIn("M0_ATEXIT_OK", self.run_code(
            "import sys,amy; "
            "sys.atexit(lambda: (amy.send(osc=0,vel=0), print('M0_ATEXIT_OK')))"))
        self.run_code("import sys; sys.atexit(lambda: 1/0)", 1)

    def test_native_startup_failure_and_headless_shutdown(self):
        env = dict(ENV, SDL_VIDEODRIVER="invalid-tulip-test-driver")
        args = [str(EXE), *DEVICE_ARGS]
        rejected = subprocess.run(
            [*args, "--midi-in", "2147483647", "-c", "print('UNEXPECTED_VM_BOOT')"],
            cwd=OUTPUT, env=env, capture_output=True, timeout=15,
        )
        self.assertEqual(rejected.returncode, 1, rejected.stderr)
        self.assertIn(b"Could not start requested MIDI ports", rejected.stderr)
        self.assertNotIn(b"UNEXPECTED_VM_BOOT", rejected.stdout)

        headless = subprocess.run(
            [*args, "-c", "import sys, amy; "
             "sys.atexit(lambda: (amy.send(osc=0,vel=0), print('HEADLESS_EXIT_OK')))"],
            cwd=OUTPUT, env=env, capture_output=True, timeout=15,
        )
        self.assertEqual(headless.returncode, 0, headless.stdout + headless.stderr)
        self.assertIn(b"HEADLESS_EXIT_OK", headless.stdout)

    def test_runtime_c_api_removed(self):
        self.run_code(
            "import tulip; "
            "names=('install_c_process','install_c_osc','c_process','c_osc',"
            "'c_process_calls','uninstall_c_process'); "
            "assert not any(hasattr(tulip, name) for name in names), names"
        )

    def test_musical_launcher(self):
        self.assertIn("M1_MUSIC_UI_OK", self.run_code("""
import os, tulip, ui
assert sorted(os.listdir(tulip.root_dir() + 'sys/ex')) == ['calibrate.py', 'rgb332.py']
ui.launcher()
labels = [
    ui.lv_launcher.get_child(i).get_child(1).get_text()
    for i in range(ui.lv_launcher.get_child_count())
]
assert labels == ['Close', 'Voices', 'Juno-6', 'Drums', 'Editor', 'Keyboard', 'Wi-Fi'], labels
ui.launcher()
for module in ('juno6', 'voices', 'drums'):
    tulip.run(module)
    assert ui.current_app_string == module, module
    assert module in ui.running_apps, module
print('M1_MUSIC_UI_OK')
"""))

    def test_ulab_removed(self):
        self.run_code("""
import sys
assert 'ulab' not in sys.modules
try:
    import ulab
except ImportError:
    assert 'ulab' not in sys.modules
else:
    raise AssertionError('ULab is still importable')
""")

    def test_sprite_bounds(self):
        self.run_code(r"""
import tulip

def rejects(exception, function, *args):
    try:
        function(*args)
    except exception:
        return
    raise AssertionError((function, args))

sprite_count = 32
sprite_bytes = 32 * 32 * sprite_count
last = sprite_count - 1
tulip.sprite_clear()

for index in (-1, sprite_count, 65536):
    rejects(ValueError, tulip.sprite_register, index, 0, 1, 1)
rejects(TypeError, tulip.sprite_register, last, 0, 1)
for offset in (-1, sprite_bytes + 1, 0xffffffff):
    rejects(ValueError, tulip.sprite_register, last, offset, 1, 1)
rejects(ValueError, tulip.sprite_register, last, 0, 65535, 65535)
rejects(ValueError, tulip.sprite_register, last, 0, 65536, 1)
rejects(ValueError, tulip.sprite_register, last, sprite_bytes - 1, 2, 1)

for args in ((b'x', -1), (b'x', sprite_bytes), (b'xx', sprite_bytes - 1),
             (-1, 1), (sprite_bytes, 1), (0, -1), (1, 0xffffffff)):
    rejects(ValueError, tulip.sprite_bitmap, *args)
assert tulip.sprite_bitmap(sprite_bytes, 0) == b''
assert tulip.sprite_bitmap(b'', sprite_bytes) == 0
assert tulip.sprite_bitmap(b'\xff', sprite_bytes - 1) == 1
assert tulip.sprite_bitmap(sprite_bytes - 1, 1) == b'\xff'

# The first sprite fits exactly. A second sprite overlaps its last column,
# exercising the compositor and collision table at the highest sprite index.
assert tulip.sprite_bitmap(b'\xff' * sprite_bytes, 0) == sprite_bytes
tulip.sprite_register(0, 0, 32, 1024)
tulip.sprite_register(last, sprite_bytes - 1, 1, 1)
tulip.sprite_move(last, 31, 0)
tulip.sprite_on(0)
tulip.sprite_on(last)
rejects(ValueError, tulip.sprite_register, 0, 1)
rejects(ValueError, tulip.sprite_register, last, sprite_bytes, 1, 1)
tulip.sprite_move(65536 + last, 0, 0)
tulip.sprite_off(65536 + last)
tulip.sprite_move(last, 65536, 0)
tulip.collisions()
tulip.int_screenshot('q1-a08-sprites.png', 0, 0, 32, 1)
assert (0, last) in tulip.collisions()
""")

    def test_sprite_png_bounds(self):
        def chunk(kind, data):
            body = kind + data
            return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

        def red_png(width, height):
            header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
            row = b"\x00" + b"\xff\x00\x00\xff" * width
            return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                    + chunk(b"IDAT", zlib.compress(row * height)) + chunk(b"IEND", b""))

        sprite = red_png(1, 1)
        oversized = red_png(256, 129)
        (HOME / "Documents/tulipcc/user/q1-a08-sprite.png").write_bytes(sprite)
        self.run_code(f"""
import tulip

last_byte = 32767
pixel = bytes((224,))
assert tulip.sprite_png({sprite!r}, last_byte) == (1, 1, 1)
assert tulip.sprite_bitmap(last_byte, 1) == pixel
assert tulip.sprite_bitmap(bytes(1), last_byte) == 1
assert tulip.sprite_png('q1-a08-sprite.png', last_byte) == (1, 1, 1)
assert tulip.sprite_bitmap(last_byte, 1) == pixel

for data, offset, exception in (
    (b'not a PNG', last_byte, RuntimeError),
    ({oversized!r}, 0, ValueError),
    ({sprite!r}, last_byte + 1, ValueError),
):
    try:
        tulip.sprite_png(data, offset)
    except exception:
        pass
    else:
        raise AssertionError('invalid sprite PNG accepted')
assert tulip.sprite_bitmap(last_byte, 1) == pixel
""")

    def test_background_and_text_bounds(self):
        self.run_code(r"""
import tulip

def rejects(exception, function, *args):
    try:
        function(*args)
    except exception:
        return
    raise AssertionError((function, args))

width, height = tulip.screen_size()
tulip.bg_bitmap(0, 0, 2, 1, b'\x03\x04')
assert tulip.bg_bitmap(0, 0, 2, 1) == b'\x03\x04'
assert len(tulip.bg_bitmap(0, 0, width, height)) == width * height
tulip.bg_pixel(1, 0, 0x55)
tulip.bg_bitmap(0, 1, 2, 1, b'\x06\x07')
tulip.bg_blit(0, 0, 2, 1, 0, 1, True)
assert tulip.bg_bitmap(0, 1, 2, 1) == b'\x03\x07'
right_edge = width + 127
tulip.bg_blit(0, 0, 2, 1, right_edge, 1)
assert tulip.bg_pixel(right_edge, 1) == 3
rejects(ValueError, tulip.bg_bitmap, 0, 0, 2, 1, b'x')
rejects(ValueError, tulip.bg_bitmap, 65536, 0, 1, 1)
rejects(ValueError, tulip.bg_blit, 0, 0, 2, 1, 65535, 0)
rejects(RuntimeError, tulip.bg_png, b'bad PNG', 0, 0)

for line in (-1, height, 65536):
    rejects(ValueError, tulip.bg_scroll, line, 0, 0, 0, 0)
    rejects(ValueError, tulip.bg_scroll_x_speed, line, 0)
    rejects(ValueError, tulip.bg_scroll_y_speed, line, 0)
    rejects(ValueError, tulip.bg_scroll_x_offset, line, 0)
    rejects(ValueError, tulip.bg_scroll_y_offset, line, 0)

tulip.tfb_str(0, 0, 'Q')
assert tulip.tfb_str(0, 0)[0] == 'Q'
rejects(ValueError, tulip.tfb_str, -1, 0)
rejects(ValueError, tulip.tfb_str, 0, 65536)
rejects(ValueError, tulip.tfb_str, 0, 0, 'x' * 65536)
""")

    def test_midi_binding_rejects_before_narrowing(self):
        self.run_code("""
import tulip

for send in (tulip.midi_out, tulip.midi_local):
    for message, expected in (([-1], ValueError), ([256], ValueError),
                              ([0x90, 'x'], TypeError), (bytes(65536), ValueError),
                              ([0] * 65536, ValueError)):
        try:
            send(message)
        except expected:
            pass
        else:
            raise AssertionError((send, expected))
    send([0x90, 60, 64])
    send(bytes([0x80, 60, 0]))
""")

    def test_screenshots(self):
        code = """
import tulip
for i in range(12):
    tulip.int_screenshot('m0.png', 0, 0, 64, 48)
for args in [('a', 1), ('a', 1, 2), ('a', 1, 2, 3)]:
    try:
        tulip.int_screenshot(*args)
        raise AssertionError('arity accepted')
    except TypeError:
        pass
try:
    tulip.int_screenshot('missing_directory/' + 'x' * 80 + '.png')
except OSError:
    pass
else:
    raise AssertionError('bad path accepted')
tulip.int_screenshot('m0-edge.png', 1023, 599, 32767, 32767)
print('M0_PNG_OK')
"""
        self.assertIn("M0_PNG_OK", self.run_code(code))
        png = (HOME / "Documents/tulipcc/user/m0.png").read_bytes()
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", png[16:24]), (64, 48))

    @unittest.skipUnless("--midi-out" in MIDI_ARGS, "set M0_MIDI_OUT for the hardware smoke test")
    def test_midi_output(self):
        result = subprocess.run(
            [str(EXE), *DEVICE_ARGS, *MIDI_ARGS, "-c",
             "import tulip,time; "
             "messages=(bytes((159,113,42)),bytes((143,113,0)),bytes((191,1,0)),"
             "bytes((239,0,64)),bytes((207,0)),bytes((248,))); "
             "[(tulip.midi_out(message),time.sleep_ms(30)) for message in messages]; "
             "time.sleep_ms(200)"],
            cwd=OUTPUT, env=ENV, capture_output=True, timeout=40,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn(b"output_dropped=0 sent=6 driver_errors=0", result.stderr)

    def test_repeated_window_close(self):
        user32 = ctypes.windll.user32
        callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
        user32.PostMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]
        user32.MoveWindow.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
                                     ctypes.c_int, ctypes.c_int, ctypes.c_bool]
        for attempt in range(3):
            process = subprocess.Popen([str(EXE), *DEVICE_ARGS, *MIDI_ARGS], cwd=OUTPUT, env=ENV,
                                       stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                       stderr=subprocess.PIPE)
            try:
                windows = []
                @callback_type
                def find_window(hwnd, _):
                    pid = ctypes.c_ulong()
                    user32.GetWindowThreadProcessId(ctypes.c_void_p(hwnd), ctypes.byref(pid))
                    if pid.value == process.pid and user32.IsWindowVisible(ctypes.c_void_p(hwnd)):
                        windows.append(hwnd)
                    return True
                deadline = time.monotonic() + 15
                while not windows and time.monotonic() < deadline:
                    user32.EnumWindows(find_window, 0)
                    time.sleep(0.1)
                self.assertTrue(windows, "No visible simulator window")
                time.sleep(2)
                user32.MoveWindow(windows[0], 50, 50, 800, 500, True)
                time.sleep(0.2)
                if attempt == 0:
                    # Target this SDL window only; do not type into other apps.
                    for char in "print('M0_KEYBOARD_OK')":
                        user32.PostMessageW(windows[0], 0x102, ord(char), 1)  # WM_CHAR
                    user32.PostMessageW(windows[0], 0x100, 13, 1 | (0x1c << 16))
                    user32.PostMessageW(windows[0], 0x101, 13, 1 | (0x1c << 16) | (3 << 30))
                    time.sleep(0.5)
                user32.PostMessageW(windows[0], 0x10, 0, 0)  # WM_CLOSE
                process.wait(timeout=15)  # Keep stdin open: close must wake the VM.
                stdout, stderr = process.communicate(timeout=5)
                self.assertEqual(process.returncode, 0, (stdout + stderr).decode(errors="replace"))
                if attempt == 0:
                    self.assertIn(b"M0_KEYBOARD_OK\r\n", stdout)
            finally:
                if process.poll() is None:
                    process.kill()
                process.communicate(timeout=5)


class NativeLvglSmoke(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not NATIVE_EXE.is_file():
            raise unittest.SkipTest("build the -NativeLvgl simulator")

    def test_native_mode_requires_video_and_rejects_python(self):
        for args, env, status, message in (
            (["-c", "raise RuntimeError"], ENV, 2, b"Incompatible native execution options"),
            ([], dict(ENV, SDL_VIDEODRIVER="invalid-tulip-test-driver"), 1,
             b"Unable to initialize native LVGL display"),
        ):
            result = subprocess.run([str(NATIVE_EXE), *DEVICE_ARGS, *args],
                                    cwd=NATIVE_EXE.parent, env=env,
                                    capture_output=True, timeout=15)
            self.assertEqual(result.returncode, status, result.stdout + result.stderr)
            self.assertIn(message, result.stderr)

    def test_audio_start_failure_reaches_shutdown(self):
        result = subprocess.run([str(NATIVE_EXE), "-d", "127", "-C", "-1", "--native-midi-test"],
                                cwd=NATIVE_EXE.parent, env=ENV,
                                capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn(b"Invalid audio device", result.stderr)
        self.assertIn(b"Unable to start native audio", result.stderr)
        self.assertIn(b"Native LVGL stopped", result.stdout)
        self.assertNotIn(b"Native instrument juno active", result.stdout)
        self.assertNotIn(b"Native MIDI ready", result.stdout)

    def test_midi_with_native_lvgl(self):
        result = subprocess.run([str(NATIVE_EXE), *DEVICE_ARGS, "--native-midi-test"],
                                cwd=NATIVE_EXE.parent, env=ENV,
                                capture_output=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(b"Native MIDI ready (VM disabled)", result.stdout)
        markers = (b"Native instrument juno active (channel 1, patch 0, voices 6)",
                   b"Native MIDI Note On", b"Native MIDI Note Off", b"Native MIDI release recovery",
                   b"Native instrument unloaded (channel 1 voices 0)", b"Native LVGL stopped")
        offset = 0
        for marker in markers:
            self.assertIn(marker, result.stdout[offset:])
            offset = result.stdout.index(marker, offset) + len(marker)

    def test_mouse_controls_and_close_during_note(self):
        from ctypes.wintypes import RECT

        user32 = ctypes.windll.user32
        callback_type = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
        user32.PostMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]
        user32.GetClientRect.argtypes = [ctypes.c_void_p, ctypes.POINTER(RECT)]
        user32.MoveWindow.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
                                     ctypes.c_int, ctypes.c_int, ctypes.c_bool]
        process = subprocess.Popen([str(NATIVE_EXE), *DEVICE_ARGS, "--native-midi-test"],
                                   cwd=NATIVE_EXE.parent, env=ENV,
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
            wait_for(b"Native MIDI ready (VM disabled)")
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
            click(41, 92)  # Slider minimum, allowing for SDL coordinate rounding.
            wait_for(b"Native LVGL volume 0%")
            click(100, 140)  # Restore button.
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

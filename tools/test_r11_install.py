# SPDX-License-Identifier: MIT
"""Disposable #13 kit and in-memory flash only. No serial connection."""
import hashlib
import json
import subprocess
import sys
import modula_install as portable
import shutil
import tempfile
import unittest
from unittest.mock import patch, Mock
from pathlib import Path

import r11_install as kit
from r11_install import p, r, FF


class Flash:
    sync_stub_detected = True

    def __init__(self):
        self.data = bytearray(FF * r.SIZE)
        self.ops = []

    def sync(self):
        pass

    def read_mac(self):
        return b"fixture"

    def flash_md5sum(self, pos, size):
        return hashlib.md5(self.data[pos:pos+size]).hexdigest()

    def read_flash(self, pos, size):
        return self.data[pos:pos+size]

    def erase_region(self, pos, size):
        self.write(pos, FF * size)

    def write(self, pos, data):
        if pos % 4096 or len(data) % 4096 or pos + len(data) > r.SIZE:
            raise AssertionError("invalid flash range")
        self.ops.append((pos, pos+len(data)))
        self.data[pos:pos+len(data)] = data


class Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.images = kit.verify(kit.KIT)

    def setUp(self):
        self.flash = Flash()

    def install(self, source="blank"):
        with patch.object(kit, "transfer", Flash.write):
            kit.install(self.flash, source, self.images, b"fixture")

    def test_blank(self):
        self.install()
        self.assertEqual(self.flash.ops[-1][0], 0)
        self.assertEqual(len(self.flash.ops), 5)
        for i, (a, b) in enumerate(self.flash.ops):
            self.assertTrue(all(y <= a or x >= b for x, y in self.flash.ops[:i]))
        with self.assertRaisesRegex(ValueError, "not blank"):
            self.install()

    def test_rc2(self):
        m = kit.plan()
        for name in (p.LOADER, p.TABLE, "system.bin"):
            a, b = kit.span(m["files"][name])
            self.flash.data[a:b] = self.images[name]
        lot = p.ROOT / ".idf/artifacts/Modula-1.0.0-rc.2-interne-e74cfc10dcc7"
        old = next(lot.glob("*Writes*.bin")).read_bytes()
        a = m["slots"]["ota_0"][0]
        self.flash.data[a:a+len(old)] = old
        for pos in (0x9000, 0xd000, 0xa30000, 0xb30012, 0x1c5ffff):
            self.flash.data[pos] = 0
        with patch.object(kit, "RC2_PREFIX", kit.sha(self.flash.data[:a])):
            self.install("rc2")
        self.assertTrue(all(x >= 0x9000 for x, y in self.flash.ops))
        self.assertEqual(self.flash.data[0xb30012], 255)

    def test_refuse_before_write(self):
        with self.assertRaisesRegex(ValueError, "unexpected loader"):
            self.install("rc2")
        self.flash.data[-1] = 0
        with self.assertRaisesRegex(ValueError, "not blank"):
            self.install()
        self.assertFalse(self.flash.ops)
        with self.assertRaisesRegex(ValueError, "wrong board"):
            kit.authorize(Mock(secure_download_mode=True), b"fixture")
        with self.assertRaisesRegex(ValueError, "wrong board"):
            kit.authorize(Mock(secure_download_mode=False, read_mac=lambda: b"other"), b"fixture")

    def test_interrupted(self):
        def interrupted(flash, pos, data):
            flash.data[pos] = 0
            raise OSError("interrupted")
        with patch.object(kit, "transfer", interrupted), self.assertRaises(OSError):
            kit.install(self.flash, "blank", self.images, b"fixture")
        self.assertEqual(self.flash.data[0], 255)
        with self.assertRaisesRegex(ValueError, "not blank"):
            self.install()

    def test_failed_readback(self):
        with patch.object(kit, "transfer"), self.assertRaisesRegex(ValueError, "readback"):
            kit.install(self.flash, "blank", self.images, b"fixture")

    def test_boot(self):
        good = b"rst: Modula platform, storage, display, touch and audio ready."
        kit.boot_ok(good)
        for log in (b"", b"rst: startup failed", good * 2, good + b"panic"):
            with self.assertRaises(ValueError):
                kit.boot_ok(log)

    def test_kit(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "kit"
            shutil.copytree(kit.KIT, folder)
            for name in ("manifest.json", p.APP, p.LOADER, p.TABLE, p.OTA, "vfs.bin"):
                path = folder / name
                data = path.read_bytes()
                path.unlink()
                with self.assertRaises(ValueError):
                    kit.verify(folder)
                for bad in (data + b"x", b"!" + data[1:]):
                    path.write_bytes(bad)
                    with self.assertRaises(ValueError):
                        kit.verify(folder)
                path.write_bytes(data)
        with self.assertRaises(ValueError):
            p.extent(0x10000, 0x390001, 0x3a0000)


class PortableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.work = Path(tmp.name)
        cls.root = cls.work / "portable"
        kit.export(cls.root)
        cls.folder = cls.root / "kit"
        cls.path = cls.folder / "manifest.json"
        cls.raw = cls.path.read_bytes()
        cls.images = portable.verify(cls.folder, kit.sha(cls.raw))

    def run_cli(self, *args, success=True):
        # No site packages, serial modules, Git, private kit or IDF on sys.path.
        program = self.root / "modula_install.py"
        code = """
import runpy, sys
def guard(event, args):
    if event == 'import' and args[0].split('.')[0] in ('serial','esptool','r11_install'):
        raise AssertionError('hardware dependency')
    if event == 'open' and str(args[0]).upper().startswith(('COM', '/DEV/')):
        raise AssertionError('device access')
sys.addaudithook(guard)
sys.argv = sys.argv[1:]
runpy.run_path(sys.argv[0], run_name='__main__')
"""
        r = subprocess.run([sys.executable, "-I", "-S", "-B", "-c", code, program, *args],
                           cwd=self.work, capture_output=True, text=True)
        self.assertNotIn("Traceback", r.stderr)
        self.assertEqual(r.returncode == 0, success, r.stderr)
        return r.stdout + r.stderr

    def test_isolated_cli(self):
        self.assertIn("origin unchecked", self.run_cli())
        digest = kit.sha(self.raw)
        self.assertIn("external match", self.run_cli("verify", "--manifest-sha256", digest))
        self.assertIn("mismatch", self.run_cli("verify", "--manifest-sha256", "0"*64, success=False))
        for state in ("blank", "compatible"):
            output = self.run_cli("install", "--preview", state, "--erase-user-data")
            self.assertIn("No hardware access", output)
            self.assertEqual("modula.bin write" in output, state == "blank")
        for args in (["install"], ["install", "--preview", "blank"], ["update"], ["recover"],
                     ["install", "--port", "TEST", "--erase-user-data"], ["verify", "--port", "TEST"]):
            self.run_cli(*args, success=False)

    def test_second_reviewed_revision(self):
        # Historical #34 is a second input, never a deployment candidate.
        old = r.OUTPUT / p.BLANK
        p.verify(old, p.BLANK, writes=True)
        m = kit.portable_manifest(p.manifest(p.BLANK, writes=True))
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "kit"
            shutil.copytree(old, folder, ignore=shutil.ignore_patterns("README.txt", "manifest.json"))
            (folder / "manifest.json").write_text(json.dumps(m))
            self.assertIn(p.WRITES_REV, self.run_cli("verify", "--kit", str(folder)))
            self.run_cli("verify", "--kit", str(folder), "--manifest-sha256", kit.sha(self.raw),
                         success=False)

    def test_invalid_manifest(self):
        self.addCleanup(self.path.write_bytes, self.raw)
        self.path.unlink()
        with self.assertRaises(ValueError):
            portable.verify(self.folder)
        for raw in (b"{", b'{"format":1,' + self.raw[1:], b"[]"):
            self.path.write_bytes(raw)
            with self.assertRaises(ValueError):
                portable.verify(self.folder)
        for key, bad in (("format", 2), ("format", True), ("target", "other"), ("product", "other"),
                         ("flash_bytes", 1 << 24), ("psram_bytes", 0), ("firmware_git", "a"*40),
                         ("version", "1.0.0"), ("elf_sha256", "a"*64)):
            m = json.loads(self.raw)
            m[key] = bad
            self.path.write_text(json.dumps(m))
            with self.subTest(key=key), self.assertRaises(ValueError):
                portable.verify(self.folder)
        for key, bad in (("offset", 0x8000), ("offset", 1), ("bytes", 0x390001),
                         ("sha256", "0"*64), ("path", "../other")):
            m = json.loads(self.raw)
            m["files"][p.APP][key] = bad
            self.path.write_text(json.dumps(m))
            with self.subTest(key=key), self.assertRaises(ValueError):
                portable.verify(self.folder)
        result = self.run_cli("install", "--preview", "blank", "--erase-user-data", success=False)
        self.assertNotIn("sectors affected", result)

    def test_unauthorized_files(self):
        extra = self.folder / "other"
        extra.write_bytes(b"extra")
        try:
            with self.assertRaises(ValueError):
                portable.verify(self.folder)
        finally:
            extra.unlink()
        m = json.loads(self.raw)
        m["files"]["../other"] = m["files"].pop(p.APP)
        self.path.write_text(json.dumps(m))
        self.addCleanup(self.path.write_bytes, self.raw)
        with self.assertRaises(ValueError):
            portable.verify(self.folder)

    def test_rehashed_payloads(self):
        for name, index in ((p.APP, 12), (p.APP, 240), (p.APP, -1), (p.LOADER, 40),
                            (p.TABLE, 12), (p.OTA, 0), (portable.VFS, 0), ("system.bin", 0)):
            file = self.folder / name
            original = file.read_bytes()
            try:
                data = bytearray(original)
                data[index] ^= 1
                file.write_bytes(data)
                m = json.loads(self.raw)
                m["files"][name]["sha256"] = kit.sha(data)
                self.path.write_text(json.dumps(m))
                with self.subTest(name=name, index=index), self.assertRaises(ValueError):
                    portable.verify(self.folder)
            finally:
                file.write_bytes(original)
                self.path.write_bytes(self.raw)

    def test_simulated_target_and_preconditions(self):
        facts = dict(portable.REQUIRED, identity="unit", model="TULIP4_R11")
        media = bytearray(FF * portable.SIZE)
        args = dict(port="TEST", model=facts["model"], observe=lambda: (["TEST"], facts))
        for ports in ([], ["TEST", "TEST"], ["A", "B"]):
            with self.assertRaises(ValueError):
                portable.target(ports, "TEST", facts["model"], facts, "unit")
        with self.assertRaises(ValueError):
            portable.simulate(self.images, media, False, **args)
        for key, bad in (("encrypted", True), ("secure_boot", True), ("rom_download", False),
                         ("chip", "other"), ("octal_flash", 0), ("octal_psram", 0),
                         ("model", "unknown"), ("gt911", "unknown")):
            with patch.dict(facts, {key: bad}), self.assertRaises(ValueError):
                portable.simulate(self.images, media, True, **args)
        observations = iter([(["TEST"], facts), (["TEST"], dict(facts, identity="other"))])
        with self.assertRaisesRegex(ValueError, "device changed"):
            portable.simulate(self.images, media, True, **dict(args, observe=lambda: next(observations)))
        self.assertEqual(media.count(255), len(media))
        media[-1] = 0
        with self.assertRaisesRegex(ValueError, "unknown initial"):
            portable.simulate(self.images, media, True, **args)

    def test_generic_interruption_and_bad_readback(self):
        facts = dict(portable.REQUIRED, identity="unit", model="TULIP4_R11")
        args = dict(port="TEST", model=facts["model"], observe=lambda: (["TEST"], facts))
        media = bytearray(FF * portable.SIZE)
        with patch.object(portable, "apply_range"), self.assertRaisesRegex(ValueError, "readback"):
            portable.simulate(self.images, media, True, **args)

        def interrupt(buffer, start, end, data):
            buffer[start] = data[0]
            raise OSError("interrupted")

        with patch.object(portable, "apply_range", interrupt), self.assertRaises(OSError):
            portable.simulate(self.images, media, True, **args)
        self.assertEqual(media[0], 255)
        with self.assertRaisesRegex(ValueError, "unknown initial"):
            portable.simulate(self.images, media, True, **args)

    def test_update_staging_model(self):
        # RAM only. No change to OTA selection, fallback, preferences or volumes.
        media = portable.layout(self.images)
        media[0xd000:0xd020] = portable.active_record()
        media[0xa30000:0xa30004] = b"user"
        media[0x9000:0x9004] = b"midi"
        a, b = portable.SLOTS[1]
        before = bytes(media)
        app = self.images[p.APP]
        for count in (1, len(app)//2, len(app)):
            media[a:a+count] = app[:count]
            self.assertEqual(media[a:a+len(app)] == app, count == len(app))
            self.assertEqual(media[:a], before[:a])
            self.assertEqual(media[b:], before[b:])


if __name__ == "__main__":
    unittest.main()

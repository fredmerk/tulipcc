# SPDX-License-Identifier: MIT
"""Disposable #13 kit and in-memory flash only. No serial connection."""
import hashlib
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


if __name__ == "__main__":
    unittest.main()

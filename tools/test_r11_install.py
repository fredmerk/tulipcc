# SPDX-License-Identifier: MIT
"""Disposable #13 kit and in-memory flash only. No serial connection."""
import contextlib
import io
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

    def test_staging_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp) / "kit"
            shutil.copytree(r.OUTPUT / p.BLANK, folder, ignore=shutil.ignore_patterns("README.txt"))
            m = kit.portable_manifest(p.manifest(p.BLANK, writes=True))
            (folder / "manifest.json").write_text(json.dumps(m))
            for state in ("ota0", "ota1"):
                for mode in ("update", "recover"):
                    flags = ["--repair-app"] if mode == "recover" else []
                    result = self.run_cli(mode, "--preview", state, "--previous-kit", str(folder), *flags)
                    self.assertIn("RAM verified. No OTA switch.", result)
            self.run_cli("update", "--preview", "ota0", "--previous-kit", str(folder),
                         "--erase-user-data", success=False)

    def test_execution_guard(self):
        for mode in ("verify", "inspect", "install", "update", "recover"):
            for option in ("--dry-run", "--execute", "--select-trial"):
                self.run_cli(mode, option, success=False)
        self.run_cli("install", "--preview", "blank", "--erase-user-data", "--execute", success=False)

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


class ResidentStub(kit.ESP32S3StubLoader):
    """Real esptool sync, run_stub, CLI and compressed writes over fake replies."""

    def get_chip_description(self):
        return "ESP32-S3"

    def get_chip_features(self):
        return []

    def get_chip_revision(self):
        return 2

    def get_crystal_freq(self):
        return 40

    def get_usb_mode(self):
        return None

    def uses_usb_otg(self):
        return False

    def get_secure_boot_enabled(self):
        return False

    def get_encrypted_download_disabled(self):
        return False

    def read_mac(self, mac_type="BASE_MAC"):
        return self._port.identity if mac_type == "BASE_MAC" else None

    def flash_id(self):
        return 0x3980c2

    def read_spiflash_sfdp(self, address, bits):
        return 0xc2

    def run_spiflash_command(self, command):
        assert command in (0x66, 0x99)  # SPI flash reset, not a board reset.

    def flash_set_parameters(self, size):
        assert size == portable.SIZE

    def command(self, op=None, data=b"", *args, **kwargs):
        u = self._port
        if op == self.ESP_SYNC:
            u.syncs += 1
            if u.failure == "timeout":
                raise kit.esptool.FatalError("sync lost")
            return 0, b""
        if op is None:
            return int(u.failure == "rom"), b""
        raise AssertionError(f"unexpected command {op}")

    def check_command(self, description, op, data, *args, **kwargs):
        u = self._port
        assert self.WRITE_FLASH_ATTEMPTS == kit.esptool.loader.WRITE_BLOCK_ATTEMPTS == 1
        if op == self.ESP_FLASH_DEFL_BEGIN:
            u.size, _, _, u.start = portable.struct.unpack_from("<IIII", data)
            u.starts.append(u.start)
            u.blocks = bytearray()
        elif op == self.ESP_FLASH_DEFL_DATA:
            u.sent += 1
            if u.failure == "block":
                raise kit.esptool.FatalError("block failure")
            if u.failure == "serial":
                from serial import SerialException
                raise SerialException("serial failure")
            u.blocks.extend(data[16:])
        elif op == self.ESP_FLASH_DEFL_END:
            assert data == b"\x01\0\0\0"
            content = portable.zlib.decompress(u.blocks)
            assert len(content) == u.size
            u.media[u.start:u.start+u.size] = content
        elif op == self.ESP_SPI_FLASH_MD5:
            pos, size = portable.struct.unpack_from("<II", data)
            return hashlib.md5(u.media[pos:pos+size]).digest()
        else:
            raise AssertionError(description)


ResidentStub.STUB_CLASS = ResidentStub


class DispatchTests(unittest.TestCase):
    def setUp(self):
        self.assertEqual(kit.esptool.__version__, "4.14.0")
        self.uart = Mock(spec_set=["port", "is_open", "dtr", "rts", "flushInput", "media",
                                   "identity", "syncs", "failure", "starts", "sent", "blocks",
                                   "size", "start"], port="TEST", is_open=True, dtr=False, rts=False,
                         identity=b"sample", syncs=0, failure=None, starts=[], sent=0)
        rom = Mock(secure_download_mode=False, _port=self.uart, _trace_enabled=False, cache={})
        rom.uses_usb_otg.return_value = False
        self.stub = ResidentStub(rom)

    def test_old_dispatch_and_cleanup(self):
        # Previously no sync followed the preflight. Exercise the actual
        # overlap check and Windows cleanup before operation_func is entered.
        with tempfile.TemporaryDirectory() as tmp, patch.object(tempfile, "tempdir", tmp):
            with self.assertRaisesRegex(kit.esptool.FatalError, "overlapping address"):
                portable.transfer(self.stub, 0x3a0000, FF*4096)
            self.assertEqual(list(Path(tmp).iterdir()), [])
            with contextlib.redirect_stderr(io.StringIO()) as diagnostic, \
                    patch.object(Path, "unlink", side_effect=PermissionError("locked")), \
                    self.assertRaisesRegex(kit.esptool.FatalError, "overlapping address") as error:
                portable.transfer(self.stub, 0x3a0000, FF*4096)
            self.assertIn("locked", error.exception.__notes__[0])
            self.assertIn("cleanup failed", diagnostic.getvalue())
        self.assertFalse(self.uart.starts)

    def test_writer_guard(self):
        u = self.uart
        for failure in ("timeout", "rom", "identity", "closed", "port"):
            u.failure = failure
            u.is_open = failure != "closed"
            u.identity = b"second" if failure == "identity" else b"sample"
            with self.assertRaises((ValueError, kit.esptool.FatalError)):
                portable.sync_writer(self.stub, object() if failure == "port" else u, b"sample")
        self.assertFalse(u.starts)

    def test_dispatch(self):
        new = kit.verify(kit.KIT)
        source = r.OUTPUT / p.BLANK
        old = portable.payloads(source, kit.portable_manifest(p.manifest(p.BLANK, writes=True)))
        u = self.uart

        def program(a, b, data):
            portable.sync_writer(self.stub, u, b"sample")
            portable.transfer(self.stub, a, data)

        for failure in ("serial", "block", None):
            u.failure, u.starts, u.sent, u.syncs = failure, [], 0, 0
            u.media = portable.layout(old)
            u.media[0xd000:0xd020] = portable.active_record()
            execute = portable.prepare_execution(
                "update", new, previous=old, running=0, trial=True, backup=True, compatible=True,
                port=u.port, model="TULIP4_R11", program=program,
                observe=lambda: ([u.port], dict(portable.REQUIRED, model="TULIP4_R11", identity=u.identity)),
                read=lambda a,n: u.media[a:a+n], matches=lambda a,d: u.media[a:a+len(d)] == d,
                fingerprint=lambda: portable.sha(u.media))
            if failure:
                with self.assertRaisesRegex((OSError, kit.esptool.FatalError), failure+" failure"):
                    execute(requested=True)
                self.assertEqual((u.starts, u.sent), ([0x3a0000], 1))
                self.assertEqual(u.media[0xe000:0xf000], FF*4096)
            else:
                execute(requested=True)
                self.assertEqual((u.starts, u.syncs), ([0x3a0000, 0xe000], 2))
                self.assertEqual(u.media[0xe000:0xf000], portable.TRIAL)
            self.assertNotIn("WRITE_FLASH_ATTEMPTS", vars(ResidentStub))


class ExecutionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.new = kit.verify(kit.KIT)
        old = r.OUTPUT / p.BLANK
        p.verify(old, p.BLANK, writes=True)
        cls.old = portable.payloads(old, kit.portable_manifest(p.manifest(p.BLANK, writes=True)))

    def setUp(self):
        self.facts = dict(portable.REQUIRED, model="TULIP4_R11", identity="one")
        self.options = dict(observe=lambda: (["TEST"], self.facts), port="TEST", model="TULIP4_R11")
        self.conditions = dict(previous=self.old, backup=True, compatible=True, running=0)
        self.seed(0)

    def seed(self, slot):
        self.media = portable.layout(self.old)
        a, b = portable.SLOTS[0]
        c, d = portable.SLOTS[1]
        if slot:
            self.media[c:d] = self.media[a:b]
            self.media[a:b] = FF * (b-a)
        pos = portable.REGIONS[p.OTA][0] + slot * 4096
        seq = (1+slot).to_bytes(4, "little")
        record = seq + FF*20 + (2).to_bytes(4, "little")
        self.media[pos:pos+32] = record + portable.zlib.crc32(seq, 0xffffffff).to_bytes(4, "little")
        self.media[0xa32000:0xa32004] = b"user"
        self.media[0x9000:0x9004] = b"midi"
        self.conditions["running"] = slot

    def prepare(self, mode="update", **kwargs):
        return portable.prepare_ram(mode, self.new, self.media, **self.options,
                                    **dict(self.conditions, **kwargs))

    def test_both_directions_preserve_everything_else(self):
        for active in (0, 1):
            self.seed(active)
            a, b = portable.SLOTS[1-active]
            before = bytes(self.media)
            execute = self.prepare()
            with self.assertRaises(ValueError):
                execute()
            with self.assertRaises(ValueError):
                execute(requested=True, erase_user_data=True)
            self.assertEqual(self.media, before)
            ops = execute(requested=True)
            self.assertTrue(ops and all(a <= x < y <= b for _, _, x, y in ops))
            self.assertEqual(self.media[a:a+len(self.new[p.APP])], self.new[p.APP])
            self.assertEqual(self.media[:a], before[:a])
            self.assertEqual(self.media[b:], before[b:])
            self.assertFalse(self.prepare()(requested=True))

    def test_stale_and_changed_identity(self):
        execute = self.prepare()
        self.media[0xa32000] ^= 1
        with self.assertRaisesRegex(ValueError, "stale"):
            execute(requested=True)
        self.media[0xa32000] ^= 1
        with self.assertRaisesRegex(ValueError, "stale"):
            execute(requested=True)
        execute = self.prepare()
        self.facts["identity"] = "two"
        with self.assertRaisesRegex(ValueError, "device changed"):
            execute(requested=True)
        del self.facts["security_flags"]
        with self.assertRaises(ValueError):
            self.prepare()

    def test_update_blockers(self):
        before = bytes(self.media)
        for missing in (dict(backup=False), dict(compatible=False), dict(running=1), dict(previous=None)):
            with self.assertRaises(ValueError):
                self.prepare(**missing)
        for pos in (0xd01c, 0xd018, 0x8000, 0x10000, 0x3a0000):
            self.media[pos] ^= 1
            with self.assertRaises(ValueError):
                self.prepare()
            self.media[pos] ^= 1
        self.media[0xe000:0xe020] = self.media[0xd000:0xd020]
        with self.assertRaisesRegex(ValueError, "ambiguous"):
            self.prepare()
        self.media[0xe000:0xe020] = FF*32
        self.assertEqual(before, self.media)

    def test_repair_after_interrupted_staging(self):
        a, b = portable.SLOTS[1]
        before = bytes(self.media)
        def interrupt(media, start, end, data):
            media[start:start+4096] = data[:4096]
            raise OSError("stopped")
        with patch.object(portable, "apply_range", interrupt), self.assertRaises(OSError):
            self.prepare()(requested=True)
        with self.assertRaisesRegex(ValueError, "occupied"):
            self.prepare()
        with self.assertRaises(ValueError):
            self.prepare("recover")
        ops = self.prepare("recover", repair=True)(requested=True)
        self.assertEqual(ops[0][2], a+4096)
        self.assertEqual(before[:a], self.media[:a])
        self.assertEqual(before[b:], self.media[b:])

    def test_missing_application_and_corrupt_or_failed_boot(self):
        a, b = portable.SLOTS[0]
        c, d = portable.SLOTS[1]
        self.media[c:d] = self.media[a:b]
        self.media[a:b] = FF*(b-a)
        before = bytes(self.media)
        self.prepare("recover", repair=True)(requested=True)
        self.assertEqual(before[b:], self.media[b:])
        self.assertEqual(before[:a], self.media[:a])
        self.media[a] ^= 1
        with self.assertRaisesRegex(ValueError, "corrupt"):
            self.prepare("recover", repair=True)
        self.media[0xd018] = 4
        with self.assertRaisesRegex(ValueError, "failed boot"):
            self.prepare("recover", repair=True)

    def test_transport_with_fake_flash_only(self):
        flash = Flash()
        flash.data[:] = self.media
        inputs = dict(read=flash.read_flash, matches=lambda a,d: kit.matches(flash, a, d),
                      fingerprint=lambda: kit.sha(flash.data),
                      program=lambda a,b,d: kit.program_range(flash, a, b, d))
        with patch.object(kit, "transfer", Flash.write):
            execute = portable.prepare_execution("update", self.new, **inputs, **self.options,
                                                 **self.conditions)
            result = execute(requested=True)
            self.assertEqual([(a, b) for _, _, a, b in result], flash.ops)
            with self.assertRaisesRegex(ValueError, "stale"):
                execute(requested=True)
            before = list(flash.ops)
            for bad in (("ota_1", "write", 0, 4096), ("ota_0", "write", 0x10000, 0x11000),
                        ("ota_1", "erase", 0x3a0000, 0x3a1000)):
                with patch.object(portable, "operations", return_value=(bad,)), self.assertRaises(ValueError):
                    portable.prepare_execution("update", self.new, **inputs, **self.options,
                                               **self.conditions)
            self.assertEqual(before, flash.ops)

    def test_first_trial(self):
        before = bytes(self.media)
        ops = self.prepare(trial=True)(requested=True)
        self.assertEqual(ops[-1], (p.OTA, "write", 0xe000, 0xf000))
        self.assertEqual(self.media[0xe000:0xf000], portable.TRIAL)
        self.assertEqual(self.media[:0xe000], before[:0xe000])
        self.assertEqual(self.media[0xf000:0x3a0000], before[0xf000:0x3a0000])
        self.assertEqual(self.media[0x730000:], before[0x730000:])
        with self.assertRaises(ValueError):
            self.prepare(trial=True)
        self.seed(1)
        with self.assertRaises(ValueError):
            self.prepare(trial=True)
        self.seed(0)
        self.media[0x10000] ^= 1
        with self.assertRaises(ValueError):
            self.prepare(trial=True)

    def test_trial_commit_barrier(self):
        # Completed stage, no new app transfers. Even a false positive digest
        # cannot authorize selection with a failed byte comparison.
        self.prepare()(requested=True)
        def matches(pos, data):
            return self.media[pos:pos+len(data)] == data

        program = Mock()
        for bad in (0x3a0000, 0x3a0000+len(self.new[p.APP])-1, 0x10000, 0xd000):
            def read(pos, count):
                data = self.media[pos:pos+count]
                if corrupt and pos <= bad < pos+count:
                    data[bad-pos] ^= 1
                return data

            corrupt = False
            execute = portable.prepare_execution("update", self.new, read=read, matches=matches,
                                                 fingerprint=lambda: 1, program=program, trial=True,
                                                 **self.options, **self.conditions)
            corrupt = True
            with self.assertRaisesRegex(ValueError, "readback"):
                execute(requested=True)
            program.assert_not_called()
        ops = self.prepare(trial=True)(requested=True)
        self.assertEqual(len(ops), 1)

    def test_manual_rom_only(self):
        import serial
        from esptool.targets import esp32s3

        def inactive():
            self.assertFalse(uart.rts or uart.dtr)

        uart = Mock(open=Mock(side_effect=inactive))
        rom = Mock(spec_set=["secure_download_mode", "flush_input", "sync", "sync_stub_detected", "get_security_info",
                             "get_secure_boot_enabled", "get_flash_encryption_enabled", "read_reg",
                             "EFUSE_RD_REPEAT_DATA3_REG", "read_mac", "get_chip_description",
                             "get_psram_cap", "get_crystal_freq", "flash_type",
                             "_get_efuse_flash_voltage", "run_stub"])
        rom.secure_download_mode = rom.sync_stub_detected = False
        rom.EFUSE_RD_REPEAT_DATA3_REG = 0
        rom.get_security_info.return_value = dict(chip_id=9, flags=0, flash_crypt_cnt=0)
        rom.get_secure_boot_enabled.return_value = rom.get_flash_encryption_enabled.return_value = False
        rom.read_reg.return_value = 0
        rom.read_mac.return_value = b"sample"
        rom.get_chip_description.return_value = "ESP32-S3 (QFN56) (revision v0.2)"
        rom.get_psram_cap.return_value = 3
        rom.get_crystal_freq.return_value = 40
        rom.flash_type.return_value = 1
        rom._get_efuse_flash_voltage.return_value = "3.3V"
        stub = Mock(spec_set=["sync", "sync_stub_detected", "STUB_CLASS", "WRITE_FLASH_ATTEMPTS", "flash_set_parameters", "_port", "IS_STUB", "read_mac", "read_flash", "flash_md5sum", "flash_id"])
        stub.STUB_CLASS = kit.ESP32S3StubLoader
        stub.sync_stub_detected = stub.IS_STUB = True
        stub.read_mac.return_value = b"sample"
        stub.flash_id.return_value = 0x3980c2
        stub.read_flash.side_effect = lambda a,n: self.media[a:a+n]
        stub.flash_md5sum.side_effect = lambda a,n: hashlib.md5(self.media[a:a+n]).hexdigest()
        rom.run_stub.return_value = stub
        ports = [Mock(device="TEST")]
        with patch.object(serial, "Serial", return_value=uart) as opening, \
                patch("serial.tools.list_ports.comports", return_value=ports), \
                patch.object(esp32s3, "ESP32S3ROM", return_value=rom):
            args = ("TEST", "TULIP4_R11", True)
            with self.assertRaises(ValueError):
                portable.read_only(*args, False, False, None)
            opening.assert_not_called()
            portable.read_only(*args, True, False, None)
            rom.run_stub.assert_not_called()
            uart.close.assert_called_once()
            for mode in ("inspect", "update", "recover"):
                portable.read_only(*args, True, True, lambda *io: portable.diagnostic(mode, self.old, *io))
            calls = []
            stub._port = uart
            def write(argv, esp):
                self.assertIs(esp, stub)
                self.assertEqual(esp.WRITE_FLASH_ATTEMPTS, 1)
                self.assertEqual(kit.esptool.loader.WRITE_BLOCK_ATTEMPTS, 1)
                self.assertEqual(argv[:-2], ["--chip", "esp32s3", "--port", "TEST", "--baud", "115200",
                                             "--before", "no_reset_no_sync", "--after", "no_reset_stub",
                                             "write_flash", "--flash_mode", "keep", "--flash_freq", "keep",
                                             "--flash_size", "keep", "--compress", "--no-progress"])
                pos = int(argv[-2], 16)
                data = Path(argv[-1]).read_bytes()
                calls.append(pos)
                self.media[pos:pos+len(data)] = data
                print("Hash of data verified. Staying in flasher stub.")

            request = ("update", self.new, dict(self.conditions, trial=True), False)
            with patch.object(kit.esptool, "main", side_effect=write):
                portable._session(*args, True, True, None, b"sample", request)
            self.assertEqual(stub.sync.call_count, len(calls))
            self.assertEqual(calls[-1], 0xe000)
            self.assertEqual(self.media[0xe000:0xf000], portable.TRIAL)
            self.seed(0)
            uart.close.side_effect = OSError("port close")
            with patch.object(kit.esptool, "main", side_effect=OSError("initial")) as failed, \
                    contextlib.redirect_stderr(io.StringIO()), self.assertRaisesRegex(OSError, "initial") as error:
                portable._session(*args, True, True, None, b"sample", request)
            self.assertIn("port close", error.exception.__notes__[0])
            uart.close.side_effect = None
            failed.assert_called_once()
            self.assertEqual(self.media[0xe000:0xf000], FF*4096)
            rom.get_security_info.return_value["flags"] = 1
            with self.assertRaises(ValueError):
                portable.read_only(*args, True, True, None)
            self.assertEqual(rom.run_stub.call_count, 5)
            self.assertEqual(uart.close.call_count, 7)

    def test_diagnostics_never_write(self):
        a = portable.SLOTS[0][0]
        self.media[a:a+len(self.new[p.APP])] = self.new[p.APP]
        before = bytes(self.media)
        with patch.object(portable, "apply_range", side_effect=AssertionError("write")):
            for mode in ("inspect", "update", "recover"):
                portable.diagnostic(mode, self.new, lambda x,n: self.media[x:x+n],
                                    lambda x,data: self.media[x:x+len(data)] == data, lambda: "one")
            self.assertFalse(self.prepare()(requested=True))
        self.assertEqual(before, self.media)


if __name__ == "__main__":
    unittest.main()

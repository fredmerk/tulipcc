# SPDX-License-Identifier: MIT
"""Synthetic release evidence only. No modifications to real inventories."""
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import release_content as rc


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.rev = "a" * 40
        self.pin = "b" * 40
        self.deps = {"amy": {"revision": self.pin, "status": "VERIFIED"}}
        self.reviews = {}
        self.patterns = {"test-bank": [b"forbidden-synthetic-payload"]}
        fake = patch.object(rc, "fingerprints", return_value=self.patterns)
        fake.start()
        self.addCleanup(fake.stop)
        with zipfile.ZipFile(self.folder / "source.zip", "w") as z:
            z.writestr("LICENSE", b"test")
        with tarfile.open(self.folder / "source.tar.gz", "w:gz") as t:
            info = tarfile.TarInfo("LICENSE")
            info.size = 4
            t.addfile(info, io.BytesIO(b"test"))
        for scope in ("Windows", "R11"):
            self.make(scope)
        for scope in rc.SUBJECTS:
            names = ["source.zip", "source.tar.gz"] if scope == "source" else [scope + ".zip"]
            self.reviews[scope] = dict(
                approved=True, reviewer="fixture",
                sha256={n: rc.digest((self.folder / n).read_bytes()) for n in names},
                evidence=dict.fromkeys(rc.SUBJECTS[scope],
                                       "https://github.com/fredmerk/tulipcc/commit/" + self.rev))

    def git(self, *args):
        if args[0] == "ls-tree":
            return b"100644 blob 30d74d258442c7c65512eafab474568dd706c430\tLICENSE\0"
        if args[0] == "status":
            return b""
        return (self.pin if args[0] == "-C" else self.rev).encode()

    def make(self, scope, extra=b"", missing=None, corrupt=False, drift=None):
        files = {name: b"test" for name in rc.FILES[scope]}
        for name in rc.COMMON - {"README.txt"}:
            files[name] = (rc.ROOT / name).read_bytes()
        win = scope == "Windows"
        label = "Windows-x86_64-Release" if win else "TULIP4_R11-Writes"
        stamp = self.rev[:12].encode() + b"\n1024 x 600 v0.0.0-dev" + extra
        if win:
            files["tulip.exe"] = b"Windows x86-64\nRelease\n" + stamp
            files["build_identity.json"] = json.dumps(dict(configuration="Release", dirty=False,
                product="Modula", revision=self.rev, target="windows-x86_64", version="0.0.0-dev")).encode()
        else:
            files["LICENSES/Xtensa-HAL.txt"] = (rc.ROOT / "LICENSES/Xtensa-HAL.txt").read_bytes()
            files["notices/LittleFS.txt"] = (rc.ROOT / "tulip/esp32s3/third_party/littlefs/LICENSE").read_bytes()
            data = bytes(12) + b"\x09\0WRITES\n" + stamp
            files["modula.bin"] = data + bytes.fromhex(rc.digest(data))
        if drift:
            files[drift] += b"altered"
        records = {n: dict(bytes=len(d), sha256=rc.digest(d)) for n, d in files.items()}
        if corrupt:
            records["README.txt"]["sha256"] = "0" * 64
        files["manifest.json"] = json.dumps(dict(files=records, target=label, version="0.0.0-dev",
            AMY=self.pin, build_revision=self.rev, build_dirty=False)).encode()
        with zipfile.ZipFile(self.folder / (scope + ".zip"), "w") as z:
            for name, content in files.items():
                if name != missing:
                    z.writestr(name, content)

    def errors(self):
        return "\n".join(rc.audit(self.folder, self.reviews, {}, self.deps, self.git))

    def test_complete(self):
        self.assertEqual(self.errors(), "")

    def test_content(self):
        self.make("R11", extra=self.patterns["test-bank"][0])
        self.assertIn("excluded content", self.errors())

    def test_notice(self):
        self.make("Windows", missing="notices/SDL2.txt")
        self.assertIn("missing or unexpected", self.errors())

    def test_font_notice(self):
        self.make("Windows", drift="LICENSES/Montserrat-OFL.txt")
        self.assertIn("notice drift", self.errors())

    def test_hal_notice(self):
        self.make("R11", drift="LICENSES/Xtensa-HAL.txt")
        self.assertIn("notice drift", self.errors())

    def test_digest(self):
        self.make("Windows", corrupt=True)
        self.assertIn("changed README", self.errors())

    def test_scope(self):
        del self.reviews["source"]
        self.assertIn("source: missing", self.errors())

    def test_stale(self):
        self.make("Windows", extra=b"updated")
        self.assertIn("stale artifact", self.errors())

    def test_evidence(self):
        del self.reviews["R11"]["evidence"]["AMY"]
        self.assertIn("missing human evidence", self.errors())

    def test_rights(self):
        self.deps["amy"]["status"] = "PENDING"
        self.assertEqual(self.errors().count("unresolved dependency amy"), 3)

    def test_source(self):
        with zipfile.ZipFile(self.folder / "source.zip", "w"):
            pass
        self.assertIn("incomplete source", self.errors())


if __name__ == "__main__":
    unittest.main()

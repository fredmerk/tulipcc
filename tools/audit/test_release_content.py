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

import check_licenses as checker
import release_content as rc


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.rev = "a" * 40
        self.pin = "b" * 40
        self.deps = {"amy": dict(revision=self.pin, status="PENDING per-file and distribution review",
                                 license_indication="MIT", upstream="fixture", evidence="fixture")}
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
                approved=True, reviewer="fixture", scope=scope, revision=self.rev, amy=self.pin,
                sha256={n: rc.digest((self.folder / n).read_bytes()) for n in names},
                evidence=dict.fromkeys(rc.SUBJECTS[scope] |
                                       {"decision", "inputs", "rights", "delegation", "absence"},
                                       "https://github.com/fredmerk/tulipcc/commit/" + self.rev))

    def git(self, *args):
        if args[0] == "ls-tree":
            return b"100644 blob 30d74d258442c7c65512eafab474568dd706c430\tLICENSE\0"
        if args[0] == "status":
            return b""
        return (self.pin if args[0] == "-C" else self.rev).encode()

    def make(self, scope, extra=b"", missing=None, corrupt=False, drift=None, version=None):
        version = version or (rc.ROOT / "VERSION").read_text().strip()
        files = {name: b"test" for name in rc.FILES[scope]}
        for name in rc.COMMON - {"README.txt"}:
            files[name] = (rc.ROOT / name).read_bytes()
        win = scope == "Windows"
        label = "Windows-x86_64-Release" if win else "TULIP4_R11-Writes"
        stamp = self.rev[:12].encode() + b"\n1024 x 600 v" + version.encode() + extra
        if win:
            files["tulip.exe"] = b"Windows x86-64\nRelease\n" + stamp
            files["build_identity.json"] = json.dumps(dict(configuration="Release", dirty=False,
                product="Modula", revision=self.rev, target="windows-x86_64", version=version)).encode()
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
        files["manifest.json"] = json.dumps(dict(files=records, target=label, version=version,
            AMY=self.pin, build_revision=self.rev, build_dirty=False)).encode()
        with zipfile.ZipFile(self.folder / (scope + ".zip"), "w") as z:
            for name, content in files.items():
                if name != missing:
                    z.writestr(name, content)

    def errors(self):
        return "\n".join(rc.audit(self.folder, self.reviews, {}, self.deps, self.candidate_git))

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
        del self.reviews["R11"]["evidence"]["rights"]
        self.assertEqual(self.errors(), "R11: missing human evidence for rights")
        self.deps["amy"]["status"] = "PENDING"
        with self.assertRaisesRegex(ValueError, "unknown AMY status"):
            self.errors()

    def test_ambiguous_or_extra_reviews(self):
        with patch.dict(self.reviews, {"recursive": self.reviews["source"]}):
            self.assertIn("Unexpected decision scope", self.errors())
        with patch.dict(self.reviews["Windows"]["evidence"], {"absence": "unknown"}):
            self.assertIn("Windows: missing human evidence for absence", self.errors())
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            json.loads('{"source": {}, "source": {}}', object_pairs_hook=checker.unique_fields)

    def test_success_never_grants_distribution(self):
        with patch("sys.argv", ["checker", "--release"]), patch.object(checker, "rows", return_value={}), \
                patch.object(checker, "inventory_errors", return_value=[]), patch.object(rc, "audit", return_value=[]), \
                patch("subprocess.check_output", return_value=b""), patch("sys.stdout", new_callable=io.StringIO) as out:
            self.assertEqual(checker.main(), 0)
            self.assertIn("No distribution permission", out.getvalue())

    def test_source(self):
        with zipfile.ZipFile(self.folder / "source.zip", "w"):
            pass
        self.assertIn("incomplete source", self.errors())

    # Scoped tests reuse only the in-memory synthetic review above.
    def scoped(self, scope="Windows"):
        self.assets = {}
        self.target = scope
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.case = None if scope == "recursive" else Path(tmp.name)
        d = self.reviews["source" if scope == "recursive" else scope].copy()
        if self.case:
            for name in d["sha256"]:
                (self.case / name).write_bytes((self.folder / name).read_bytes())
        else:
            d["sha256"] = {"tracked-trees": rc.digest(self.git("ls-tree") * 2)}
        d.update(scope=scope, revision=self.rev, amy=self.pin)
        d["evidence"] = d["evidence"].copy()
        if scope == "recursive":
            del d["evidence"]["absence"]
        self.record = {scope: d}
        return d

    def candidate(self):
        return rc.audit(self.case, self.record, self.assets, self.deps, self.candidate_git, rc.ROOT, self.target)

    def candidate_git(self, *args):
        if args[0] == "-C" and "status" in args:
            return b""
        if args == ("rev-parse", "HEAD:amy"):
            return self.pin.encode()
        if args[0] == "-C" and "ls-tree" in args:
            return self.git("ls-tree")
        return self.git(*args)

    def test_scope_is_not_global(self):
        self.scoped()
        self.assertEqual(self.candidate(), [])
        self.reviews = self.record
        self.assertIn("R11: missing", self.errors())
        self.record = {}
        self.assertIn("decision", self.candidate()[0])

    def test_global_reuses_only_matching_records(self):
        self.reviews["Windows"] = self.scoped()
        self.assertEqual(self.errors(), "")
        self.reviews["R11"] = self.reviews["Windows"]
        self.assertIn("R11: wrong scope", self.errors())

    def test_common_candidate(self):
        for field in ("revision", "amy"):
            with patch.dict(self.reviews["source"], {field: "0" * 40}):
                self.assertIn("source: wrong scope, revision or AMY pin", self.errors())
        self.make("R11", version="wrong-version")
        self.assertIn("wrong candidate version", self.errors())

    def test_pending_asset_is_local_to_content(self):
        self.scoped()
        self.assets["LICENSE"] = {"status": "PENDING"}
        self.assertTrue(any("pending asset" in e for e in self.candidate()))
        self.assets = {"tools/audit/test_release_content.py": {"status": "PENDING"}}
        self.assertEqual(self.candidate(), [])
        errors = rc.audit(self.folder, self.reviews, self.assets, self.deps, self.candidate_git)
        self.assertEqual(errors, ["source: 1 unresolved inventory assets"])

    def test_scope_identity(self):
        d = self.scoped()
        for key, wrong in (("scope", "R11"), ("revision", self.pin), ("amy", self.rev),
                           ("approved", False), ("sha256", {}), ("reviewer", "")):
            with self.subTest(field=key), patch.dict(d, {key: wrong}):
                self.assertTrue(self.candidate())
        self.record = {"R11": d}
        self.assertTrue(self.candidate())
        self.deps["amy"]["revision"] = self.rev
        with self.assertRaisesRegex(ValueError, "AMY pin"):
            self.candidate()

    def test_scope_unknown_dependency_or_extra_pin(self):
        self.scoped()
        with patch.dict(self.deps, {"other": self.deps["amy"]}):
            with self.assertRaisesRegex(ValueError, "unsupported"):
                self.candidate()
        self.deps["amy"]["status"] = "UNKNOWN"
        with self.assertRaisesRegex(ValueError, "unknown AMY status"):
            self.candidate()

    def test_scope_missing_provenance(self):
        self.scoped()
        self.deps["amy"]["license_indication"] = "UNKNOWN"
        with self.assertRaisesRegex(ValueError, "missing AMY provenance"):
            self.candidate()

    def test_scope_evidence(self):
        d = self.scoped()
        for key in list(d["evidence"]):
            with self.subTest(topic=key), patch.dict(d["evidence"]):
                del d["evidence"][key]
                self.assertTrue(self.candidate())
        d["evidence"]["absence"] = "unknown"
        self.assertTrue(self.candidate())

    def test_scoped_content_still_blocked(self):
        d = self.scoped()
        name = "Windows.zip"
        for change in (dict(extra=self.patterns["test-bank"][0]), dict(corrupt=True),
                       dict(drift="LICENSE"), dict(missing="notices/SDL2.txt")):
            self.make("Windows", **change)
            data = (self.folder / name).read_bytes()
            (self.case / name).write_bytes(data)
            d["sha256"][name] = rc.digest(data)
            with self.subTest(change=change):
                self.assertTrue(self.candidate())

    def test_r11_requires_own_evidence(self):
        d = self.scoped("R11")
        self.assertEqual(self.candidate(), [])
        d["evidence"] = self.reviews["Windows"]["evidence"]
        self.assertTrue(self.candidate())

    def test_scoped_source_needs_both_exports_and_resolved_assets(self):
        self.scoped("source")
        self.assertEqual(self.candidate(), [])
        self.assets["LICENSE"] = {"status": "PENDING"}
        self.assertIn("assets", self.candidate()[0])
        (self.case / "unexpected").write_bytes(b"test")
        with self.assertRaisesRegex(ValueError, "unexpected"):
            self.candidate()

    def test_recursive_needs_full_dependency(self):
        d = self.scoped("recursive")
        self.assertIn("unresolved dependency", self.candidate()[0])
        self.deps["amy"]["status"] = "VERIFIED"
        self.assertEqual(self.candidate(), [])
        d["sha256"] = {}
        self.assertTrue(self.candidate())


class InventoryTests(unittest.TestCase):
    def setUp(self):
        self.blob = "a" * 40
        self.pin = "b" * 40
        self.legacy_pin = self.pin
        self.assets = {"art.png": dict(status="VERIFIED", git_blob=self.blob, license="MIT",
                                       source="fixture", evidence="reviewed fixture")}
        self.deps = {"amy": dict(status="PENDING per-file and distribution review", revision=self.pin,
                                 license_indication="MIT", upstream="fixture", evidence="fixture")}

    def errors(self, extra=""):
        def git(*args):
            if args[0] == "ls-tree":
                return f"160000 commit {self.legacy_pin}\tamy\0".encode()
            return (f"160000 {self.pin} 0\tamy\0" + f"100644 {self.blob} 0\tart.png\0" + extra).encode()
        return checker.inventory_errors(self.assets, self.deps, git)

    def test_reuse_and_change(self):
        self.assertEqual(self.errors(), [])
        self.assertTrue(self.errors(f"100644 {self.blob} 0\tnew.wav\0"))
        self.blob = "c" * 40
        self.assertIn("Missing or mismatched asset: art.png", self.errors())

    def test_pin_and_evidence(self):
        self.pin = "c" * 40
        self.assertIn("Missing or mismatched dependency: amy", self.errors())
        self.deps["amy"]["revision"] = self.pin
        self.assertIn("New or changed dependency requires review: amy", self.errors())
        self.assets["art.png"]["evidence"] = " unknown "
        self.assertIn("Missing asset review evidence: art.png", self.errors())


if __name__ == "__main__":
    unittest.main()

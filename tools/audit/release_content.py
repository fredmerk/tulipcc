# SPDX-License-Identifier: MIT
"""Check exact distribution inputs. Human review is an external trust input."""
import hashlib
import json
from pathlib import Path
import re
import struct
import tarfile
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[2]
COMMON = {"LICENSES/Montserrat-OFL.txt", "LICENSES/FontAwesome-5.9.0.txt",
          "LICENSE", "THIRD_PARTY_NOTICES.md", "docs/INSTALL.md",
          "docs/RELEASE_NOTES_1_0_0.md", "README.txt", "amy/LICENSE",
          "lv_binding_micropython_tulip/LICENSE", "lv_binding_micropython_tulip/lvgl/LICENCE.txt"}
RUNTIME = {"notices/GPL-3.0.txt", "notices/GCC-exception.txt"}
FILES = {
    "Windows": COMMON | RUNTIME | {"tulip.exe", "SDL2.dll", "build_identity.json",
                         "notices/SDL2.txt", "notices/MinGW-w64.txt", "notices/miniaudio.txt"},
    "R11": COMMON | RUNTIME | {"notices/newlib.txt", "LICENSES/Xtensa-HAL.txt",
                     "modula.bin", "notices/LittleFS.txt", "notices/IDF.txt",
                     "notices/FreeRTOS.txt", "notices/MbedTLS.txt"},
}
SUBJECTS = {
    "source": {"source-tree", "gitlinks", "generated-content", "archives"},
    "Windows": {"AMY", "LVGL-fonts", "bitmap-fonts", "SDL-MinGW-Miniaudio", "linked-content", "notices-source"},
    "R11": {"AMY", "LVGL-fonts", "IDF-Xtensa-LittleFS", "linked-content", "notices-source"},
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def fingerprints():
    """Use pinned source data, never a previous build or a sample download."""
    amy = ROOT / "amy"
    table = (amy / "src/patches.h").read_bytes()
    result = {}
    for number, command in re.findall(rb'/\* (\d+): .*?\*/ "([^"]+)"', table):
        n = int(number)
        if n < 256 or n == 258 or n >= 384:
            key = "Juno" if n < 128 else "DX7" if n < 256 else "kits"
            result.setdefault(key, []).append(command)
    require([len(result[k]) for k in ("Juno", "DX7", "kits")] == [128, 128, 9], "patch inventory")
    base = amy / "sounds/gamma9001"
    for row in json.loads((base / "manifest.json").read_bytes()):
        with wave.open(str(base / row["file"])) as w:
            require((w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 22050), "PCM format")
            raw = w.readframes(w.getnframes())
            require(len(raw) == 2 * row["frames"], "PCM length")
            result.setdefault("Gamma808" if row["bank"] == "tr808" else "Gamma9001", []).append(raw)
    for key, count in (("Gamma808", 19), ("Gamma9001", 136)):
        data = (amy / ("src/pcm_" + key.lower() + ".h")).read_text()
        entries = re.findall(r"\{(\d+), (\d+), (\d+), (\d+), (\d+)\}", data)[:count]
        require(len(entries) == len(result[key]) == count, key + " inventory")
        result[key + "-map"] = [b"".join(struct.pack("<IIIIB3x", *map(int, e)) for e in entries)]
    return result


def matches(data, patterns):
    return {name: n for name, values in patterns.items() if (n := sum(v in data for v in values))}


def check_zip(path, scope, patterns, revision, amy, assets):
    with zipfile.ZipFile(path) as package:
        names = package.namelist()
        require(sorted(names) == sorted(FILES[scope] | {"manifest.json"}), "missing or unexpected member/notice")
        require(sum(x.file_size for x in package.infolist()) <= 64 << 20, "oversized package")
        raw = package.read("manifest.json")
        require(not matches(raw, patterns), "excluded content in manifest")
        meta = json.loads(raw)
        require(set(meta["files"]) == FILES[scope], "incomplete manifest")
        require(meta["build_revision"] == revision and meta["AMY"] == amy and
                meta["build_dirty"] is False, "wrong build or AMY pin")
        expected = "Windows-x86_64-Release" if scope == "Windows" else "TULIP4_R11-Writes"
        require(meta["target"] == expected, "wrong target")
        for name, record in meta["files"].items():
            content = package.read(name)
            require(content and record == {"bytes": len(content), "sha256": digest(content)},
                    "missing or changed " + name)
            if name in COMMON - {"README.txt"} or name in {"notices/LittleFS.txt", "LICENSES/Xtensa-HAL.txt"}:
                src = "tulip/esp32s3/third_party/littlefs/LICENSE" if name.startswith("notices/") else name
                require(content == (ROOT / src).read_bytes(), "notice drift " + name)
            found = matches(content, patterns)
            require(not found, f"{name} excluded content {found}")
            for item, data in assets.items():
                require(data not in content, "pending asset in " + name + ": " + item)
        if scope == "Windows":
            identity = json.loads(package.read("build_identity.json"))
            require(identity == dict(configuration="Release", dirty=False, product="Modula",
                                    revision=revision, target="windows-x86_64", version=meta["version"]),
                    "Windows identity")
            marker = b"Windows x86-64\nRelease\n"
            payload = package.read("tulip.exe")
        else:
            marker = b"WRITES\n"
            payload = package.read("modula.bin")
            require(payload[12:14] == b"\x09\0" and hashlib.sha256(payload[:-32]).digest() == payload[-32:],
                    "invalid ESP32-S3 image")
        require(marker + revision[:12].encode() + b"\n1024 x 600" in payload and
                meta["version"].encode() in payload, "embedded identity")


def source_files(path, expected):
    # Compare unprefixed local Git exports. Symlinks are read as data, never extracted.
    seen = set()

    def check(name, data):
        require(name in expected and name not in seen, "unexpected source member " + name)
        seen.add(name)
        blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
        require(blob == expected[name], "source mismatch " + name)

    if path.suffix == ".zip":
        with zipfile.ZipFile(path) as z:
            require(sum(i.file_size for i in z.infolist()) <= 512 << 20, "oversized source ZIP")
            for item in z.infolist():
                if not item.is_dir():
                    check(item.filename, z.read(item))
    else:
        with tarfile.open(path, "r:gz") as tar:
            total = 0
            for item in tar:
                total += item.size
                require(total <= 512 << 20, "oversized source tar")
                if item.isdir():
                    continue
                require(item.isfile() or item.issym(), "unsupported tar entry")
                check(item.name, item.linkname.encode() if item.issym() else tar.extractfile(item).read())
    require(seen == set(expected), "incomplete source archive")


def review(scope, artifacts, decision):
    require(isinstance(decision, dict), "invalid review")
    require(decision.get("sha256") == artifacts, "missing or stale artifact review")
    require(isinstance(decision.get("reviewer"), str) and decision["reviewer"].strip() and decision.get("approved") is True,
            "human approval required")
    evidence = decision.get("evidence", {})
    require(isinstance(evidence, dict), "invalid evidence")
    for key in sorted(SUBJECTS[scope]):
        require(re.fullmatch(r"https://github\.com/fredmerk/tulipcc/(?:issues/\d+#issuecomment-\d+|commit/[0-9a-f]{40})",
                             evidence.get(key, "")), "missing human evidence for " + key)


def audit(folder, approvals, assets, deps, git):
    require(folder is not None and folder.is_dir(), "provide --artifacts with source.zip, source.tar.gz, Windows.zip and R11.zip")
    require(not git("status", "--porcelain", "--ignore-submodules=none"), "review requires clean tree")
    require(set(p.name for p in folder.iterdir()) == {"source.zip", "source.tar.gz", "Windows.zip", "R11.zip"},
            "incomplete or unexpected artifact scope (source.zip, source.tar.gz, Windows.zip, R11.zip)")
    revision = git("rev-parse", "HEAD").decode().strip()
    amy = deps["amy"]["revision"]
    require(git("-C", "amy", "rev-parse", "HEAD").decode().strip() == amy, "AMY pin")
    expected = {}
    for entry in git("ls-tree", "-rz", "HEAD").decode().split("\0"):
        if entry:
            meta, name = entry.split("\t", 1)
            if meta.split()[1] == "blob":
                expected[name] = meta.split()[2]
    pending = {n: (ROOT / n).read_bytes() for n, row in assets.items() if row["status"] != "VERIFIED"}
    patterns = fingerprints()
    errors = []
    for scope in SUBJECTS:
        filenames = ("source.zip", "source.tar.gz") if scope == "source" else (scope + ".zip",)
        try:
            hashes = {}
            for filename in filenames:
                path = folder / filename
                require(path.stat().st_size <= 256 << 20, "oversized archive")
                hashes[filename] = digest(path.read_bytes())
                if scope == "source":
                    source_files(path, expected)
                else:
                    check_zip(path, scope, patterns, revision, amy, pending)
            print(scope, "composition OK", hashes)
        except (ValueError, KeyError, OSError, TypeError, zipfile.BadZipFile, tarfile.TarError) as e:
            errors.append(f"{scope}: {e}")
            continue
        if scope == "source" and pending:
            errors.append(f"source: {len(pending)} unresolved inventory assets, first: {sorted(pending)[0]}")
        for name, dep in deps.items():
            if dep["status"] != "VERIFIED":
                errors.append(f"{scope}: unresolved dependency {name}")
        try:
            review(scope, hashes, approvals.get(scope, {}))
        except ValueError as e:
            errors.append(f"{scope}: {e}")
    return errors

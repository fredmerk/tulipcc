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


def fingerprints(root=ROOT):
    """Use pinned source data, never a previous build or a sample download."""
    amy = root / "amy"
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


def check_zip(path, scope, patterns, revision, amy, assets, root=ROOT):
    with zipfile.ZipFile(path) as package:
        names = package.namelist()
        require(sorted(names) == sorted(FILES[scope] | {"manifest.json"}), "missing or unexpected member/notice")
        require(sum(x.file_size for x in package.infolist()) <= 64 << 20, "oversized package")
        raw = package.read("manifest.json")
        require(not matches(raw, patterns), "excluded content in manifest")
        for item, data in assets.items():
            require(data not in raw, "pending asset in manifest: " + item)
        meta = json.loads(raw)
        require(set(meta["files"]) == FILES[scope], "incomplete manifest")
        require(meta["build_revision"] == revision and meta["AMY"] == amy and
                meta["build_dirty"] is False, "wrong build or AMY pin")
        expected = "Windows-x86_64-Release" if scope == "Windows" else "TULIP4_R11-Writes"
        require(meta["version"] == (root / "VERSION").read_text().strip() and meta["version"],
                "wrong candidate version")
        require(meta["target"] == expected, "wrong target")
        for name, record in meta["files"].items():
            content = package.read(name)
            require(content and record == {"bytes": len(content), "sha256": digest(content)},
                    "missing or changed " + name)
            if name in COMMON - {"README.txt"} or name in {"notices/LittleFS.txt", "LICENSES/Xtensa-HAL.txt"}:
                src = "tulip/esp32s3/third_party/littlefs/LICENSE" if name.startswith("notices/") else name
                require(content == (root / src).read_bytes(), "notice drift " + name)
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


def review(scope, artifacts, decision, revision, pin):
    require(isinstance(decision, dict) and set(decision) == {
        "reviewer", "approved", "sha256", "evidence", "scope", "revision", "amy"
    }, "incomplete or unexpected decision fields")
    require(decision["scope"] == scope and decision["revision"] == revision and decision["amy"] == pin,
            "wrong scope, revision or AMY pin")
    require(decision.get("sha256") == artifacts, "missing or stale artifact review")
    require(isinstance(decision.get("reviewer"), str) and decision["reviewer"].strip() and decision.get("approved") is True,
            "human approval required")
    evidence = decision.get("evidence", {})
    require(isinstance(evidence, dict), "invalid evidence")
    topics = SUBJECTS["source" if scope == "recursive" else scope] | {"decision", "rights", "inputs"}
    if scope != "recursive":
        topics.add("absence")
    if decision["reviewer"] != "Fred":
        topics.add("delegation")
    require(not set(evidence) - topics, "unexpected evidence topic")
    for key in sorted(topics):
        require(re.fullmatch(r"https://github\.com/fredmerk/tulipcc/(?:issues/\d+#issuecomment-\d+|commit/[0-9a-f]{40})",
                             evidence.get(key, "")), "missing human evidence for " + key)


def audit(folder, decisions, assets, deps, git, root=ROOT, scope=None):
    """A release is the union of three exact reviews at one clean checkout."""
    require(scope in (*SUBJECTS, "recursive", None), "unknown scope")
    scopes = (scope,) if scope else tuple(SUBJECTS)
    require(not git("status", "--porcelain", "--ignore-submodules=none"), "review requires clean tree")
    require(not git("-C", "amy", "status", "--porcelain", "--ignore-submodules=none"),
            "review requires clean AMY checkout")
    require(set(deps) == {"amy"}, "unsupported dependency set")
    dep = deps["amy"]
    pin = dep["revision"]
    revision = git("rev-parse", "HEAD").decode().strip()
    require(re.fullmatch("[0-9a-f]{40}", pin) and
            git("rev-parse", "HEAD:amy").decode().strip() == pin and
            git("-C", "amy", "rev-parse", "HEAD").decode().strip() == pin, "AMY pin")
    require(dep["status"] in ("VERIFIED", "PENDING per-file and distribution review"),
            "unknown AMY status")
    require(all(dep.get(k, "").strip().upper() not in ("", "UNKNOWN")
                for k in ("license_indication", "upstream", "evidence")), "missing AMY provenance")
    tree = git("ls-tree", "-rz", "HEAD")
    child = git("-C", "amy", "ls-tree", "-rz", "HEAD")
    require(b"160000 commit " not in child, "unreviewed nested dependency")
    pending = {n: (root / n).read_bytes() for n, row in assets.items() if row["status"] != "VERIFIED"}
    names = {key: ("source.zip", "source.tar.gz") if key == "source" else (key + ".zip",)
             for key in scopes}
    if scope == "recursive":
        require(folder is None, "recursive covers tracked trees only")
    else:
        expected_names = {name for group in names.values() for name in group}
        require(folder is not None and folder.is_dir() and {p.name for p in folder.iterdir()} == expected_names,
                "missing or unexpected archives, expected " + ", ".join(sorted(expected_names)))
    expected = {}
    for entry in tree.decode().split("\0"):
        if entry:
            meta, name = entry.split("\t", 1)
            if meta.split()[1] == "blob":
                expected[name] = meta.split()[2]
    patterns = fingerprints(root) if scope in (None, "Windows", "R11") else {}
    print("Candidate", revision, "AMY", pin, dep["status"])
    errors = []
    if set(decisions) - set(scopes):
        errors.append("Unexpected decision scope")
    for target in scopes:
        try:
            hashes = {}
            if target == "recursive":
                hashes["tracked-trees"] = digest(tree + child)
            else:
                for name in names[target]:
                    path = folder / name
                    require(path.is_file() and not path.is_symlink() and path.stat().st_size <= 256 << 20,
                            "invalid archive " + name)
                    hashes[name] = digest(path.read_bytes())
                    if target == "source":
                        source_files(path, expected)
                    else:
                        check_zip(path, target, patterns, revision, pin, pending, root)
                    require(hashes[name] == digest(path.read_bytes()), "archive changed during review")
            print(target, "composition OK", hashes)
            if target in ("source", "recursive") and pending:
                errors.append(f"{target}: {len(pending)} unresolved inventory assets")
            if target == "recursive" and dep["status"] != "VERIFIED":
                errors.append("recursive: unresolved dependency amy")
            require(target in decisions, "missing human decision")
            review(target, hashes, decisions[target], revision, pin)
        except (ValueError, KeyError, OSError, TypeError, zipfile.BadZipFile, tarfile.TarError) as exc:
            errors.append(f"{target}: {exc}")
    return errors

# SPDX-License-Identifier: MIT
"""Offline only. Run with the workspace IDF Python. No device or deployment mode."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import esptool
from esptool.bin_image import LoadFirmwareImage

ROOT = Path(__file__).resolve().parents[1]
ESP = ROOT / "tulip/esp32s3"
BUILD = ESP / "build/native"
IDF = ROOT / ".idf/esp-idf-v5.4.1"
OUTPUT = ESP / "build/r11-packages"
sys.path.insert(0, str(IDF / "components/partition_table"))
from gen_esp32part import PartitionTable

# Reviewed inputs from #13. A different build requires review of this inventory.
REV = "eaf752ab86afb436dd82f39329aef0488fff8b3f"
SDK = "196665ba6b6b20062fb1e049d4a609f04a6671ca307c4af77dbca4cd7e4b5396"
ELF = "9701c5c4fa7d0b73b4525c1e700555fe22b69c61efb02590ffb0f504f5beee96"
APP = "modula.bin"
TABLE = "partition-table.bin"
LOADER = "bootloader.bin"
OTA = "ota_data_initial.bin"
FILES = {
    APP: (1176176, "3f22c91c4c1961b67e124a6271219506546afad8f84ce48687a2079c0be8208c"),
    LOADER: (18352, "c468a0baeb0de6610e3f13b8e888d7e365434c5f4935af2312b12e4861cb730f"),
    TABLE: (3072, "796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b"),
    OTA: (8192, "7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f"),
    "system.bin": (0x300000, "957214815672fee1afa214b489e7e3ae0de460dd610dedf3b83a5b34a68fd655"),
    "vfs.bin": (0x1230000, "62637ca4f0ef30fab8c4b930bcec7fb3abeba1d22ba4114adaeeb12d4f8a9644"),
}
BLANK = "blank-only"
UPGRADE = "tulip-app-only"
NOTICE = """Development candidate at your own risk. No installation authorized.
A failed update or restore can lose files or prevent boot. Verify independent
same-board backups, current user exports and ROM recovery before any future use.
Verify this inventory against trusted project sources. Hashes alone do not
authenticate a publisher. No original Tulip version is qualified.
"""
GUIDE = {
    BLANK: """Only for positively identified blank hardware. Boot failure proves nothing.
No fallback on first boot. Leave NVS to IDF, OTA1 and drums unused. If interrupted,
stay in ROM and reconcile verified ranges against the approved plan before retry.
""",
    UPGRADE: """Never replace the running original or shared data. Only a future approved
device preflight may resolve the inactive slot. Trial confirmation is pending.
Recover through a verified compatible original or independent ROM restore from
the same board. App rollback cannot restore shared files or NVS. Save newer data first.
""",
}


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def extent(start, size, limit):
    end = start + ((size + 4095) // 4096) * 4096
    check(start >= 0 and start % 4096 == 0 and size > 0 and end <= limit <= 1 << 25,
          "invalid sector extent")
    return [start, end]


def manifest(kind):
    # Generate the only permitted plans from the trusted CSV, never from package paths.
    table = PartitionTable.from_csv((ESP / "boards/N32R8/tulip-partitions-32MB.csv").read_text())
    table.verify()
    check(sha(table.to_binary()) == FILES[TABLE][1], "unexpected table or geometry")
    regions = {p.name: [p.offset, p.offset + p.size] for p in table}
    regions.update(bootloader=[0, 0x8000], table=[0x8000, 0x9000])
    slots = {s: regions[s] for s in ("ota_0", "ota_1")}
    check(kind in GUIDE, "unknown package")
    roles = ({TABLE: "table", OTA: "otadata", "system.bin": "system", "vfs.bin": "vfs",
              APP: "ota_0", LOADER: "bootloader"} if kind == BLANK else {APP: "inactive-only"})
    files = {}
    occupied = []
    for name, role in roles.items():
        size, digest = FILES[name]
        allowed = {role: regions[role]} if kind == BLANK else slots
        spans = {key: extent(bounds[0], size, bounds[1]) for key, bounds in allowed.items()}
        for start, end in spans.values():
            check(all(end <= a or start >= b for a, b in occupied), "overlap")
            occupied.append((start, end))
        files[name] = dict(role=role, bytes=size, sha256=digest, allowed=allowed,
                           sector_extents=spans)
    return dict(kind=kind, status="offline development only", deployment_authorized=False,
                original_allowlist=[], selection="unresolved" if kind == UPGRADE else "blank proof required",
                target="TULIP4_R11 ESP32-S3 rev 0.2, 32 MiB octal flash, 16 MiB octal PSRAM",
                security="unsecured lab profile only, ordinary ROM recovery required, see #13",
                version="0.0.0-dev", firmware_git=REV, tracked_dirty=False,
                workspace_dirty="untracked editor settings", profile="BACKGROUND_ONLY audio/validation/qualification off",
                sdkconfig_sha256=SDK, elf_sha256=ELF, table_sha256=FILES[TABLE][1],
                idf="v5.4.1 4c2820d377d1375e787bcef612f0c32c1427d183", gcc="esp-14.2.0_20241119",
                amy="a3bd14b6c6594ac01ee075e30e07c511bb89c471", esptool="4.14.0",
                dependencies="tulip/esp32s3/dependencies.lock at firmware_git",
                littlefs="77b60aedf5f99ae00c0d16aef042890681095d6d disk 2.0",
                host="Python 3.11.9, w64devkit GCC 15.2.0", slots=slots,
                units="bytes, half-open ranges, inactive alternatives mutually exclusive",
                files=files)


def metadata(kind):
    return {"manifest.json": (json.dumps(manifest(kind), indent=2) + "\n").encode(),
            "README.txt": (NOTICE + GUIDE[kind]).encode()}


def inspect_image(path):
    image = LoadFirmwareImage("esp32s3", str(path))
    check(image.chip_id == 9 and image.min_rev_full <= 2 <= image.max_rev_full,
          "chip or revision")
    check((image.flash_mode, image.flash_size_freq) == (3, 0x5f), "flash settings")
    check(image.checksum == image.calculate_checksum(), "image checksum")
    check(image.append_digest and image.stored_digest == image.calc_digest, "image digest")


def verify(folder, kind):
    meta = metadata(kind)
    names = set(FILES) if kind == BLANK else {APP}
    check(not folder.is_symlink() and {p.name for p in folder.iterdir()} == names | meta.keys(),
          "missing or unexpected file")
    for name in sorted(names | meta.keys()):
        path = folder / name
        check(path.is_file() and not path.is_symlink(), name)
        size = len(meta[name]) if name in meta else FILES[name][0]
        check(path.stat().st_size == size, "length " + name)
        data = path.read_bytes()
        if name in meta:
            # Exact canonical bytes reject duplicate keys, extra fields and redirected ranges.
            check(data == meta[name], "metadata " + name)
            continue
        if name in (LOADER, APP):
            inspect_image(path)
            if name == APP:
                check(data[176:208].hex() == ELF, "app descriptor ELF identity")
        elif name == TABLE:
            PartitionTable.from_binary(data).verify()
        elif name == OTA:
            check(data == b"\xff" * size, "initial OTA records")
        check(sha(data) == FILES[name][1], "unreviewed bytes " + name)


def fixture(work):
    gcc = ROOT / ".idf/host/w64devkit/bin/gcc.exe"
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ["PATH"])
    check(subprocess.check_output([gcc, "-dumpfullversion"], env=env).strip() == b"15.2.0", "host GCC")
    lfs = ESP / "third_party/littlefs"
    source = ROOT / "tools/test_esp32_storage"
    exe = work / "storage.exe"
    subprocess.run([gcc, "-std=c11", "-O0", "-Wall", "-Wextra", "-Werror",
                    "-DLFS2_MULTIVERSION", "-DLFS2_NO_MALLOC", "-DLFS2_NO_DEBUG",
                    f"-I{ESP}", f"-I{source}", f"-I{lfs}", source / "test_storage.c",
                    ESP / "native_storage.c", lfs / "lfs2.c", lfs / "lfs2_util.c", "-o", exe],
                   cwd=work, env=env, check=True)
    subprocess.run([exe], cwd=work, check=True)
    return exe


def prepare(root, exe):
    for name, digest in (("sdkconfig", SDK), ("modula.elf", ELF)):
        check(sha((BUILD / name).read_bytes()) == digest, name)
    cache = (BUILD / "CMakeCache.txt").read_text().splitlines()
    for setting in ("NATIVE:BOOL=ON", "NATIVE_AUDIO:BOOL=OFF", "NATIVE_VALIDATION:BOOL=OFF",
                    "NATIVE_QUALIFICATION:BOOL=OFF", "NATIVE_SCANOUT:STRING=BACKGROUND_ONLY"):
        check("MODULA_" + setting in cache, setting)
    for kind in GUIDE:
        folder = root / kind
        folder.mkdir(parents=True)
        shutil.copyfile(BUILD / APP, folder / APP)
        if kind == BLANK:
            for path in (BUILD / "bootloader" / LOADER, BUILD / "partition_table" / TABLE, BUILD / OTA):
                shutil.copyfile(path, folder / path.name)
            subprocess.run([exe, "--empty"], cwd=folder, check=True)
        for name, data in metadata(kind).items():
            (folder / name).write_bytes(data)
        verify(folder, kind)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["prepare", "verify", "test"])
    action = parser.parse_args().action
    check(esptool.__version__ == "4.14.0" and sys.version_info[:3] == (3, 11, 9), "IDF Python")
    with tempfile.TemporaryDirectory(dir=BUILD.parent) as temp:
        work = Path(temp)
        exe = fixture(work)
        root = work / "candidate"
        if action != "verify":
            prepare(root, exe)
        if action == "test":
            from test_r11_packages import exercise
            exercise(sys.modules[__name__], root, exe)
        else:
            if action == "prepare" and not OUTPUT.exists():
                root.rename(OUTPUT)
            root = OUTPUT
        check({p.name for p in root.iterdir()} == set(GUIDE), "unexpected package set")
        for kind in GUIDE:
            verify(root / kind, kind)
            print(kind, "manifest SHA-256", sha((root / kind / "manifest.json").read_bytes()))
        subprocess.run([exe, "--verify"], cwd=root / BLANK, check=True)
        print("PASS: R11 offline packages", action)


if __name__ == "__main__":
    main()

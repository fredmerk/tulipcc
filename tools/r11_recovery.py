# SPDX-License-Identifier: MIT
"""#34 lab rehearsal. Local files and disposable RAM only, never a serial port."""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zlib

import r11_packages as p
from r11_packages import check, sha
from test_r11_recovery import GT_ORIGINAL, GT_R1, ORIGINAL, pair

BUILD = p.BUILD.parent
PRIVATE = BUILD / "playable-private"
BACKUP = BUILD / "m1-012b3c1c/device-20261223-141134-463"
OUTPUT = BUILD / ("r11-writes-" + p.WRITES_REV[:12])
GRID = "2b486670e6cd451c6f7288bc93eee9de7d69286425fbed2e56c45cd4ebecc732"
SIZE = 1 << 25
PLAN = p.manifest(p.BLANK, writes=True)
SLOT, LIMIT = PLAN["slots"]["ota_1"]
CLEAN = "0fea802c0a26bbcffab68e3942ea1d670eaf2ecb1c073b97b56ef0cc670b34b2"


def reject(reason, fn, *args):
    try:
        fn(*args)
    except ValueError as exc:
        check(reason in str(exc), "unexpected refusal: " + str(exc))
        print("Rejected", reason)
        return
    raise AssertionError("accepted " + reason)


def target(log, reference):
    # Prior evidence only. A live trial must repeat the ROM checks on the unit.
    pattern = r"(?im)^MAC:\s*([0-9a-f:]{17})\s*$"
    ids = re.findall(pattern, log)
    check(len(ids) == 1 and re.fullmatch(r"(?:[\da-fA-F]{2}:){5}[\da-fA-F]{2}", ids[0])
          and ids == re.findall(pattern, reference), "board identity")
    for marker in ("ROM identity revision PSRAM and security OK", "flash 32MiB octal OK",
                   "ESP32-S3 (QFN56) (revision v0.2)", "Embedded PSRAM 16MB",
                   "Readback byte-identical %d %s" % p.WRITES_FILES[p.APP],
                   "Post-write MiB verified 32", "Stub confirmed, no reset."):
        check(marker in log, "target evidence " + marker)


def original_image(data):
    check(len(data) == SIZE and sha(data) == ORIGINAL, "Tulip original")
    check(sha(data[0x8000:0x8c00]) == p.FILES[p.TABLE][1], "partition table")
    for seq in (1, 2):
        offset = 0xd000 + (seq - 1) * 4096
        record = data[offset:offset + 32]
        check(struct.unpack("<I20xII", record) ==
              (seq, 2, zlib.crc32(record[:4], 0xffffffff)), "OTA VALID and CRC")
    check(data[0x5000:0x8000] == b"\xff" * 0x3000 and
          data[0xf000:0x10000] == b"\xff" * 4096, "reserved or PHY data")


def archives(work, exe):
    log = (PRIVATE / "issue33/resume/private.log").read_text()
    reference = (PRIVATE / "issue32/live/private.log").read_text()
    target(log, reference)
    reject("board identity", target, log, "")
    reject("target evidence", target, log.replace("v0.2", "v0.1"), reference)
    a, b = [BACKUP / f"flash-before-{letter}.bin" for letter in "ab"]
    data = pair(a, b)
    original_image(data)
    reject("two distinct", pair, a, a)
    reject("Tulip original", original_image, data[:-1])
    subprocess.run([exe, "--snapshot", a], check=True)
    rank = PRIVATE / "issue30-rank1"
    for name, digest in (("initial.bin", GT_ORIGINAL), ("cold.bin", GT_R1)):
        block = (rank / name).read_bytes()
        check(len(block) == 197 and sha(block) == digest, "GT911 archive")
    check((rank / "cold.bin").read_bytes() == (rank / "expected600.bin").read_bytes(),
          "rank 1 cold read")
    kit = BUILD / "rank1-kit"
    check(sha((kit / "witness.bin").read_bytes()) == GT_ORIGINAL, "GT911 witness")
    subprocess.run([sys.executable, "-B", kit / "second.py", "offline"], check=True)
    gcc = p.ROOT / ".idf/host/w64devkit/bin/gcc.exe"
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ["PATH"])
    probe = work / "gt.exe"
    subprocess.run([gcc, "-std=c11", kit / "offline.c", "-o", probe], env=env, check=True)
    subprocess.run([probe], cwd=kit, check=True)
    grid = BUILD / "rank1-diag" / p.APP
    check(sha(grid.read_bytes()) == GRID, "CAL09")
    p.inspect_image(grid)
    print("PASS: archived ROM evidence, Tulip originals, GT911 and CAL09")
    return data, grid.read_bytes()


def blank(media):
    check(len(media) == SIZE and media.count(255) == SIZE, "nonblank target")


def erase_for_trial(media):
    # Separate, explicit simulation of the destructive transition. No package
    # operation may call this implicitly. Reserved and PHY sectors stay intact.
    check(len(media) == SIZE and media[0x5000:0x8000] == b"\xff" * 0x3000 and
          media[0xf000:0x10000] == b"\xff" * 4096, "reserved or PHY data")
    for start, end in ((0, 0x5000), (0x8000, 0xf000), (0x10000, SIZE)):
        media[start:end] = b"\xff" * (end - start)
    blank(media)


def install(media, folder, interrupt=None):
    blank(media)
    p.verify(folder, p.BLANK, writes=True)
    for name, item in PLAN["files"].items():
        start, end = item["sector_extents"][item["role"]]
        payload = (folder / name).read_bytes()
        if name == interrupt:
            media[start:start + len(payload)//2] = payload[:len(payload)//2]
            raise ValueError("interrupted " + name)
        media[start:start + len(payload)] = payload
        check(media[start:end] == payload.ljust(end - start, b"\xff"), "sector readback")


def restore(media, original):
    # Reject an unrelated layout, a changed fallback or unexplained data.
    check(len(media) == SIZE and media[:SLOT] == original[:SLOT] and
          media[LIMIT:0xa30000] == original[LIMIT:0xa30000] and
          media[0x1c60000:] == original[0x1c60000:], "protected range")
    for start, end in ((0xa30000, 0x1c60000), (SLOT, LIMIT)):
        for pos in range(start, end, 4096):
            sector = slice(pos, pos + 4096)
            if media[sector] != original[sector]:
                media[sector] = original[sector]
    original_image(media)


def rehearse(original, grid, folder):
    # Synthetic #33 state, never read, export or retain the current user bank.
    media = bytearray(original)
    app = (folder / p.APP).read_bytes()
    _, end = p.extent(SLOT, len(app), LIMIT)
    media[SLOT:end] = app.ljust(end - SLOT, b"\xff")
    media[0xa30000] ^= 1
    _, grid_end = p.extent(SLOT, len(grid), LIMIT)
    check(grid_end <= end, "grid span")
    media[SLOT:grid_end] = grid.ljust(grid_end - SLOT, b"\xff")
    media[0x10000] ^= 1
    reject("protected range", restore, media, original)
    media[0x10000] ^= 1
    restore(media, original)
    reject("nonblank target", install, media, folder)
    media[SLOT:grid_end] = grid.ljust(grid_end - SLOT, b"\xff")
    media[0xf000] = 0
    reject("reserved or PHY", erase_for_trial, media)
    media[0xf000] = 255
    erase_for_trial(media)
    media[-1] = 0
    reject("nonblank target", install, media, folder)
    media[-1] = 255
    loader = folder / p.LOADER
    withheld = folder.parent / "withheld"
    loader.rename(withheld)
    try:
        reject("missing or unexpected file", install, media, folder)
        blank(media)
    finally:
        withheld.rename(loader)
    for name in (p.APP, p.LOADER):
        reject("interrupted", install, media, folder, name)
        reject("nonblank target", install, media, folder)
        erase_for_trial(media)
    install(media, folder)
    # Independently check all gaps, including NVS, OTA records, OTA1 and drums.
    expected = bytearray(b"\xff") * SIZE
    for name, offset in ((p.LOADER, 0), (p.TABLE, 0x8000), (p.APP, 0x10000),
                         ("system.bin", 0x730000), ("vfs.bin", 0xa30000)):
        payload = (folder / name).read_bytes()
        expected[offset:offset + len(payload)] = payload
    check(media == expected and sha(media) == CLEAN, "unexpected bytes outside clean install")
    print("PASS: simulated Tulip return, separate blank proof, recovery and full 32 MiB comparison")
    print("Before first boot SHA-256", CLEAN)


def verify_package(folder):
    p.verify(folder, p.BLANK, writes=True)
    print("PASS: blank-only manifest SHA-256", sha((folder / "manifest.json").read_bytes()))
    for name, item in PLAN["files"].items():
        start, end = item["sector_extents"][item["role"]]
        print(f"{name}: [{start:#x}, {end:#x})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-package", type=Path, metavar="FOLDER",
                        help="verify only the standalone Writes package without private inputs")
    args = parser.parse_args()
    check(p.esptool.__version__ == "4.14.0" and sys.version_info[:3] == (3, 11, 9), "IDF Python")
    if args.verify_package:
        verify_package(args.verify_package)
        return
    with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
        work = Path(tmp)
        exe = p.fixture(work)
        original, grid = archives(work, exe)
        root = work / "candidate"
        p.prepare(root, exe, writes=True)
        folder = root / p.BLANK
        subprocess.run([exe, "--verify"], cwd=folder, check=True)
        rehearse(original, grid, folder)
        if not OUTPUT.exists():
            root.rename(OUTPUT)
        check(not OUTPUT.is_symlink() and list(OUTPUT.iterdir()) == [OUTPUT / p.BLANK], "output layout")
        verify_package(OUTPUT / p.BLANK)


if __name__ == "__main__":
    main()

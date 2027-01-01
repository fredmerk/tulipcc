# SPDX-License-Identifier: MIT
"""Modula TULIP4_R11 kit verification and RAM-only clean installation preview."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import zlib

SECTOR = 4096
SIZE = 32 << 20
FF = b"\xff"
APP = "modula.bin"
LOADER = "bootloader.bin"
TABLE = "partition-table.bin"
OTA = "ota_data_initial.bin"
VFS = "vfs.bin"
SLOTS = ((0x10000, 0x3a0000), (0x3a0000, 0x730000))
# Approved R11 layout and order. The manifest cannot supply destinations.
REGIONS = {TABLE: (0x8000, 0x9000), OTA: (0xd000, 0xf000),
           "system.bin": (0x730000, 0xa30000), VFS: (0xa30000, 0x1c60000),
           APP: SLOTS[0], LOADER: (0, 0x8000)}
# Reviewed boot chain, complete partition table and exact empty LittleFS 2.0
# volumes. Changing any of these requires compatibility review, unlike the app.
FIXED = {
    LOADER: "7614b3278683f151a497e1df3dd329d77ba38af6f10b56d8853257e95bb777b4",
    TABLE: "796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b",
    "system.bin": "957214815672fee1afa214b489e7e3ae0de460dd610dedf3b83a5b34a68fd655",
    VFS: "62637ca4f0ef30fab8c4b930bcec7fb3abeba1d22ba4114adaeeb12d4f8a9644",
}
PROFILE = dict(format=1, product="Modula", target="TULIP4_R11", chip="esp32s3",
               profile="WRITES", flash_bytes=SIZE, psram_bytes=16 << 20)


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def unique(pairs):
    obj = dict(pairs)
    check(len(obj) == len(pairs), "duplicate manifest field")
    return obj


def regular(path, limit):
    # Reject links including Windows junctions and bound reads before parsing.
    info = path.lstat()
    check(not path.is_symlink() and (getattr(info, "st_file_attributes", 0) & 0x400) == 0,
          "redirected path: " + path.name)
    if limit is None:
        check(path.is_dir(), "expected kit directory")
        return
    check(path.is_file() and 0 < info.st_size <= limit, "invalid size: " + path.name)
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    check(len(data) == info.st_size, "file changed: " + path.name)
    return data


def image(data, name):
    # ESP-IDF v5 ESP32-S3 image, extended header and appended SHA-256.
    check(len(data) >= 80 and data[0] == 0xe9 and 1 <= data[1] <= 16 and
          data[2:4] == b"\x03\x5f" and data[12:14] == b"\x09\x00" and
          int.from_bytes(data[15:17], "little") <= 2 <= int.from_bytes(data[17:19], "little")
          and data[23] == 1, "incompatible ESP32-S3 header: " + name)
    at = 24
    checksum = 0xef
    for index in range(data[1]):
        check(at + 8 <= len(data)-32, "truncated segment header")
        length = struct.unpack_from("<I", data, at+4)[0]
        if index == 0 and name == APP:
            check(length >= 256, "missing app descriptor")
        at += 8
        check(length % 4 == 0 and at + length < len(data)-32, "invalid segment length")
        for byte in data[at:at+length]:
            checksum ^= byte
        at += length
    check((at | 15) == len(data)-33 and not any(data[at:-33]) and
          checksum == data[-33] and hashlib.sha256(data[:-32]).digest() == data[-32:],
          "ESP image checksum or digest: " + name)


def payloads(folder, manifest):
    files = manifest["files"]
    check(isinstance(files, dict) and set(files) == set(REGIONS), "wrong component list")
    images = {}
    spans = []
    for name, (start, limit) in REGIONS.items():
        item = files[name]
        check(isinstance(item, dict) and set(item) == {"offset", "bytes", "sha256"},
              "invalid record: " + name)
        size = item["bytes"]
        check(type(item["offset"]) is int and item["offset"] == start and
              type(size) is int and 0 < size <= limit-start, "offset or size: " + name)
        end = start + (size + SECTOR-1)//SECTOR * SECTOR
        check(start % SECTOR == 0 and end <= limit <= SIZE and
              all(end <= a or b <= start for a, b in spans), "overlap or alignment")
        spans.append((start, end))
        data = regular(folder / name, size)
        digest = sha(data)
        check(len(data) == size and digest == item["sha256"], "size or SHA-256: " + name)
        if name in FIXED:
            check(digest == FIXED[name], "unsupported boot chain or volume: " + name)
        if name == OTA:
            check(data == FF * (limit-start), "expected erased OTA records")
        if name in (APP, LOADER):
            image(data, name)
        if name == APP:
            check(all(end-start <= hi-lo for lo, hi in SLOTS), "application exceeds OTA slot")
            marker = b"WRITES\n" + manifest["firmware_git"][:12].encode() + b"\n1024 x 600"
            check(data[32:36] == b"\x32\x54\xcd\xab" and
                  data[176:208].hex() == manifest["elf_sha256"] and marker in data and
                  b"MODULA v" + manifest["version"].encode() + b"\0" in data, "firmware identity")
        images[name] = data.ljust(end-start, FF)
    return images


def verify(folder, expected=None):
    regular(folder, None)
    check({f.name for f in folder.iterdir()} == set(REGIONS) | {"manifest.json"},
          "missing or unexpected file in kit")
    raw = regular(folder / "manifest.json", 16384)
    digest = sha(raw)
    if expected is not None:
        check(digest == expected.lower(), "external manifest SHA-256 mismatch")
    m = json.loads(raw.decode("utf-8"), object_pairs_hook=unique)
    check(isinstance(m, dict) and set(m) == set(PROFILE) |
          {"firmware_git", "version", "elf_sha256", "files"}, "manifest fields")
    for key, value in PROFILE.items():
        check(type(m[key]) is type(value) and m[key] == value, "unsupported " + key)
    for key, pattern in (("firmware_git", "[0-9a-f]{40}"), ("elf_sha256", "[0-9a-f]{64}"),
                         ("version", r"[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9.-]+)?")):
        check(isinstance(m[key], str) and re.fullmatch(pattern, m[key]), "invalid " + key)
    images = payloads(folder, m)
    print("Verified Modula", m["version"], "TULIP4_R11 WRITES", m["firmware_git"])
    print("Manifest SHA-256", digest, "(external match)" if expected else "(origin unchecked)")
    return images


REQUIRED = dict(chip=PROFILE["chip"], revision="0.2", octal_flash=SIZE,
                octal_psram=PROFILE["psram_bytes"], rom_download=True,
                secure_boot=False, encrypted=False, security_flags=0,
                flash_crypt_count=0, gt911="rank1-1024x600")


def target(ports, port, model, facts, identity):
    """Check supplied observations only. No port enumeration or device API."""
    check(port and ports.count(port) == 1, "missing or ambiguous port")
    check(model == PROFILE["target"] and facts.get("model") == model, "confirm TULIP4_R11")
    check(identity and facts.get("identity") == identity, "device changed")
    for key, value in REQUIRED.items():
        check(type(facts.get(key)) is type(value) and facts[key] == value, "unsupported " + key)


def layout(images):
    result = bytearray(FF * SIZE)
    for name, data in images.items():
        start = REGIONS[name][0]
        result[start:start+len(data)] = data
    return result


def differences(before, after):
    """Coalesce adjacent changed sectors within a single partition and action."""
    check(len(before) == len(after) == SIZE, "flash capacity")
    empty = FF * SECTOR
    for name, (start, limit) in REGIONS.items():
        action = None
        for pos in range(start, limit+SECTOR, SECTOR):
            next_action = None
            if pos < limit:
                new = after[pos:pos+SECTOR]
                if before[pos:pos+SECTOR] != new:
                    next_action = "erase" if new == empty else "write"
            if action != next_action:
                if action:
                    yield name, action, first, pos
                action, first = next_action, pos


def active_record():
    # Only the observed OTA0 VALID sequence 1, second record erased.
    seq = struct.pack("<I", 1)
    return seq + FF * 20 + struct.pack("<II", 2, zlib.crc32(seq, 0xffffffff))


def apply_range(media, start, end, data):
    media[start:end] = FF * (end-start)
    if data.count(255) != len(data):
        media[start:end] = data


def simulate(images, media, confirmed, *, observe, port, model):
    check(confirmed, "explicit data loss confirmation required")
    check(type(media) is bytearray and len(media) == SIZE, "simulation requires 32 MiB RAM")
    ports, facts = observe()
    identity = facts.get("identity")
    target(ports, port, model, facts, identity)
    wanted = layout(images)
    lo, hi = REGIONS[VFS]
    if media.count(255) != SIZE:
        # Exact matching OTA0 deployment, only the disposable user volume may vary.
        a = REGIONS[OTA][0]
        record = active_record()
        check(media[:a] == wanted[:a] and media[a:a+len(record)] == record and
              media[a+len(record):lo] == wanted[a+len(record):lo] and media[hi:] == wanted[hi:],
              "unknown initial state")
    print("RAM ONLY. Clean install discards presets and preferences. No fallback.")
    ops = list(differences(media, wanted))
    for name, action, a, b in ops:
        print(name, action, f"[{a:#x},{b:#x})", (b-a)//SECTOR, "sectors affected,",
              b-a if action == "write" else 0, "bytes to program")
        ports, facts = observe()
        target(ports, port, model, facts, identity)
        apply_range(media, a, b, wanted[a:b])
        check(media[a:b] == wanted[a:b], "readback failed, do not boot")
    check(media == wanted, "final media mismatch")
    print("Preserved: all unlisted sectors including OTA1, NVS, PHY and drums.")
    print("No hardware access.")
    return ops


def main():
    cli = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    cli.add_argument("mode", nargs="?", default="verify", choices=["verify", "install", "update", "recover"])
    cli.add_argument("--kit", type=Path, default=Path(__file__).resolve().parent / "kit")
    cli.add_argument("--manifest-sha256", help="SHA-256 obtained independently of the kit")
    cli.add_argument("--preview", choices=["blank", "compatible"])
    cli.add_argument("--erase-user-data", action="store_true", help="acknowledge simulated data loss")
    cli.add_argument("--port", help="reserved, hardware disabled")
    args = cli.parse_args()
    if args.port is not None or args.mode in ("update", "recover"):
        cli.error("hardware, update and recovery are unavailable")
    if args.mode == "install" and not (args.preview and args.erase_user_data):
        cli.error("RAM only: specify --preview and --erase-user-data")
    if args.mode == "verify" and (args.preview or args.erase_user_data):
        cli.error("verify takes no installation options")
    images = verify(args.kit, args.manifest_sha256)
    if args.mode == "install":
        if args.preview == "blank":
            media = bytearray(FF * SIZE)
        else:
            media = layout(images)
            pos = REGIONS[OTA][0]
            media[pos:pos+32] = active_record()
            media[REGIONS[VFS][0] + 2*SECTOR] = 0
        print("Synthetic target and media:", args.preview)
        facts = dict(REQUIRED, model=PROFILE["target"], identity="simulation")
        simulate(images, media, args.erase_user_data, observe=lambda: (["RAM"], facts),
                 port="RAM", model=PROFILE["target"])


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RecursionError) as exc:
        sys.exit(f"STOP: {exc}")

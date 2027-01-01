# SPDX-License-Identifier: MIT
"""Modula TULIP4_R11 kit checks, manual ROM inspection and explicit programming."""
import argparse
import contextlib
import hashlib
import io
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
import traceback
import zlib
from types import MappingProxyType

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
    return MappingProxyType(images)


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


def active_record(sequence=1):
    # Canonical IDF VALID record for fixtures and exact precondition checks.
    seq = struct.pack("<I", sequence)
    return seq + FF * 20 + struct.pack("<II", 2, zlib.crc32(seq, 0xffffffff))


def apply_range(media, start, end, data):
    media[start:end] = FF * (end-start)
    if data.count(255) != len(data):
        media[start:end] = data


# Output of IDF 5.4.1 esp_rewrite_ota_data(OTA_1), only for seq 1 VALID
# and an erased second sector. See test_r11_ota.py for the SDK cross-check.
TRIAL_SOURCE = "7778d20f35415c672863b8f28c98e7d847858f63a0fcfd3ea64738f3d991040b"
TRIAL_TARGET = "25429e7db2c3422c118300ee4ed3188e2241128bf6bc1b48248e926bf74b13e7"
TRIAL = (bytes.fromhex("02000000") + FF*20 + bytes.fromhex("00000000 7437f655")).ljust(SECTOR, FF)


def verify_bytes(read, start, data):
    for offset in range(0, len(data), 0x40000):
        part = data[offset:offset+0x40000]
        check(read(start+offset, len(part)) == part, "readback failed, do not boot")


def prepare_execution(mode, images, *, observe, port, model, read, matches, fingerprint,
                      program, **conditions):
    """Freeze one checked plan. Writers receive only the approved transfers."""
    ports, facts = observe()
    identity = facts.get("identity")
    target(ports, port, model, facts, identity)
    snapshot = fingerprint()
    regions, ops = plan(mode, images, read, matches, **conditions)
    trial = conditions.get("trial", False)
    if trial:
        verify_bytes(read, SLOTS[0][0], conditions["previous"][APP])
    transfers = []
    for name, action, a, b in ops:
        bounds = REGIONS.get(name)
        if mode != "install":
            check(name in ("ota_0", "ota_1"), "application only")
            bounds = SLOTS[int(name[-1])]
        check(bounds and bounds[0] <= a < b <= bounds[1] and a % SECTOR == b % SECTOR == 0,
              "invalid destination")
        check(all(b <= x or y <= a for x, y, _ in transfers), "overlapping destinations")
        payload = next((data[a-start:b-start] for n, start, data in regions
                        if n == name and start <= a < b <= start+len(data)), None)
        check(payload is not None and len(payload) == b-a and
              action == ("erase" if payload.count(255) == len(payload) else "write"), "invalid operation")
        transfers.append((a, b, payload))
    describe(mode, ops, trial)
    consumed = False

    def execute(*, requested=False, erase_user_data=False):
        nonlocal consumed
        check(requested is True, "explicit execution required")
        check(erase_user_data is (mode == "install"), "wrong data loss confirmation")
        check(not consumed, "stale plan")
        consumed = True
        ports, facts = observe()
        target(ports, port, model, facts, identity)
        check(fingerprint() == snapshot, "stale plan")
        for a, b, payload in transfers:
            ports, facts = observe()
            target(ports, port, model, facts, identity)
            program(a, b, payload)
            verify_bytes(read, a, payload)
        for _, start, data in regions:
            check(matches(start, data), "final region mismatch")
        if mode == "install":
            check(matches(0, layout(images)), "final media mismatch")
        if trial:
            # Recheck the complete staged image (including skipped sectors),
            # old image and boot chain immediately before the commit point.
            for start, data in ((SLOTS[1][0], images[APP]), (SLOTS[0][0], conditions["previous"][APP]),
                                (0, images[LOADER]), (REGIONS[TABLE][0], images[TABLE])):
                verify_bytes(read, start, data)
            base = REGIONS[OTA][0]
            old = active_record().ljust(SECTOR, FF)
            verify_bytes(read, base, old + FF*SECTOR)
            ports, facts = observe()
            target(ports, port, model, facts, identity)
            program(base+SECTOR, base+2*SECTOR, TRIAL)
            verify_bytes(read, base, old + TRIAL)
            return ops + ((OTA, "write", base+SECTOR, base+2*SECTOR),)
        return ops

    return execute


def prepare_ram(mode, images, media, **options):
    check(type(media) is bytearray and len(media) == SIZE, "simulation requires 32 MiB RAM")
    return prepare_execution(mode, images, read=lambda a, n: media[a:a+n],
                             matches=lambda a, data: media[a:a+len(data)] == data,
                             fingerprint=lambda: sha(media),
                             program=lambda a, b, data: apply_range(media, a, b, data), **options)


def simulate(images, media, confirmed, *, observe, port, model):
    check(confirmed, "explicit data loss confirmation required")
    execute = prepare_ram("install", images, media, observe=observe, port=port, model=model)
    ops = execute(requested=True, erase_user_data=True)
    print("No hardware access.")
    return ops


def ota_records(raw):
    check(len(raw) == 8192, "short OTA read")
    records = []
    for offset in (0, SECTOR):
        sector = raw[offset:offset+SECTOR]
        if sector == FF * SECTOR:
            records.append(None)
            continue
        check(sector[4:24] == FF * 20 and sector[32:] == FF * (SECTOR-32),
              "unrecognized OTA record layout")
        seq, state, crc = struct.unpack_from("<I20xII", sector)
        check(0 < seq < 0xffffffff and crc == zlib.crc32(sector[:4], 0xffffffff),
              "invalid OTA sequence or CRC")
        check(state == 2, "OTA trial, failed boot or unknown state: manual recovery required")
        records.append((seq, (seq-1) % 2))
    valid = [r for r in records if r]
    check(len(valid) == len({r[1] for r in valid}), "ambiguous OTA records")
    return records, max(valid)[1] if valid else None


def sync_writer(stub, uart, identity):
    # no_reset_no_sync skips connection. main() still calls run_stub(), which
    # needs fresh stub sync replies to reuse the resident code without upload.
    check(stub.IS_STUB and stub._port is uart and uart.is_open and
          not uart.dtr and not uart.rts, "lost programming link")
    stub.sync()
    check(stub.sync_stub_detected and bytes(stub.read_mac()) == identity,
          "lost programming stub or target")


@contextlib.contextmanager
def transfer_file(data):
    # IDF Python 3.11 on Windows. Early errors in esptool.main (before its
    # operation finally) can retain the open input through traceback frames.
    stream = tempfile.NamedTemporaryFile(suffix=".bin", delete=False)
    path = Path(stream.name)
    try:
        with stream:
            stream.write(data)
        yield path
    except BaseException as primary:
        try:
            # 4.14.0 opens addr_filename in argparse. Close only this input
            # if startup failed before esptool reached its own close loop.
            for frame, _ in traceback.walk_tb(primary.__traceback__):
                if frame.f_globals.get("__name__") == "esptool" and frame.f_code.co_name == "main":
                    args = frame.f_locals.get("args")
                    for _, handle in getattr(args, "addr_filename", ()):
                        if handle.name == str(path) and not handle.closed:
                            handle.close()
            path.unlink(missing_ok=True)
        except Exception as cleanup:
            primary.add_note(f"Temporary transfer file cleanup failed: {cleanup}")
            print(f"Transfer cleanup failed: {cleanup}", file=sys.stderr)
        raise
    else:
        path.unlink(missing_ok=True)


def transfer(stub, start, data):
    import esptool
    with transfer_file(data) as path:
        out = io.StringIO()
        # run_stub returns a new wrapper on the same UART. Instance limits
        # alone do not constrain that wrapper's image-level retries.
        cls = stub.STUB_CLASS
        previous = vars(cls).get("WRITE_FLASH_ATTEMPTS")
        attempts = esptool.loader.WRITE_BLOCK_ATTEMPTS
        cls.WRITE_FLASH_ATTEMPTS = esptool.loader.WRITE_BLOCK_ATTEMPTS = 1
        try:
            with contextlib.redirect_stdout(out):
                esptool.main(["--chip", "esp32s3", "--port", stub._port.port, "--baud", "115200",
                              "--before", "no_reset_no_sync", "--after", "no_reset_stub",
                              "write_flash", "--flash_mode", "keep", "--flash_freq", "keep",
                              "--flash_size", "keep", "--compress", "--no-progress",
                              hex(start), str(path)], esp=stub)
        finally:
            esptool.loader.WRITE_BLOCK_ATTEMPTS = attempts
            if previous is None:
                del cls.WRITE_FLASH_ATTEMPTS
            else:
                cls.WRITE_FLASH_ATTEMPTS = previous
        check("Hash of data verified." in out.getvalue() and
              "Staying in flasher stub." in out.getvalue(), "transfer incomplete")


def read_only(port, model, rank1, ready, ram, visit, expected_id=None):
    return _session(port, model, rank1, ready, ram, visit, expected_id, None)


def _session(port, model, rank1, ready, ram, visit, expected_id, write_request):
    """One manual ROM session. Never connect with automatic reset or expose the loader."""
    check(sys.platform == "win32", "ROM inspection qualified on Windows only")
    check(ready and model == PROFILE["target"] and rank1, "confirm ROM, R11 and rank 1 touch")
    import esptool
    import serial
    from serial.tools.list_ports import comports
    from esptool.targets.esp32s3 import ESP32S3ROM
    check(esptool.__version__ == "4.14.0", "inspection requires esptool 4.14.0")
    check(not any(esptool.loader.cfg.get(k) for k in
                  ("custom_reset_sequence", "custom_reset_sequence_after", "custom_hard_reset_sequence")),
          "custom reset")
    ports = [d.device for d in comports()]
    check(port and ports.count(port) == 1, "missing or ambiguous port")
    uart = serial.Serial(None, 115200, timeout=1, exclusive=True)
    uart.port = port
    uart.dtr = uart.rts = False
    uart.open()
    try:
        check(not uart.dtr and not uart.rts, "unexpected serial control lines")
        rom = ESP32S3ROM(uart, 115200)
        rom.flush_input()
        rom.sync()
        check(not rom.sync_stub_detected, "expected fresh manual ROM entry")
        info = rom.get_security_info(cache=False)
        check(not rom.secure_download_mode and info["chip_id"] == 9 and info["flags"] == info["flash_crypt_cnt"] == 0 and
              not rom.get_secure_boot_enabled() and not rom.get_flash_encryption_enabled() and
              ((rom.read_reg(rom.EFUSE_RD_REPEAT_DATA3_REG) >> 14) & 65535) == 0,
              "unsupported chip or security profile")
        identity = bytes(rom.read_mac())
        check(len(identity) == 6 and identity not in (bytes(6), FF*6) and
              (expected_id is None or identity == expected_id), "unexpected device")
        check(rom.get_chip_description() == "ESP32-S3 (QFN56) (revision v0.2)" and
              rom.get_psram_cap() == 3 and rom.get_crystal_freq() == 40 and
              rom.flash_type() == 1 and rom._get_efuse_flash_voltage() == "3.3V",
              "unsupported revision, flash type or PSRAM")
        print("ROM ESP32-S3 rev 0.2, PSRAM 16 MiB, octal flash, security checks passed.")
        print("R11 and GT911 rank 1 are operator inputs, not measured.")
        if not ram:
            return
        stub = rom.run_stub()
        check(stub.IS_STUB and stub.flash_id() == 0x3980c2 and
              esptool.cmds.DETECTED_FLASH_SIZES[0x39] == "32MB", "unsupported flash")
        print("32 MiB flash confirmed")
        def stable():
            check(bytes(stub.read_mac()) == identity and not uart.dtr and not uart.rts,
                  "device changed")
            return identity

        def read(pos, count):
            check(0 <= pos < pos+count <= SIZE and count <= 0x40000, "read bounds")
            data = stub.read_flash(pos, count)
            check(len(data) == count, "short flash read")
            return data

        def matches(pos, data):
            check(0 <= pos < pos+len(data) <= SIZE, "comparison bounds")
            for i in range(0, len(data), 0x100000):
                chunk = data[i:i+0x100000]
                if stub.flash_md5sum(pos+i, len(chunk)) != hashlib.md5(chunk).hexdigest():
                    return False
            return True

        stable()
        if write_request is None:
            visit(read, matches, stable)
        else:
            check(expected_id == identity, "explicit device identity required")
            stub.flash_set_parameters(SIZE)

            def observe():
                return [d.device for d in comports()], dict(REQUIRED, model=model, identity=stable())

            def fingerprint():
                return tuple(stub.flash_md5sum(a, 0x100000) for a in range(0, SIZE, 0x100000))

            def program(a, b, data):
                check(0 <= a < b <= SIZE and a % SECTOR == b % SECTOR == 0 and
                      len(data) == b-a, "invalid programming range")
                sync_writer(stub, uart, identity)
                stub.WRITE_FLASH_ATTEMPTS = 1
                if data.count(255) == len(data):
                    stub.erase_region(a, len(data))
                else:
                    transfer(stub, a, data)

            mode, images, conditions, erase = write_request
            if mode == "recover":
                # Never write a selected slot in a live repair. Missing active
                # applications require supervised reconciliation in ROM.
                _, selected = ota_records(read(REGIONS[OTA][0], 8192))
                check(selected == conditions["running"] and selected in (0, 1) and
                      matches(SLOTS[selected][0], conditions["previous"][APP]), "no verified fallback")
            execute = prepare_execution(mode, images, observe=observe, port=port, model=model,
                                        read=read, matches=matches, fingerprint=fingerprint,
                                        program=program, **conditions)
            execute(requested=True, erase_user_data=erase)
            print("Verified. No reset requested.")
        stable()
    finally:
        primary = sys.exc_info()[1]
        try:
            uart.close()
        except OSError as cleanup:
            if primary is None:
                raise
            primary.add_note(f"Serial close failed: {cleanup}")
            print(f"Serial close failed: {cleanup}", file=sys.stderr)


def inspect_device(read, matches, images):
    records, selected = ota_records(read(REGIONS[OTA][0], 8192))
    print("OTA records", [f"VALID seq={v[0]} slot={v[1]} CRC OK" if v else "empty" for v in records])
    print("Configured OTA slot", selected, "(not proof of running slot)")
    for name in (TABLE, LOADER):
        a, _ = REGIONS[name]
        check(read(a, len(images[name])) == images[name], "incompatible " + name)
        print(name, "match")
    for index, (a, b) in enumerate(SLOTS):
        header = read(a, 256)
        if header == FF * 256:
            state = "blank" if matches(a, FF * (b-a)) else "partial"
        elif header == images[APP][:256] and matches(a, images[APP]):
            state = "candidate matches including sector padding"
        else:
            state = "unverified image"
        print("OTA", index, state)


def changed_ranges(matches, start, data):
    # Equal ranges need only one comparison. Split differences down to sectors.
    check(data and len(data) % SECTOR == 0, "invalid sector span")
    if len(data) > 0x100000:
        for i in range(0, len(data), 0x100000):
            yield from changed_ranges(matches, start+i, data[i:i+0x100000])
        return
    if matches(start, data):
        return
    if len(data) == SECTOR:
        yield start, data
        return
    mid = len(data)//(2*SECTOR)*SECTOR
    yield from changed_ranges(matches, start, data[:mid])
    yield from changed_ranges(matches, start+mid, data[mid:])


def operations(matches, regions):
    ops = []
    for name, start, data in regions:
        for pos, sector in changed_ranges(matches, start, data):
            action = "erase" if sector == FF * SECTOR else "write"
            if ops and ops[-1][:2] == (name, action) and ops[-1][3] == pos:
                ops[-1] = (*ops[-1][:3], pos+SECTOR)
            else:
                ops.append((name, action, pos, pos+SECTOR))
    return tuple(ops)


def describe(mode, ops, trial=False):
    print(mode, "plan" if ops or trial else "no operation (0 sectors, 0 bytes)")
    for name, action, a, b in ops:
        count = (b-a)//SECTOR
        print(name, action, f"[{a:#x},{b:#x})", count, "sectors to erase,",
              count if action == "write" else 0, "programmed,",
              b-a if action == "write" else 0, "bytes to program")
    if mode == "install":
        print("Clean install would discard user sounds and preferences. No fallback.")
    elif trial:
        print("After full verification only: NEW [0xe000,0xf000) 1 sector, 4096 bytes. Preserve OTA0 and storage.")
    else:
        print("Storage, settings and OTA records preserved. No selection or automatic rollback.")
    print("All unlisted sectors preserved.")


def plan(mode, images, read, matches, *, previous=None, backup=False, compatible=False,
         running=None, repair=False, trial=False):
    """Read-only planning. Same comparisons for memory and ROM, no file or port access."""
    check(mode in ("install", "update", "recover"), "unknown operation")
    check(isinstance(images, MappingProxyType) and
          (previous is None or isinstance(previous, MappingProxyType)), "use verified images")
    check(not trial or (mode == "update" and running == 0), "trial requires OTA0 update")
    table = read(REGIONS[TABLE][0], SECTOR)
    if table == FF * SECTOR:
        check(mode == "install" and matches(0, FF * SIZE), "unknown initial state or nonblank media")
        regions = [(n, REGIONS[n][0], images[n]) for n in REGIONS]
        return regions, operations(lambda _, data: data.count(255) == len(data), regions)
    check(table == images[TABLE] and matches(0, images[LOADER]), "unknown initial state: boot chain")
    records, slot = ota_records(read(REGIONS[OTA][0], 8192))
    check(slot is not None, "unknown initial state: no confirmed OTA slot")
    a, b = SLOTS[slot]
    other = 1-slot
    c, d = SLOTS[other]
    candidate = images[APP]
    same = matches(a, candidate)
    if trial:
        check(not same and records == [(1, 0), None], "trial requires original VALID OTA0 only")
        check(read(REGIONS[OTA][0], 8192) == active_record().ljust(8192, FF), "unexpected OTA data")
    if mode != "install" and same:
        print("Selected OTA", slot, "already contains candidate. Check startup separately.")
        return [], ()
    if mode == "install":
        check(same and slot == 0 and records == [(1, 0), None], "unknown initial state: expected OTA0")
        wanted = layout(images)
        for lo, hi in ((0, REGIONS[OTA][0]), (0xf000, REGIONS[VFS][0]), (REGIONS[VFS][1], SIZE)):
            check(matches(lo, wanted[lo:hi]), "unknown initial state outside user volume")
        regions = [(n, REGIONS[n][0], images[n]) for n in (OTA, VFS)]
    else:
        check(backup is True and compatible is True, "verified backup and storage/preset compatibility required")
        check(len(candidate) <= d-c, "slot overflow")
        if mode == "update":
            check(previous and matches(a, previous[APP]) and type(running) is int and running == slot, "unverified running image")
            check(sum(v is not None for v in records) == 1, "preserve existing fallback")
            check(matches(c, FF * (d-c)) or matches(c, candidate.ljust(d-c, FF)), "inactive slot occupied: inspect recovery")
            regions = [(f"ota_{other}", c, candidate)]
        else:
            check(repair is True, "require separate authorization for application repair")
            if previous and matches(a, previous[APP]) and type(running) is int and running == slot:
                check(sum(v is not None for v in records) == 1, "preserve existing fallback")
                # Interrupted staging: only erased or exact candidate sectors.
                for pos in range(0, len(candidate), SECTOR):
                    data = read(c+pos, SECTOR)
                    check(data in (FF*SECTOR, candidate[pos:pos+SECTOR]), "unrecognized partial transfer")
                tail = d-c-len(candidate)
                check(not tail or matches(c+len(candidate), FF*tail), "unexpected inactive tail")
                regions = [(f"ota_{other}", c, candidate)]
            else:
                check(matches(a, FF*(b-a)), "preserve unknown or corrupt image for manual review")
                check(matches(c, FF*(d-c)) or (previous and matches(c, previous[APP])),
                      "unknown fallback")
                regions = [(f"ota_{slot}", a, candidate)]
    return regions, operations(matches, regions)


def diagnostic(mode, images, read, matches, stable, **conditions):
    stable()
    if mode == "inspect":
        inspect_device(read, matches, images)
        stable()
    else:
        _, ops = plan(mode, images, read, matches, **conditions)
        stable()
        describe(mode, ops, conditions.get("trial", False))


def main():
    cli = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    cli.add_argument("mode", nargs="?", default="verify",
                     choices=["verify", "inspect", "install", "update", "recover"])
    cli.add_argument("--kit", type=Path, default=Path(__file__).resolve().parent / "kit")
    cli.add_argument("--manifest-sha256", help="SHA-256 obtained independently of the kit")
    cli.add_argument("--preview", choices=["blank", "compatible", "ota0", "ota1"], help="RAM example only")
    cli.add_argument("--previous-kit", type=Path, help="verified source kit for update or recovery")
    cli.add_argument("--running", type=int, choices=[0, 1], help="independently confirmed running slot")
    cli.add_argument("--backup-verified", action="store_true", help="current same-board backup verified")
    cli.add_argument("--storage-compatible", action="store_true", help="volumes and rollback data reviewed")
    cli.add_argument("--repair-app", action="store_true", help="authorize app-only repair")
    cli.add_argument("--erase-user-data", action="store_true", help="acknowledge clean install data loss")
    cli.add_argument("--port", help="explicit local serial port for manual ROM inspection")
    cli.add_argument("--model", choices=["TULIP4_R11"])
    cli.add_argument("--rank1", action="store_true", help="confirm known GT911 rank 1")
    cli.add_argument("--rom-ready", action="store_true", help="confirm manual ROM entry")
    cli.add_argument("--ram-reader", action="store_true", help="authorize temporary esptool stub")
    cli.add_argument("--dry-run", action="store_true", help="physical comparisons only")
    cli.add_argument("--execute", action="store_true", help="program the checked plan once")
    cli.add_argument("--device-id", help="expected board MAC, twelve hex digits")
    cli.add_argument("--previous-sha256", help="independent source manifest SHA-256")
    cli.add_argument("--select-trial", action="store_true", help="first OTA0 to OTA1 transition only")
    args = cli.parse_args()
    if args.select_trial and args.mode != "update":
        cli.error("trial requires update")
    if args.execute:
        if args.select_trial and (args.previous_sha256 != TRIAL_SOURCE or
                                  args.manifest_sha256 != TRIAL_TARGET):
            cli.error("unreviewed trial pair")
        if (args.mode not in ("install", "update", "recover") or args.preview or args.dry_run or
                not args.ram_reader or not args.manifest_sha256 or
                not re.fullmatch("[0-9a-fA-F]{12}", args.device_id or "") or
                args.erase_user_data != (args.mode == "install")):
            cli.error("explicit programming requires target, kit digest and matching data loss consent")
        if args.mode != "install" and not (args.previous_kit and args.previous_sha256 and
                args.backup_verified and args.storage_compatible and args.running in (0, 1) and
                (args.mode != "recover" or args.repair_app)):
            cli.error("require verified source, running slot, backup, compatibility and repair consent")
    elif args.device_id or args.previous_sha256:
        cli.error("device and source pins require --execute")
    physical = args.port is not None or args.model or args.rank1 or args.rom_ready or args.ram_reader
    migration = args.previous_kit or args.running is not None or args.backup_verified or args.storage_compatible
    if (migration and args.mode not in ("update", "recover")) or (args.repair_app and args.mode != "recover"):
        cli.error("unexpected update or recovery options")
    if args.mode == "verify":
        if physical or args.preview or args.erase_user_data or args.dry_run:
            cli.error("verify takes no installation options")
    elif args.preview:
        if physical or args.dry_run:
            cli.error("RAM examples cannot take hardware options")
        if args.mode == "install":
            if args.preview not in ("blank", "compatible") or not args.erase_user_data:
                cli.error("RAM install example requires --erase-user-data and blank or compatible")
        elif (args.mode not in ("update", "recover") or args.preview not in ("ota0", "ota1")
              or not args.previous_kit or args.erase_user_data or args.running is not None):
            cli.error("RAM staging requires ota0 or ota1, --previous-kit and no erase")
    else:
        if not (args.port and args.model and args.rom_ready and args.rank1) or (args.erase_user_data and not args.execute):
            cli.error("ROM: require --port, --model, --rank1 and --rom-ready")
        if args.dry_run and not args.ram_reader:
            cli.error("flash comparisons need --ram-reader")
        if args.mode != "inspect" and not (args.dry_run or args.execute):
            cli.error("choose --dry-run with --ram-reader or explicit programming")
    images = verify(args.kit, args.manifest_sha256)
    previous = verify(args.previous_kit, args.previous_sha256) if args.previous_kit else None
    conditions = dict(previous=previous, running=args.running, backup=args.backup_verified,
                      compatible=args.storage_compatible, repair=args.repair_app, trial=args.select_trial)
    if physical:
        def visit(*access):
            diagnostic(args.mode, images, *access, **conditions)
            if args.mode == "inspect" and args.dry_run:
                for op in ("update", "recover", "install"):
                    diagnostic(op, images, *access, **conditions)

        try:
            if args.execute:
                _session(args.port, args.model, args.rank1, args.rom_ready, True, None,
                         bytes.fromhex(args.device_id), (args.mode, images, conditions, args.erase_user_data))
            else:
                read_only(args.port, args.model, args.rank1, args.rom_ready, args.ram_reader, visit)
        except (ImportError, OSError, ValueError):
            raise
        except Exception as exc:
            raise ValueError("ROM operation stopped, inspect before boot: " + type(exc).__name__) from exc
    elif args.preview:
        facts = dict(REQUIRED, model=PROFILE["target"], identity="simulation")
        print("Synthetic target and media:", args.preview)
        if args.preview in ("ota0", "ota1"):
            slot = int(args.preview[-1])
            media = layout(previous)
            if slot:
                a, b = SLOTS[0]
                c, d = SLOTS[1]
                media[c:d] = media[a:b]
                media[a:b] = FF*(b-a)
            pos = REGIONS[OTA][0] + slot*SECTOR
            media[pos:pos+32] = active_record(slot+1)
            conditions.update(running=slot, backup=True, compatible=True)
            print("RAM fixture assumes compatible data and a verified backup.")
            execute = prepare_ram(args.mode, images, media, observe=lambda: (["RAM"], facts),
                                  port="RAM", model=PROFILE["target"], **conditions)
            execute(requested=True)
            print("RAM verified. Trial simulated. No hardware access." if args.select_trial else
                  "RAM verified. No OTA switch. No hardware access.")
            return
        if args.preview == "blank":
            media = bytearray(FF * SIZE)
        else:
            media = layout(images)
            pos = REGIONS[OTA][0]
            media[pos:pos+32] = active_record()
            media[REGIONS[VFS][0] + 2*SECTOR] = 0
        simulate(images, media, args.erase_user_data, observe=lambda: (["RAM"], facts),
                 port="RAM", model=PROFILE["target"])


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, ImportError, RecursionError) as exc:
        sys.exit(f"STOP: {exc}")

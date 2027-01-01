# SPDX-License-Identifier: MIT
"""Private #13 Writes kit. Offline by default. No upgrade or generic erase."""
import argparse
import contextlib
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

import esptool
from esptool.targets.esp32s3 import ESP32S3ROM, ESP32S3StubLoader
from serial.tools.list_ports import comports

import modula_install as portable
import r11_packages as p
import r11_recovery as r
from r11_packages import check, sha

REV = "7d826f2139ce6854f5ae24540abbcfa05a8dc335"
APP = (831568, "50071a7ea97d77b9bbc6f148d495bc92ac9653928faad267ed01072de0f09cc5")
ELF = "34aaa7674a0b2078e01fd6dcd7dc55e4a23100b4322ffa71ec051256f363b532"
BUILD = r.BUILD / "play-writes"
KIT = r.BUILD / ("install-" + REV[:12])
RC2 = "2d30f4be835842158d21ed755e015c10cfcc655e64a1d5ef524f3b3e01a0c8f2"
RC2_PREFIX = "ed52b3ec4c1e15af16b959f923755862ed02635efa2b3600259c6ca866538dfb"
FF = b"\xff"
SECTOR = 4096


def plan():
    # #34's tested loader and layout, #52's smaller application.
    m = p.manifest(p.BLANK, writes=True)
    m.update(firmware_git=REV, elf_sha256=ELF, bootloader_git=p.WRITES_REV,
             kind="clean-only", selection="blank or verified lab RC2 only",
             status="private supervised trial, data loss, no upgrade")
    app = m["files"][p.APP]
    app.update(bytes=APP[0], sha256=APP[1])
    app["sector_extents"]["ota_0"] = p.extent(m["slots"]["ota_0"][0], APP[0],
                                              m["slots"]["ota_0"][1])
    return m


def span(item):
    return item["sector_extents"][item["role"]]


def portable_manifest(m):
    files = {name: dict(offset=span(item)[0], bytes=item["bytes"], sha256=item["sha256"])
             for name, item in m["files"].items()}
    return dict(portable.PROFILE, files=files, version=m["version"],
                firmware_git=m["firmware_git"], elf_sha256=m["elf_sha256"])


def export(destination):
    """Copy verified inputs only. Never overwrite a reference or deploy."""
    verify(KIT)
    destination.mkdir()
    folder = destination / "kit"
    folder.mkdir()
    m = portable_manifest(plan())
    for name in m["files"]:
        shutil.copyfile(KIT / name, folder / name)
    (folder / "manifest.json").write_bytes((json.dumps(m, indent=2) + "\n").encode())
    portable.verify(folder)
    shutil.copyfile(portable.__file__, destination / "modula_install.py")


def verify(folder):
    m = plan()
    check(not folder.is_symlink() and {f.name for f in folder.iterdir()} ==
          set(m["files"]) | {"manifest.json"}, "missing or unexpected kit file")
    raw = folder / "manifest.json"
    check(not raw.is_symlink() and raw.read_bytes() == (json.dumps(m, indent=2) + "\n").encode(),
          "unexpected manifest, target or layout")
    images = portable.payloads(folder, portable_manifest(m))
    for name in (p.APP, p.LOADER):
        p.inspect_image(folder / name)
    for name, item in m["files"].items():
        a, b = span(item)
        check(p.extent(a, item["bytes"], item["allowed"][item["role"]][1]) == [a, b] and
              len(images[name]) == b-a, "extent")
    print("Verified", REV, "Writes, manifest", sha(raw.read_bytes()))
    return images


def prepare():
    cache = set((BUILD / "CMakeCache.txt").read_text().splitlines())
    check({"IDF_TARGET:STRING=esp32s3", "MICROPY_BOARD:UNINITIALIZED=TULIP4_R11",
           "MODULA_PLAYABLE:UNINITIALIZED=WRITES", "MODULA_NATIVE_AUDIO:BOOL=ON",
           "MODULA_NATIVE:BOOL=ON", "MODULA_NATIVE_VALIDATION:BOOL=OFF",
           "MODULA_NATIVE_QUALIFICATION:BOOL=OFF", "NOJU_SOUND_TRIAL:UNINITIALIZED=",
           "MODULA_NATIVE_SCANOUT:STRING=DIRECT_PSRAM"} <= cache, "build profile")
    check(sha((BUILD / "sdkconfig").read_bytes()) == p.WRITES_SDK and
          sha((BUILD / "modula.elf").read_bytes()) == ELF, "sdkconfig or ELF")
    desc = json.loads((BUILD / "project_description.json").read_bytes())
    check(desc["project_version"].endswith("-g" + REV[:8]), "build revision")
    m = plan()
    paths = {p.LOADER: "bootloader/" + p.LOADER, p.TABLE: "partition_table/" + p.TABLE,
             p.OTA: p.OTA, p.APP: p.APP}
    args = json.loads((BUILD / "flasher_args.json").read_bytes())
    check(args["extra_esptool_args"]["chip"] == "esp32s3" and
          args["flash_files"] == {hex(span(m["files"][n])[0]): path for n, path in paths.items()},
          "IDF flash layout")
    with tempfile.TemporaryDirectory(dir=r.BUILD) as tmp:
        work = Path(tmp)
        exe = p.fixture(work)
        folder = work / "kit"
        folder.mkdir()
        for name, path in paths.items():
            shutil.copyfile(BUILD / path, folder / name)
        # Keep the proven loader. Only its build timestamp and checksums differ.
        loader = folder / p.LOADER
        p.inspect_image(loader)
        new = loader.read_bytes()
        old = (r.OUTPUT / p.BLANK / p.LOADER).read_bytes()
        check(len(new) == len(old) and new[:72] == old[:72] and new[92:-33] == old[92:-33],
              "loader changed beyond build timestamp")
        loader.write_bytes(old)
        subprocess.run([exe, "--empty"], cwd=folder, check=True)
        subprocess.run([exe, "--verify"], cwd=folder, check=True)
        (folder / "manifest.json").write_bytes((json.dumps(m, indent=2) + "\n").encode())
        verify(folder)
        if not KIT.exists():
            folder.rename(KIT)
    verify(KIT)


def recovery_identity():
    log = (r.PRIVATE / "issue33/resume/private.log").read_text()
    r.target(log, (r.PRIVATE / "issue32/live/private.log").read_text())
    r.original_image(r.pair(*(r.BACKUP / f"flash-before-{c}.bin" for c in "ab")))
    for name, digest in (("initial.bin", r.GT_ORIGINAL), ("cold.bin", r.GT_R1)):
        check(sha((r.PRIVATE / "issue30-rank1" / name).read_bytes()) == digest, "touch archive")
    check(sha((r.BUILD / "rank1-diag" / p.APP).read_bytes()) == r.GRID, "recovery grid")
    p.verify(r.OUTPUT / p.BLANK, p.BLANK, writes=True)
    return bytes.fromhex(re.search(r"(?im)^MAC:\s*([0-9a-f:]{17})\s*$", log)[1].replace(":", ""))


def authorize(rom, identity):
    check(not rom.secure_download_mode and bytes(rom.read_mac()) == identity and
          rom.get_chip_description() == "ESP32-S3 (QFN56) (revision v0.2)", "wrong board")
    info = rom.get_security_info(cache=False)
    check(info["flags"] == info["flash_crypt_cnt"] == 0 and info["chip_id"] == 9 and
          not rom.get_secure_boot_enabled() and not rom.get_flash_encryption_enabled() and
          ((rom.read_reg(rom.EFUSE_RD_REPEAT_DATA3_REG) >> 14) & 65535) == 0, "security profile")
    check(rom.get_psram_cap() == 3 and rom.get_crystal_freq() == 40 and
          rom.flash_type() == 1 and rom._get_efuse_flash_voltage() == "3.3V", "memory profile")


def matches(stub, start, data):
    # Device-side ROM transport check. Package authenticity comes from pinned SHA-256.
    return stub.flash_md5sum(start, len(data)) == hashlib.md5(data).hexdigest()


def same(stub, start, data):
    return all(matches(stub, start + i, data[i:i+0x100000]) for i in range(0, len(data), 0x100000))


def preflight(stub, source, images):
    if source == "blank":
        check(same(stub, 0, FF * r.SIZE), "not blank")
        return
    check(source == "rc2", "unsupported starting state")
    m = plan()
    a, limit = m["slots"]["ota_0"]
    check(sha(stub.read_flash(0, a)) == RC2_PREFIX, "unexpected loader, table, NVS or OTA")
    lot = p.ROOT / ".idf/artifacts/Modula-1.0.0-rc.2-interne-e74cfc10dcc7"
    old = (lot / "Modula-1.0.0-rc.2-interne-TULIP4_R11-Writes-e74cfc10dcc7.bin").read_bytes()
    check(sha(old) == RC2 and same(stub, a, old.ljust(limit-a, FF)), "unexpected active app")
    offset = span(m["files"]["system.bin"])[0]
    check(same(stub, limit, FF * (offset-limit)) and same(stub, offset, images["system.bin"]),
          "unexpected OTA1 or system")
    end = span(m["files"]["vfs.bin"])[1]
    check(same(stub, end, FF * (r.SIZE-end)), "unexpected drums")


def dirty_ranges(stub, a, b):
    # Probe on the board, never download or retain the old user bank.
    if a >= b or matches(stub, a, FF * (b-a)):
        return
    if b-a == SECTOR:
        yield a
        return
    mid = a + ((b-a)//(2*SECTOR))*SECTOR
    yield from dirty_ranges(stub, a, mid)
    yield from dirty_ranges(stub, mid, b)


def clear(stub, name, a, b):
    dirty = []
    for pos in range(a, b, 0x100000):
        dirty.extend(dirty_ranges(stub, pos, min(b, pos+0x100000)))
    while dirty:
        last = start = dirty.pop()
        while dirty and dirty[-1] == start-SECTOR:
            start = dirty.pop()
        yield name, start, FF * (last+SECTOR-start)


def changes(stub, source, images):
    """Generate only aligned differences. No reads of existing user files."""
    files = plan()["files"]
    if source == "rc2":
        table = p.PartitionTable.from_binary(images[p.TABLE][:p.FILES[p.TABLE][0]])
        nvs = next(part for part in table if part.name == "nvs")
        yield from clear(stub, "NVS", nvs.offset, nvs.offset+nvs.size)
    for name, item in files.items():
        a, b = span(item)
        data = images[name]
        end = (len(data.rstrip(FF)) + SECTOR - 1) // SECTOR * SECTOR
        if end and not same(stub, a, data[:end]):
            yield name, a, data[:end]
        if source == "rc2":
            if name == p.APP:
                b = plan()["slots"]["ota_0"][1]
            yield from clear(stub, name, a+end, b)


def transfer(stub, start, data):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "span.bin"
        path.write_bytes(data)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            esptool.main(["--chip", "esp32s3", "--port", stub._port.port, "--baud", "115200",
                          "--before", "no_reset_no_sync", "--after", "no_reset_stub",
                          "write_flash", "--flash_mode", "keep", "--flash_freq", "keep",
                          "--flash_size", "keep", "--compress", "--no-progress",
                          hex(start), str(path)], esp=stub)
        check("Hash of data verified." in out.getvalue() and
              "Staying in flasher stub." in out.getvalue(), "transfer incomplete")


def program_range(stub, pos, end, data):
    """Private single-attempt transport. Never handed to the ROM inspector."""
    check(0 <= pos < end <= r.SIZE and pos % SECTOR == end % SECTOR == 0 and
          len(data) == end-pos, "invalid programming range")
    if data.count(255) == len(data):
        stub.erase_region(pos, len(data))
    else:
        transfer(stub, pos, data)


def install(stub, source, images, identity):
    preflight(stub, source, images)
    expected = bytearray(FF * r.SIZE)
    for name, item in plan()["files"].items():
        a, b = span(item)
        expected[a:b] = images[name]
    check(sha(expected) == "97a7509753e0301694573a2d8bbb55e58788e19223a1c1d4aadce9b071bc0d69",
          "clean layout digest")
    ops = list(changes(stub, source, images))
    simulated = bytearray(FF * r.SIZE)
    for name, pos, data in ops:
        end = pos + len(data)
        check(0 <= pos < end <= r.SIZE and pos % SECTOR == end % SECTOR == 0 and
              data == expected[pos:end] and simulated[pos:end].count(255) == len(data),
              "invalid or overlapping operation " + name)
        simulated[pos:end] = bytes(len(data))
    check(ops and any(n == p.APP for n, _, _ in ops), "no new app")
    print("Preflight OK. Planned ranges", len(ops), flush=True)
    for name, pos, data in ops:
        stub.sync()
        check(stub.sync_stub_detected and bytes(stub.read_mac()) == identity, "lost target")
        erase = data == FF * len(data)
        print("Erase" if erase else "Write", name, hex(pos), len(data), flush=True)
        program_range(stub, pos, pos+len(data), data)
        if not erase:
            for i in range(0, len(data), 0x40000):
                part = data[i:i+0x40000]
                check(stub.read_flash(pos+i, len(part)) == part, "readback " + name)
        check(same(stub, pos, data), "verification " + name)
        print("Verified", name, flush=True)
    check(same(stub, 0, expected), "final layout mismatch")
    print("Clean layout verified, expected SHA-256", sha(expected), flush=True)


def boot_ok(log):
    check(log.count(b"rst:") == 1 and
          log.count(b"Modula platform, storage, display, touch and audio ready.") == 1 and
          not any(x in log.lower() for x in (b"panic", b"startup failed", b"abort()", b"guru meditation")),
          "inspect first boot, do not reflash")


def run(port, source, folder):
    images = verify(folder)
    identity = recovery_identity()
    check(not any(esptool.loader.cfg.get(k) for k in
                  ["custom_reset_sequence", "custom_reset_sequence_after", "custom_hard_reset_sequence"]),
          "custom reset")
    check(port == "COM7" and [(d.device, d.pid, d.description) for d in comports() if d.vid == 0x1a86] ==
          [(port, 0x7522, f"USB-SERIAL CH340K ({port})")], "expected one matching bridge")
    ESP32S3StubLoader.WRITE_FLASH_ATTEMPTS = 1
    rom = ESP32S3ROM(port, 115200)
    with contextlib.closing(rom._port) as uart:
        check(not uart.dtr and not uart.rts, "serial control lines")
        rom.connect(mode="default_reset", attempts=1)
        authorize(rom, identity)
        stub = rom.run_stub()
        check(stub.IS_STUB and stub.WRITE_FLASH_ATTEMPTS == 1 and stub.flash_id() == 0x3980c2 and
              esptool.cmds.DETECTED_FLASH_SIZES[0x39] == "32MB", "flash geometry")
        stub.flash_set_parameters(r.SIZE)
        print("Board, ROM, security and memory OK", flush=True)
        install(stub, source, images, identity)
        stub.hard_reset()
        uart.timeout = .3
        stop = time.monotonic() + 22
        log = bytearray()
        while time.monotonic() < stop:
            log.extend(uart.read(max(1, uart.in_waiting)))
        print("Boots", log.count(b"rst:"), "ready", log.count(b"Modula platform, storage, display, touch and audio ready."))
        boot_ok(log)
        print("First boot ready. Check the screen and play.")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    mode = cli.add_mutually_exclusive_group()
    mode.add_argument("--export", type=Path, help="new directory for portable offline checks")
    mode.add_argument("--prepare", action="store_true")
    mode.add_argument("--clean", choices=["blank", "rc2"])
    cli.add_argument("--kit", type=Path)
    cli.add_argument("--port")
    cli.add_argument("--erase-user-data", action="store_true")
    args = cli.parse_args()
    check(esptool.__version__ == "4.14.0" and sys.version_info[:3] == (3, 11, 9), "IDF Python")
    if args.clean:
        if not args.port or not args.erase_user_data:
            cli.error("clean installation requires --port and --erase-user-data")
        run(args.port, args.clean, args.kit or KIT)
    elif args.port or args.erase_user_data or ((args.prepare or args.export) and args.kit):
        cli.error("offline operation only")
    elif args.export:
        export(args.export)
    elif args.prepare:
        prepare()
    else:
        verify(args.kit or KIT)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, esptool.FatalError, subprocess.CalledProcessError) as exc:
        sys.exit(f"STOP: {exc}. Check board state before any retry.")

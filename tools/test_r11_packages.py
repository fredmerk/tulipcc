# SPDX-License-Identifier: MIT
"""Disposable offline cases for r11_packages.py test."""
import json
import subprocess
import sys

from esptool.util import FatalError
from gen_esp32part import InputError


def exercise(p, root, exe):
    blank, upgrade = root / p.BLANK, root / p.UPGRADE
    repeat = root.parent / "repeat"
    repeat.mkdir()
    subprocess.run([exe, "--empty"], cwd=repeat, check=True)
    for name in ("system.bin", "vfs.bin"):
        p.check((blank / name).read_bytes() == (repeat / name).read_bytes(), name)
    p.check((blank / p.APP).read_bytes() == (upgrade / p.APP).read_bytes(), "app identity")

    cases = []

    def reject(label, operation):
        try:
            operation()
        except (ValueError, FatalError, InputError) as err:
            print("Rejected", label, "-", err)
            cases.append(label)
            return
        raise AssertionError(label)

    def change(folder, name, data, label):
        path = folder / name
        original = path.read_bytes() if path.exists() else None
        if data is None:
            path.unlink()
        else:
            path.write_bytes(data)
        try:
            reject(label, lambda: p.verify(folder, folder.name))
        finally:
            if original is None:
                path.unlink()
            else:
                path.write_bytes(original)

    def field(folder, key, value):
        doc = p.manifest(folder.name)
        node = doc
        *keys, last = key.split("/")
        for part in keys:
            node = node[part]
        node[last] = value
        change(folder, "manifest.json", (json.dumps(doc, indent=2) + "\n").encode(),
               f"{key}={value}")

    for key, value in [
        ("target", "other"), ("profile", "DIRECT_PSRAM"), ("profile", "audio on"),
        ("selection", "active"), ("selection", "unknown"), ("deployment_authorized", True),
        ("original_allowlist", ["unqualified"]), ("files/modula.bin/role", "ota_1"),
        ("files/modula.bin/role", "either"), ("files/modula.bin/allowed/ota_0", [0, 32768]),
        ("files/modula.bin/sector_extents/ota_1", [0x3a0000, 0x731000]),
        ("files/modula.bin/sha256", "0" * 64), ("files/modula.bin/bytes", 1),
    ]:
        field(upgrade, key, value)
    field(blank, "files/system.bin/role", "vfs")
    field(blank, "files/system.bin/sector_extents/system", [0x10000, 0x310000])
    field(blank, "files/vfs.bin/allowed/vfs", [0xa30000, 0x2000000])
    reject("sector rounding", lambda: p.extent(0, 4097, 4097))
    reject("unaligned", lambda: p.extent(1, 10, 8192))
    reject("slot overflow", lambda: p.extent(0x10000, 0x390001, 0x3a0000))
    reject("wrong package", lambda: p.verify(blank, p.UPGRADE))

    for name in p.FILES:
        if name != p.APP:
            change(upgrade, name, (blank / name).read_bytes(), "unexpected " + name)
    change(upgrade, "drums.bin", b"", "extra samples")
    change(upgrade, p.APP, None, "missing app")
    change(upgrade, p.APP, b"\0" * 0x390001, "oversized app")
    change(upgrade, p.APP, (p.BUILD.parent / "native-validation" / p.APP).read_bytes(),
           "real qualification firmware")
    app = (upgrade / p.APP).read_bytes()
    change(upgrade, p.APP, app[:-1], "truncated app")
    for offset, reason in [(0, "magic"), (12, "chip"), (15, "minimum revision"),
                           (-33, "checksum"), (-1, "digest")]:
        data = bytearray(app)
        data[offset] ^= 4
        change(upgrade, p.APP, data, reason)
    for name, offset in [(p.LOADER, -1), (p.OTA, 0), (p.TABLE, 4), (p.TABLE, 8 * 32 + 16)]:
        data = bytearray((blank / name).read_bytes())
        data[offset] ^= 1
        change(blank, name, data, f"{name} byte {offset}")
    table = p.PartitionTable.from_binary((blank / p.TABLE).read_bytes())
    table[-1].size -= 4096
    change(blank, p.TABLE, table.to_binary(), "valid digest but changed geometry")
    system = (blank / "system.bin").read_bytes()
    for data, label in [(None, "missing"), (system[:-1], "truncated"),
                        (b"\xff" * len(system), "erased"), (bytes(len(system)), "incompatible"),
                        (system[:-1] + b"\0", "changed free space"),
                        ((blank / "vfs.bin").read_bytes(), "wrong geometry")]:
        change(blank, "system.bin", data, label)
    for action in ("flash", "install", "activate", "rollback", "erase"):
        result = subprocess.run([sys.executable, "-B", p.__file__, action], capture_output=True)
        p.check(result.returncode == 2 and b"invalid choice" in result.stderr, action)
        cases.append(action)
    print(f"PASS: {len(cases)} negative cases and deterministic empty images")

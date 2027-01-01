# SPDX-License-Identifier: MIT
"""Build a native instrument with the pinned workspace compilers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "instruments/sdk"
GCC = ROOT / ".idf/host/w64devkit/bin/gcc.exe"
XTENSA = ROOT / (".idf/tools/tools/xtensa-esp-elf/esp-14.2.0_20241119/"
                 "xtensa-esp-elf/bin/xtensa-esp32s3-elf-")
MAX_CODE = 16 * 1024


def run(tool, *args):
    env = dict(os.environ, PATH=str(Path(tool).parent) + os.pathsep + os.environ["PATH"])
    return subprocess.check_output([str(tool), *map(str, args)], text=True, env=env)


def build(source, output, target, identifier, name):
    if not re.fullmatch(r"[a-z][a-z0-9-]{1,31}", identifier):
        raise ValueError("invalid instrument ID")
    if not name or len(name.encode()) > 48 or not name.isprintable():
        raise ValueError("invalid display name")
    output.mkdir(parents=True, exist_ok=False)
    flags = ("-std=c11", "-Os", "-Wall", "-Wextra", "-Werror", "-I", SDK)
    if target == "windows-x86_64":
        payload = output / "module.dll"
        run(GCC, *flags, "-shared", "-Wl,--no-insert-timestamp", source, "-o", payload)
        entry = None
    else:
        elf = output / "module.elf"
        run(str(XTENSA) + "gcc.exe", *flags, "-ffreestanding", "-fno-builtin",
            "-fno-jump-tables", "-mtext-section-literals", "-mlongcalls", "-nostdlib",
            "-Wl,--emit-relocs,--no-relax", "-T", SDK / "xtensa.ld",
            source, "-o", elf)
        entries = run(str(XTENSA) + "nm.exe", elf)
        match = re.search(r"^([0-9a-f]+) T modula_instrument_v1$", entries, re.M)
        if not match:
            raise ValueError("missing Xtensa entry")
        entry = int(match.group(1), 16)
        relocations = run(str(XTENSA) + "objdump.exe", "-r", "-j", ".modula", elf)
        for line in relocations.splitlines():
            match = re.match(r"^\s*[0-9a-f]+\s+(R_XTENSA_\w+)\s+(.+)$", line)
            if match and (match.group(1) != "R_XTENSA_SLOT0_OP" or
                          not re.fullmatch(r"\.modula(?:[+-]0x[0-9a-f]+)?", match.group(2))):
                raise ValueError("unsupported Xtensa relocation: " + line)
        payload = output / "module.bin"
        run(str(XTENSA) + "objcopy.exe", "-O", "binary", "-j", ".modula", elf, payload)
    data = payload.read_bytes()
    if not data or len(data) > (MAX_CODE if entry is not None else 1024 * 1024):
        raise ValueError("module size outside limits")
    if entry is not None and (len(data) % 4 or entry % 4 or entry + 4 > len(data)):
        raise ValueError("invalid Xtensa entry offset")
    manifest = dict(abi=1, target=target, identifier=identifier, name=name,
                    entry=entry, bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")
    print(json.dumps(manifest))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("windows-x86_64", "tulip4-r11"))
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--id", default="template")
    parser.add_argument("--name", default="NO-TP")
    args = parser.parse_args()
    build(args.source, args.output, args.target, args.id, args.name)

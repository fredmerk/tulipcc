# SPDX-License-Identifier: MIT
"""Build a native instrument with the pinned workspace compilers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import struct

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "instruments/sdk"
GCC = ROOT / ".idf/host/w64devkit/bin/gcc.exe"
XTENSA = ROOT / (".idf/tools/tools/xtensa-esp-elf/esp-14.2.0_20241119/"
                 "xtensa-esp-elf/bin/xtensa-esp32s3-elf-")
MAX_CODE = 64 * 1024
MAX_DATA = 64 * 1024
MAX_IMAGE = 192 * 1024
RAM = 0x100000
HEADER = struct.Struct("<4s5I")


def validate_image(data, entry):
    if not HEADER.size <= len(data) <= MAX_IMAGE:
        raise ValueError("invalid image length")
    magic, code, init, zero, start, count = HEADER.unpack_from(data)
    end = HEADER.size + code + init
    if (magic != b"MX01" or not 4 <= code <= MAX_CODE or init + zero > MAX_DATA or
            (code | init | zero | start) % 4 or start != entry or start >= code or
            count > (code + init) // 4 or end + count * 4 != len(data)):
        raise ValueError("invalid Xtensa layout")
    previous = -1
    for (site,) in struct.iter_unpack("<I", data[end:]):
        if site % 4 or site <= previous or site >= code + init:
            raise ValueError("invalid fixup site")
        previous = site
        target, = struct.unpack_from("<I", data, HEADER.size + site)
        if not (target < code or RAM <= target < RAM + init + zero):
            raise ValueError(f"invalid pointer {target:x} at {site:x}")


def pack_elf(elf, entry, symbols):
    dump = str(XTENSA) + "objdump.exe"
    sections = {}
    headers = run(dump, "-h", elf).splitlines()
    for line, flags in zip(headers, headers[1:]):
        fields = line.split()
        if not fields or not fields[0].isdigit() or "ALLOC" not in flags:
            continue
        name = fields[1]
        if name not in (".modula", ".ram", ".zero") or int(fields[6][3:]) > 4:
            raise ValueError("unsupported section: " + line)
        sections[name] = tuple(int(x, 16) for x in fields[2:6])
    code = sections[".modula"][0]
    init = sections.get(".ram", (0,))[0]
    zero = sections.get(".zero", (0,))[0]
    raw = elf.read_bytes()
    blob = bytearray()
    fixups = []
    text = set(re.findall(r"^[0-9a-f]+ [Tt] (\S+)$", symbols, re.M))
    for name, base in ((".modula", 0), (".ram", RAM), (".zero", RAM + init)):
        if name not in sections:
            continue
        size, vma, lma, offset = sections[name]
        if vma != base or lma != base:
            raise ValueError("unexpected section placement")
        if name == ".zero":
            continue
        for line in run(dump, "-r", "-j", name, elf).splitlines():
            fields = line.split()
            if not fields or not re.fullmatch("[0-9a-f]{8}", fields[0]):
                continue
            site, kind, symbol = fields
            if kind == "R_XTENSA_32":
                if int(site, 16) + 4 > size:
                    raise ValueError("fixup outside section")
                fixups.append(len(blob) + int(site, 16))
            elif not (name == ".modula" and kind in ("R_XTENSA_SLOT0_OP", "R_XTENSA_ASM_EXPAND")
                      and (symbol in text or re.fullmatch(r"\.modula(?:[+]0x[0-9a-f]+)?", symbol))):
                raise ValueError("unsupported relocation: " + line)
        blob.extend(raw[offset:offset + size])
    header = HEADER.pack(b"MX01", code, init, zero, entry, len(fixups))
    data = header + blob + struct.pack(f"<{len(fixups)}I", *sorted(fixups))
    validate_image(data, entry)
    return data


def run(tool, *args):
    env = dict(os.environ, PATH=str(Path(tool).parent) + os.pathsep + os.environ["PATH"])
    return subprocess.check_output([str(tool), *map(str, args)], text=True, env=env)


def build(source, output, target, identifier, name, product=False, description="", version=1, schema=None, accent=None, icon=None):
    if not re.fullmatch(r"[a-z][a-z0-9-]{1,31}", identifier):
        raise ValueError("invalid instrument ID")
    if not name or len(name.encode()) > 48 or not name.isprintable():
        raise ValueError("invalid display name")
    output.mkdir(parents=True, exist_ok=False)
    flags = ("-std=c11", "-Os", "-Wall", "-Wextra", "-Werror", "-I", SDK, "-I", ROOT / "tulip/shared")
    if product:
        ids = {"noju": 0x4e4f4a55, "template": 0x4e4f5450, "template-transpose": 0x4e4f5458}
        identity = ids.get(identifier, int.from_bytes(hashlib.sha256(identifier.encode()).digest()[:4], "little"))
        if not identity or not re.fullmatch("[A-Z0-9 -]{2,15}", name):
            raise ValueError("expected uppercase product name")
        if not description:
            description = identifier
        if not re.fullmatch("[ -~]{1,47}", description):
            raise ValueError("expected short ASCII description")
        flags += ("-DMODULA_PRODUCT", f"-DMODULA_BANK_ID={identity}u")
    if product and (source.parent / "panel_impl.h").is_file():
        lv = ROOT / "lv_binding_micropython_tulip"
        flags += ("-DMX_PANEL_CLIENT", "-DMODULA_NATIVE_LVGL", "-I", lv, "-I", lv / "lvgl/src")
        if target == "windows-x86_64":
            flags += ("-DLV_CONF_INCLUDE_SIMPLE", "-DTULIP_WINDOWS_PORT")
        else:
            flags += ("-DESP_PLATFORM", "-I", ROOT / ".idf/esp-idf-v5.4.1/components/esp_common/include",
                      "-I", ROOT / "tulip/esp32s3/build/modular-product/config", "-DLV_CONF_PATH=" +
                      (ROOT / "tulip/esp32s3/native_lvgl_conf.h").as_posix())
    if target == "windows-x86_64":
        payload = output / "module.dll"
        run(GCC, *flags, "-shared", "-s",
            "-Wl,--no-insert-timestamp,--image-base,0x180000000,--dynamicbase",
            source, "-o", payload)
        entry = None
    else:
        elf = output / "module.elf"
        run(str(XTENSA) + "gcc.exe", *flags, "-ffreestanding", "-fno-builtin",
            "-fno-jump-tables", "-mtext-section-literals", "-mlongcalls", "-nostdlib",
            "-Wl,--emit-relocs,--no-relax", "-T", SDK / "xtensa.ld",
            source, "-lgcc", "-o", elf)
        entries = run(str(XTENSA) + "nm.exe", elf)
        match = re.search(r"^([0-9a-f]+) T modula_instrument_v1$", entries, re.M)
        if not match:
            raise ValueError("missing Xtensa entry")
        entry = int(match.group(1), 16)
        payload = output / "module.bin"
        payload.write_bytes(pack_elf(elf, entry, entries))
    data = payload.read_bytes()
    if not data or len(data) > (MAX_IMAGE if entry is not None else 1024 * 1024):
        raise ValueError("module size outside limits")
    manifest = dict(abi=1, target=target, identifier=identifier, name=name,
                    entry=entry, bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")
    if product:
        tag = b"MXW1" if entry is None else b"MXR1"
        header = struct.pack("<4sIII16s48s", tag, identity, entry or 0, len(data),
                             name.encode(), description.encode())
        # 8x8 monochrome artwork, row-major with the high bit on the left.
        art = {"noju": (0xffad56, "003c42425a666600"),
               "template": (0x80cfc1, "00183c7e18181800"),
               "template-transpose": (0xe690c0, "00070f1d38706000")}
        color, pattern = art.get(identifier, (0xa1bae8, "0018244242241800"))
        if schema is None:
            schema = 3 if identifier == "noju" else 1
        if accent is not None:
            color = int(accent, 16)
        if icon is not None:
            pattern = icon
        if not (0 < version <= 65535 and 0 < schema <= 65535 and
                0 < color <= 0xffffff and re.fullmatch("[0-9a-fA-F]{16}", pattern)):
            raise ValueError("invalid module descriptor")
        header += struct.pack("<HHHHI8sI", 1, version, schema, 1024, color, bytes.fromhex(pattern), 2)
        digest = hashlib.sha256(header + data).digest()
        (output / "instrument.mxp").write_bytes(header + data + digest)
        print("Confirm trusted package", name, digest.hex())
    print(json.dumps(manifest))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("windows-x86_64", "tulip4-r11"))
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--id", default="template")
    parser.add_argument("--name", default="NO-TP")
    parser.add_argument("--product", action="store_true")
    parser.add_argument("--description", default="")
    parser.add_argument("--version", type=int, default=1)
    parser.add_argument("--schema", type=int)
    parser.add_argument("--accent", help="RRGGBB")
    parser.add_argument("--icon", help="eight rows of eight pixels, in hex")
    args = parser.parse_args()
    build(args.source, args.output, args.target, args.id, args.name, args.product, args.description,
          args.version, args.schema, args.accent, args.icon)

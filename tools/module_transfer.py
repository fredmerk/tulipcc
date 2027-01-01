# SPDX-License-Identifier: MIT
"""Exchange trusted native packages and sound files during local maintenance."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import time


def validate(blob, target):
    if not 32 < len(blob) <= 1048712 or blob[:4] not in (target, b"MXB1"):
        raise ValueError("wrong target or size")
    if hashlib.sha256(blob[:-32]).digest() != blob[-32:]:
        raise ValueError("integrity failure")
    if blob[:4] == b"MXB1":
        if not 1 <= blob[10] <= 65 or len(blob) != 52 + 64 * blob[10]:
            raise ValueError("bad sound archive")
        return "mxb"
    if len(blob) < 200 or len(blob) != 136 + struct.unpack_from("<I", blob, 12)[0]:
        raise ValueError("bad package size")
    abi, version, schema, budget = struct.unpack_from("<HHHH", blob, 80)
    if (abi != 1 or not version or not schema or budget != 1024 or
            struct.unpack_from("<I", blob, 100)[0] != 2):
        raise ValueError("incompatible product descriptor")
    if target == b"MXR1" and len(blob) > 192*1024+136:
        raise ValueError("oversized R11 module")
    return "mxp"


def exchange(link, blob):
    deadline = time.monotonic() + 120
    result = bytearray()
    size = offset = 0
    while time.monotonic() < deadline:
        line = link.readline(256).strip()
        if not line.startswith(b"MX "):
            continue
        if blob is not None:
            if line == b"MX SIZE" and not size:
                size = len(blob)
                if link.write(struct.pack("<I", size)) != 4:
                    raise IOError("length not sent")
                continue
            count = min(size-offset, 64)
            if not count or line != f"MX GET 0 {offset} {count}".encode():
                raise ValueError("unexpected request")
            if link.write(blob[offset:offset+count]) != count:
                raise IOError("short transfer")
            offset += count
            if offset == size:
                return None
        elif not size and re.fullmatch(rb"MX BANK [0-9]{1,4}", line):
            size = int(line.split()[-1])
            if not 116 <= size <= 4212:
                raise ValueError("invalid export size")
        elif size and re.fullmatch(rb"MX DATA [0-9a-f]{2,64}", line):
            result += bytes.fromhex(line[8:].decode())
            if len(result) > size:
                raise ValueError("long export")
        elif size and line == b"MX END" and len(result) == size:
            if validate(result, b"MXR1") != "mxb":
                raise ValueError("unexpected export type")
            return result
        else:
            raise ValueError("unexpected export response")
    raise TimeoutError("maintenance transfer not completed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    where = parser.add_mutually_exclusive_group(required=True)
    where.add_argument("--port")
    where.add_argument("--directory", type=Path)
    parser.add_argument("file", type=Path)
    parser.add_argument("--receive", action="store_true")
    args = parser.parse_args()
    blob = None
    if not args.receive:
        with args.file.open("rb") as f:
            blob = f.read(1048713)
        ext = validate(blob, b"MXR1" if args.port else b"MXW1")
        print("Compare with trusted build before approving", blob[-32:].hex())
    elif args.file.exists():
        raise FileExistsError(args.file)
    if args.port:
        import serial
        link = serial.Serial(None, 115200, timeout=0.25, write_timeout=2)
        link.port = args.port
        link.dtr = link.rts = False
        with link:
            print("Choose Stage package, Import or Export on the instrument", flush=True)
            result = exchange(link, blob)
    elif args.receive:
        with (args.directory / "outgoing.mxb").open("rb") as f:
            result = f.read(4213)
        if validate(result, b"MXW1") != "mxb":
            raise ValueError("wrong export")
    else:
        staged = args.directory / "incoming.tmp"
        with staged.open("xb") as f:
            f.write(blob)
        staged.replace(args.directory / ("incoming." + ext))
        result = None
    if result is not None:
        with args.file.open("xb") as f:
            f.write(result)
    else:
        print("Staged only. Verify the result on the instrument.")


if __name__ == "__main__":
    main()

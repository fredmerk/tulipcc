# SPDX-License-Identifier: MIT
"""Install a trusted development package into a local offline catalog."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import tempfile
import os

from build_instrument import MAX_IMAGE, validate_image


def bounded(path, limit):
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"expected regular input: {path.name}")
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    if not data or len(data) > limit:
        raise ValueError(f"invalid size: {path.name}")
    return data


def unique(items):
    result = {}
    for key, value in items:
        if key in result:
            raise ValueError("duplicate manifest field")
        result[key] = value
    return result


def install(package, catalog, target, bank):
    if target not in ("windows-x86_64", "tulip4-r11"):
        raise ValueError("unknown target")
    if type(bank) is not int or not 1 <= bank <= 32:
        raise ValueError("bank must be 01 through 32")
    manifest = bounded(package / "manifest.json", 2048)
    meta = json.loads(manifest, object_pairs_hook=unique)
    fields = {"abi", "target", "identifier", "name", "entry", "bytes", "sha256"}
    if not isinstance(meta, dict) or meta.keys() != fields:
        raise ValueError("invalid manifest")
    if (type(meta["abi"]) is not int or meta["abi"] != 1 or meta["target"] != target or
            not isinstance(meta["identifier"], str) or
            not re.fullmatch(r"[a-z][a-z0-9-]{1,31}", meta["identifier"]) or
            not isinstance(meta["name"], str) or not meta["name"].isprintable() or
            len(meta["name"].encode()) > 48):
        raise ValueError("incompatible manifest")
    windows = target == "windows-x86_64"
    filename = "module.dll" if windows else "module.bin"
    data = bounded(package / filename, 1024 * 1024 if windows else MAX_IMAGE)
    entry = meta["entry"]
    if (type(meta["bytes"]) is not int or meta["bytes"] != len(data) or
            meta["sha256"] != hashlib.sha256(data).hexdigest()):
        raise ValueError("payload size or digest mismatch")
    if windows:
        if entry is not None or data[:2] != b"MZ" or len(data) < 64:
            raise ValueError("invalid PE header")
        pe = int.from_bytes(data[60:64], "little")
        if data[pe:pe + 6] != b"PE\0\0\x64\x86":
            raise ValueError("expected x86-64 PE")
    elif (type(entry) is not int or entry < 0 or entry % 4 or
          len(data) % 4 or entry + 4 > len(data)):
        raise ValueError("invalid Xtensa entry")
    if not windows:
        validate_image(data, entry)
    catalog.mkdir(parents=True, exist_ok=True)
    destination = catalog / f"{bank:02}"
    if destination.exists():
        raise FileExistsError(destination)
    # The local development catalog has a single maintenance owner. Publish
    # the complete directory on the same volume, with the bank absent until then.
    with tempfile.TemporaryDirectory(prefix=".install-", dir=catalog) as staging:
        ready = Path(staging) / "ready"
        ready.mkdir()
        for name, content in ((filename, data), ("manifest.json", manifest)):
            with (ready / name).open("xb") as stream:
                stream.write(content)
                stream.flush()
                os.fsync(stream.fileno())
        ready.rename(destination)
    return destination


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("windows-x86_64", "tulip4-r11"))
    parser.add_argument("package", type=Path)
    parser.add_argument("catalog", type=Path)
    parser.add_argument("bank", type=int)
    args = parser.parse_args()
    print(install(args.package, args.catalog, args.target, args.bank))

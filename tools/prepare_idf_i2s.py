"""Prepare the two scoped I2S backports from the pinned ESP-IDF checkout."""

import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PIN = "4c2820d377d1375e787bcef612f0c32c1427d183"
COMPONENT = "components/esp_driver_i2s"
PATCH = Path(__file__).with_name("esp_idf_i2s_v5.4.1.patch")


def git(sdk, *args):
    return subprocess.check_output(["git", "-C", str(sdk), *args])


def blob_id(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def prepare(sdk, output):
    if git(sdk, "rev-parse", "HEAD").decode().strip() != PIN:
        raise RuntimeError(f"I2S backports require ESP-IDF {PIN}")
    if output.is_relative_to(sdk):
        raise RuntimeError("I2S override must be outside the original SDK")
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        stage = Path(directory)
        for entry in git(sdk, "ls-tree", "-r", PIN, COMPONENT).decode().splitlines():
            metadata, name = entry.split("\t")
            mode, kind, expected = metadata.split()
            if kind != "blob" or mode != "100644":
                raise RuntimeError(f"Unexpected SDK component entry: {name}")
            source = (sdk / name).read_bytes()
            if blob_id(source) != expected:
                source = source.replace(b"\r\n", b"\n")
            if blob_id(source) != expected:
                raise RuntimeError(f"SDK source differs from {PIN}: {name}")
            target = stage / Path(name).relative_to(COMPONENT)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(source)

        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(stage.parent))
        patch = PATCH.read_bytes().replace(b"\r\n", b"\n")
        for options in (["--check"], []):
            subprocess.run(["git", "apply", *options, "-"], input=patch,
                           cwd=stage, env=env, check=True)
        for source in stage.rglob("*"):
            if source.is_file():
                target = output / source.relative_to(stage)
                target.parent.mkdir(parents=True, exist_ok=True)
                data = source.read_bytes()
                if not target.exists() or target.read_bytes() != data:
                    target.write_bytes(data)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())

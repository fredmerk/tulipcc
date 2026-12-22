"""Prepare the pinned AMY sources for the Modula checked-core builds."""

import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PIN = "a3bd14b6c6594ac01ee075e30e07c511bb89c471"
ROOT = Path(__file__).resolve().parent.parent
AMY = ROOT / "amy"
PATCHES = (
    ROOT / "tools/amy_core_init_a3bd14b.patch",
    ROOT / "tools/amy_esp_i2s_a3bd14b.patch",
    ROOT / "tools/amy_lifecycle_b3c1a_a3bd14b.patch",
)


def git(*args):
    return subprocess.check_output(["git", "-C", str(AMY), *args])


def blob_id(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def prepare(output):
    if git("rev-parse", "HEAD").decode().strip() != PIN:
        raise RuntimeError(f"Checked AMY core requires {PIN}")

    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        stage = Path(directory)
        # Copy the C sources and headers together so quoted includes resolve
        # against the same checked declarations in every translation unit.
        for entry in git("ls-tree", f"{PIN}:src").decode().splitlines():
            metadata, name = entry.split("\t")
            mode, kind, expected = metadata.split()
            if kind != "blob" or Path(name).suffix not in {".c", ".h", ".inc"}:
                continue
            original = (AMY / "src" / name).read_bytes()
            if blob_id(original) != expected:
                original = original.replace(b"\r\n", b"\n")
            if blob_id(original) != expected:
                raise RuntimeError(f"AMY source differs from {PIN}: src/{name}")
            (stage / name).write_bytes(original)

        # Apply within the staging directory, independently of the worktree.
        env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(stage.parent))
        for patch in PATCHES:
            patch_data = patch.read_bytes().replace(b"\r\n", b"\n")
            for options in (["--check"], []):
                subprocess.run(
                    ["git", "apply", *options, "-"],
                    input=patch_data, cwd=stage, env=env, check=True,
                )
        for source in stage.iterdir():
            target = output / source.name
            data = source.read_bytes()
            if not target.exists() or target.read_bytes() != data:
                target.write_bytes(data)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]).resolve())

# SPDX-License-Identifier: MIT
"""Read-only lab checks. No serial interface, deployment or restore output."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import r11_packages as p
from r11_packages import check, sha
from test_r11_packages import exercise

ORIGINAL = "e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa"
GT_ORIGINAL = "6f4a7f5e8898597216be1a9d155b5436b0c93842319bb7409f24e8ef3e4a11e4"
GT_R1 = "779cf7be0984e9e9b4373b60c76eb681345f5f0aa942e5fe5f1482ded85311ab"
# Only the two Writes images reviewed for the lab transition in #32.
WRITES = {
    1308080: "7030a8f6644ee38a29483f7d601354b07a09a82f88c0b9f2d5fd6c5d05a2cf92",
    1308128: "2c52f0eafd5ec089a11fe11a0159b4b67b71c5d0f5fe483681de0a90679a61cb",
}


def pair(a, b):
    check(a.is_file() and b.is_file() and not a.samefile(b), "two distinct dumps required")
    check(a.stat().st_size == b.stat().st_size == 1 << 25, "flash size")
    data = a.read_bytes()
    check(data == b.read_bytes(), "copies differ")
    return data


def interrupted(original, app, slot):
    # Model sector erase and prefix programming entirely in RAM. Neither
    # candidate is authorized for deployment, even on a matching layout.
    start, limit = slot
    _, end = p.extent(start, len(app), limit)
    media = bytearray(original)
    media[start:end] = b"\xff" * (end - start)
    for count in (0, 1, 4096, len(app) // 2, len(app) - 1, len(app)):
        media[start:start + count] = app[:count]
        complete = sha(media[start:start + len(app)]) == p.FILES[p.APP][1]
        check(complete == (count == len(app)), "unexpected transfer verdict")
    check(media[:start] == original[:start] and media[end:] == original[end:], "range spill")
    # Even a complete transfer may fail startup. Only rehearse undo in memory.
    media[start:limit] = original[start:limit]
    check(media == original, "slot recovery mismatch")


def rehearse(original, recent):
    start, end = p.manifest(p.UPGRADE)["slots"]["ota_1"]
    check(recent[:0x9000] == original[:0x9000] and
          recent[0xd000:0xf000] == original[0xd000:0xf000] and
          recent[0x10000:start] == original[0x10000:start], "protected region changed")
    check(any(sha(recent[start:start + size]) == digest and
              recent[start + size:p.extent(start, size, end)[1]].strip(b"\xff") == b""
              for size, digest in WRITES.items()), "unknown Writes image or sector tail")
    media = bytearray(recent)
    media[start:end] = original[start:end]
    check(media[:start] == recent[:start] and media[end:] == recent[end:] and
          media[start:end] == original[start:end], "in-memory Tulip rehearsal")


def startup(work):
    gcc = p.ROOT / ".idf/host/w64devkit/bin/gcc.exe"
    env = dict(os.environ, PATH=str(gcc.parent) + os.pathsep + os.environ["PATH"])
    exe = work / "startup.exe"
    subprocess.run([gcc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-DMODULA_TEST_NATIVE_STARTUP",
                    "-Itulip/esp32s3", "-Itools/test_esp32_platform", "-Itools/test_esp32_storage",
                    "tools/test_esp32_platform/test_platform.c", "tulip/esp32s3/native_platform.c",
                    "tulip/esp32s3/native_main.c", "-o", exe], cwd=p.ROOT, env=env, check=True)
    for case in ("success psram nvs-full nvs-version system-missing user-corrupt "
                 "ui-failure-retained ui-failure-released ui-runtime").split():
        subprocess.run([exe, "startup", case], check=True)
    for mode, count in (("missing", 8), ("writes", 6)):
        for index in range(count):
            subprocess.run([exe, mode, str(index)], check=True)
    for case in ("service-failure new invalid aborted undefined slot-mismatch valid-mismatch "
                 "boot-missing mark-failure valid state-missing state-error running-missing").split():
        subprocess.run([exe, case], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", nargs=2, type=Path, required=True)
    parser.add_argument("--gt", nargs=2, type=Path, required=True, metavar=("ORIGINAL", "RANK1"))
    parser.add_argument("--writes", type=Path, required=True)
    parser.add_argument("--recent", nargs=2, type=Path)
    args = parser.parse_args()
    check(p.esptool.__version__ == "4.14.0" and sys.version_info[:3] == (3, 11, 9), "IDF Python")
    original = pair(*args.original)
    check(sha(original) == ORIGINAL, "unrecognized Tulip original")
    for path, digest in zip(args.gt, (GT_ORIGINAL, GT_R1)):
        check(path.stat().st_size == 197 and sha(path.read_bytes()) == digest, "GT911 archive")
    check(sha(original[0x8000:0x8c00]) == p.FILES[p.TABLE][1], "layout")
    # Distinct sentinels model newer NVS, both volumes and samples, even
    # when real captures are unavailable. Never save this synthetic image.
    baseline = bytearray(original)
    for offset in (0x9000, 0x730000, 0xa30000, 0x1c60000):
        baseline[offset] ^= 1
    start, limit = p.manifest(p.UPGRADE)["slots"]["ota_1"]
    p.inspect_image(args.writes)
    image = args.writes.read_bytes()
    check(sha(image) == WRITES[1308128], "RC1 Writes required")
    _, end = p.extent(start, len(image), limit)
    baseline[start:end] = image.ljust(end - start, b"\xff")
    rehearse(original, baseline)
    for offset in (0, 0x8000, 0xd000, 0xe000, 0x10000, start, end - 1):
        baseline[offset] ^= 1
        try:
            rehearse(original, baseline)
        except ValueError:
            pass
        else:
            raise AssertionError("accepted incompatible capture")
        baseline[offset] ^= 1
    print("PASS: simulated newer data preserved, seven incompatible captures refused")
    if args.recent:
        baseline = pair(*args.recent)
        rehearse(original, baseline)
        print("PASS: recent copies and isolated OTA1 rehearsal. Shared data compatibility still pending.")
    else:
        print("SKIP: recent captures unavailable. Simulated changes only.")
    with tempfile.TemporaryDirectory(dir=p.BUILD.parent) as tmp:
        work = Path(tmp)
        for kind in p.GUIDE:
            p.verify(p.OUTPUT / kind, kind)
        # The normal build cache may now hold a newer firmware. Exercise
        # only disposable copies of the two exact reviewed packages.
        root = work / "candidate"
        for kind in p.GUIDE:
            shutil.copytree(p.OUTPUT / kind, root / kind)
        storage = p.fixture(work)
        subprocess.run([storage, "--snapshot", args.original[0]], check=True)
        if args.recent:
            subprocess.run([storage, "--snapshot", args.recent[0]], check=True)
        exercise(p, root, storage)
        for kind in p.GUIDE:
            p.verify(root / kind, kind)
        app = (root / p.UPGRADE / p.APP).read_bytes()
        for slot in p.manifest(p.UPGRADE)["slots"].values():
            interrupted(baseline, app, slot)
        startup(work)
    print("PASS: pinned archives, packages, interrupted app transfers and host startup checks")


if __name__ == "__main__":
    main()

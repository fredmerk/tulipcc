# SPDX-License-Identifier: MIT
"""Print dependency evidence from existing Modula build artifacts as TSV."""

import argparse
import csv
import json
from pathlib import Path
import re
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[2]
WINDOWS = ROOT / "tulip/windows"
ESP = ROOT / "tulip/esp32s3/build"
HOST_BIN = ROOT / ".idf/host/w64devkit/bin"
HEADER_SOURCES = {
    "tulip/windows/main.c",
    "tulip/windows/win_http.c",
    "tulip/windows/win_midi.c",
    "tulip/windows/win_midi_bridge.c",
    "tulip/shared/amy_connector.c",
    "tulip/shared/display.c",
    "tulip/shared/modtulip.c",
    "tulip/shared/desktop/unix_display.c",
    "tulip/esp32s3/main.c",
    "tulip/esp32s3/esp32s3_display.c",
    "tulip/esp32s3/network_wlan.c",
    "tulip/esp32s3/usb_host.c",
    "amy/src/i2s.c",
    "amy/src/libminiaudio-audio.c",
}
SYMBOLS = {
    "amy_start", "amy_stop", "amy_render_audio", "amy_simple_fill_buffer",
    "__bt_open", "esp_wifi_start", "i2s_channel_write", "lfs2_mount",
    "lv_init", "mp_init", "mp_sched_schedule", "mp_type_vfs_posix",
    "tud_init", "tud_task_ext", "usb_host_install", "WinHttpOpen",
    "win_midi_start",
}


def path_key(base, name):
    path = (base / name).resolve()
    if path.is_relative_to(ROOT):
        return path.relative_to(ROOT).as_posix()
    return "@external/" + path.name


def tool_output(tool, *args, cwd=ROOT):
    return subprocess.check_output([tool, *args], cwd=cwd).decode("utf-8", errors="replace")


def frozen_and_symbols(build, binary, nm):
    frozen = (build / "frozen_content.c").read_text(encoding="utf-8")
    for name in re.findall(r'^\s*"([^"\n]+\.py)\\0"', frozen, re.M):
        yield "frozen-file", binary.name, name
    for line in tool_output(nm, "--defined-only", binary).splitlines():
        name = line.rsplit(maxsplit=1)[-1] if line.strip() else ""
        if name in SYMBOLS:
            yield "defined-symbol", binary.name, name


def windows_edges(configuration):
    build = WINDOWS / f"build-standard/{configuration.lower()}/tulip/obj"
    binary = build / "tulip.exe"
    arguments = (build / "link-args.txt").read_text(encoding="utf-8").split()
    for name in arguments:
        if not name.endswith(".o"):
            continue
        obj = WINDOWS / name
        object_key = path_key(WINDOWS, name)
        yield "link-object", binary.name, object_key
        depfile = obj.with_suffix(".P")
        if not depfile.is_file():
            yield "missing-depfile", object_key, depfile.name
            continue
        rule = depfile.read_text(encoding="utf-8").replace("\\\n", " ").splitlines()[0]
        files = rule.partition(": ")[2].split()
        source = path_key(WINDOWS, files[0])
        yield "compiled-source", object_key, source
        if source in HEADER_SOURCES:
            for header in files[1:]:
                yield "compiler-header", source, path_key(WINDOWS, header)
    imports = tool_output(HOST_BIN / "objdump.exe", "-p", binary)
    for name in re.findall(r"DLL Name:\s*(\S+)", imports):
        yield "PE-import", binary.name, name
    yield from frozen_and_symbols(build, binary, HOST_BIN / "nm.exe")


def esp_edges():
    commands = json.loads((ESP / "compile_commands.json").read_text(encoding="utf-8"))
    cache = (ESP / "CMakeCache.txt").read_text(encoding="utf-8")
    ninja = re.search(r"^CMAKE_MAKE_PROGRAM:FILEPATH=(.+)$", cache, re.M)[1]
    nm = re.search(r"^CMAKE_NM:FILEPATH=(.+)$", cache, re.M)[1]
    requested = {}
    for entry in commands:
        source = path_key(ESP, entry["file"])
        output = entry["output"].replace("\\", "/")
        object_key = output.replace(ROOT.as_posix().replace(":", "_") + "/", "@repo/")
        yield "compile-command", object_key, source
        if source in HEADER_SOURCES:
            requested[output] = source
    current = None
    found = set()
    for line in tool_output(ninja, "-t", "deps", *requested, cwd=ESP).splitlines():
        match = re.match(r"^(.+): #deps .*\(VALID\)$", line)
        if match:
            current = requested.get(match[1])
            found.add(match[1])
        elif current and line.startswith("    "):
            dep = path_key(ESP, line.strip())
            if dep != current:
                yield "compiler-header", current, dep
        else:
            current = None
    for output in sorted(requested.keys() - found):
        yield "missing-ninja-deps", requested[output], output
    memory_map = (ESP / "micropython.map").read_text(encoding="utf-8", errors="replace")
    retained = memory_map.split("Linker script and memory map", 1)[1]
    for match in re.finditer(
        r"^\s*(?:\.\S+\s+)?(0x[\da-f]+)\s+(0x[\da-f]+)\s+(\S+\.a\([^\r\n]+\))\s*$",
        retained,
        re.M | re.I,
    ):
        address, size = (int(value, 16) for value in match.groups()[:2])
        if 0x3C000000 <= address < 0x70000000 and size:
            yield "mapped-archive-member", "micropython.elf", match[3]
    yield from frozen_and_symbols(ESP, ESP / "micropython.elf", nm)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("debug", "release", "esp32s3"))
    target = parser.parse_args().target
    edges = esp_edges() if target == "esp32s3" else windows_edges(target)
    writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    writer.writerow(("target", "kind", "from", "to"))
    writer.writerows((target, *edge) for edge in sorted(set(edges)))


if __name__ == "__main__":
    main()

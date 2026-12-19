# SPDX-License-Identifier: MIT
"""Build an isolated native storage archive using the R11 ESP-IDF compiler."""

import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess


ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT / "tulip/esp32s3"
BUILD = PORT / "build"
LITTLEFS = ROOT / "micropython/lib/littlefs"
AMY = ROOT / "amy/src"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--amy-hooks", action="store_true", help="include the native AMY file adapter")
    options = parser.parse_args()
    output = BUILD / ("m1-011d/native" if options.amy_hooks else "m1-011c/native")
    project = json.loads((BUILD / "project_description.json").read_text())
    cache = (BUILD / "CMakeCache.txt").read_text()
    if project["target"] != "esp32s3" or not re.search(r"^MICROPY_BOARD:[^=]+=TULIP4_R11$", cache, re.M):
        raise ValueError("Build TULIP4_R11 with Build-Tulip.ps1 first")
    # Use the recorded LittleFS sources, allowing unrelated local VM edits.
    pin = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD:micropython"], text=True).strip()
    actual = subprocess.check_output(["git", "-C", str(ROOT / "micropython"), "rev-parse", "HEAD"], text=True).strip()
    if actual != pin:
        raise ValueError("MicroPython/LittleFS checkout differs from its recorded pin")
    subprocess.run(["git", "-C", str(ROOT / "micropython"), "diff", "--quiet", "HEAD", "--", "lib/littlefs"], check=True)

    sdk = Path(project["idf_path"]).resolve()
    compiler = Path(project["c_compiler"]).resolve()
    entries = json.loads((BUILD / "compile_commands.json").read_text())
    # This is an ESP-IDF component, so its compiler flags already have no
    # MicroPython headers or definitions. Reuse the hardware configuration.
    entry = next(e for e in entries if Path(e["file"]).resolve() == sdk / "components/esp_partition/partition.c")
    args = shlex.split(entry["command"], posix=False)
    flags = [arg.replace(r'\"', '"') for arg in args[1:args.index("-o")]]
    flags += [f"-I{LITTLEFS}", "-DLFS2_MULTIVERSION", "-DLFS2_NO_MALLOC", "-DLFS2_NO_DEBUG"]
    output.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, TEMP=str(output), TMP=str(output), TMPDIR=str(output))
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH"):
        env.pop(name, None)
    env["PATH"] = str(compiler.parent) + os.pathsep + env["PATH"]

    sources = [PORT / "native_storage.c", LITTLEFS / "lfs2.c", LITTLEFS / "lfs2_util.c"]
    allowed_files = {*sources, PORT / "native_storage.h", LITTLEFS / "lfs2.h", LITTLEFS / "lfs2_util.h"}
    allowed_roots = [sdk, BUILD / "config", compiler.parent.parent]
    adapter_flags = []
    if options.amy_hooks:
        amy_pin = subprocess.check_output(["git", "-C", str(ROOT), "rev-parse", "HEAD:amy"], text=True).strip()
        amy_actual = subprocess.check_output(["git", "-C", str(ROOT / "amy"), "rev-parse", "HEAD"], text=True).strip()
        if amy_actual != amy_pin:
            raise ValueError("AMY checkout differs from its recorded pin")
        subprocess.run(["git", "-C", str(ROOT / "amy"), "diff", "--quiet", "HEAD", "--", "src"], check=True)
        adapter = PORT / "native_amy_storage.c"
        sources.append(adapter)
        allowed_files.update([adapter, PORT / "native_amy_storage.h"])
        allowed_roots.append(AMY)
        # AMY's ESP headers need the driver include directories. Reuse just
        # SDK include paths from its firmware command, without VM defines or
        # any MicroPython include paths.
        amy_entry = next(e for e in entries if Path(e["file"]).resolve() == AMY / "api.c")
        adapter_flags = [arg for arg in shlex.split(amy_entry["command"], posix=False)
                         if arg.startswith("-I") and Path(arg[2:]).resolve().is_relative_to(sdk)
                         and arg not in flags]
        adapter_flags += [f"-I{AMY}", "-DGAMMA9001"]
    objects = []
    commands = []
    nm = compiler.with_name("xtensa-esp32s3-elf-nm.exe")
    with (output / "undefined-symbols.txt").open("w") as log:
        for source in sources:
            obj = output / (source.stem + ".o")
            deps = obj.with_suffix(".d")
            source_flags = flags + adapter_flags if source.name == "native_amy_storage.c" else flags
            command = [str(compiler), *source_flags, "-MD", "-MF", str(deps), "-MT", "probe",
                       "-c", str(source), "-o", str(obj)]
            subprocess.run(command, cwd=output, env=env, check=True)
            commands.append(command)
            objects.append(str(obj))
            for item in deps.read_text().replace("\\\n", " ").split()[1:]:
                path = Path(item).resolve()
                if path not in allowed_files and not any(path.is_relative_to(root) for root in allowed_roots):
                    raise ValueError(f"Unexpected prerequisite: {path}")
            symbols = subprocess.check_output([str(nm), "-u", str(obj)], text=True)
            log.write(f"{source.name}\n{symbols}\n")
            for line in symbols.splitlines():
                symbol = line.split()[-1]
                if re.match(r"^(mp_|MP_|nlr_|qstr_|gc_)", symbol):
                    raise ValueError(f"Unexpected MicroPython symbol: {symbol}")
                if source.name == "native_storage.c" and symbol == "lfs2_format":
                    raise ValueError("Native storage must not call format")
            print(f"{source.name}: compiled; prerequisites and undefined symbols checked")

    ar = compiler.with_name("xtensa-esp32s3-elf-ar.exe")
    archive = output / "libmodula_storage.a"
    subprocess.run([str(ar), "rcs", str(archive), *objects], check=True)
    (output / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
    print(f"Built {archive} from pinned LittleFS {pin}; no firmware linked")


if __name__ == "__main__":
    main()

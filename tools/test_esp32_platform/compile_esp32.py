# SPDX-License-Identifier: MIT
"""Check the native platform object using the native R11 ESP-IDF build."""

import json
import os
from pathlib import Path
import re
import shlex
import subprocess


ROOT = Path(__file__).resolve().parents[2]
PORT = ROOT / "tulip/esp32s3"
BUILD = PORT / "build/native"
OUTPUT = BUILD / "platform-probe"


def main():
    build_hint = "Build native TULIP4_R11 with Build-Tulip.ps1 -Native first"
    cache_path = BUILD / "CMakeCache.txt"
    if not cache_path.is_file():
        raise ValueError(build_hint)

    cache = cache_path.read_text()
    if ("MODULA_NATIVE:BOOL=ON" not in cache.splitlines()
            or not re.search(r"^MICROPY_BOARD:[^=]+=TULIP4_R11$", cache, re.M)):
        raise ValueError(build_hint)
    project = json.loads((BUILD / "project_description.json").read_text())
    if project["target"] != "esp32s3" or Path(project["build_dir"]).resolve() != BUILD:
        raise ValueError(build_hint)

    sdk = Path(project["idf_path"]).resolve()
    compiler = Path(project["c_compiler"]).resolve()
    entries = json.loads((BUILD / "compile_commands.json").read_text())
    # The ESP-IDF app_update component does not depend on MicroPython.
    entry = next(e for e in entries if Path(e["file"]).resolve() == sdk / "components/app_update/esp_ota_ops.c")
    args = shlex.split(entry["command"], posix=False)
    flags = [arg.replace(r'\"', '"') for arg in args[1:args.index("-o")]]
    flags += [f"-I{sdk / 'components' / component / 'include'}" for component in
              ("esp_event", "esp_psram", "nvs_flash")]
    OUTPUT.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, TEMP=str(OUTPUT), TMP=str(OUTPUT), TMPDIR=str(OUTPUT))
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH"):
        env.pop(name, None)
    env["PATH"] = str(compiler.parent) + os.pathsep + env["PATH"]

    source = PORT / "native_platform.c"
    obj = OUTPUT / "native_platform.o"
    deps = obj.with_suffix(".d")
    command = [str(compiler), *flags, "-MD", "-MF", str(deps), "-MT", "probe",
               "-c", str(source), "-o", str(obj)]
    subprocess.run(command, cwd=OUTPUT, env=env, check=True)
    allowed_files = {source, PORT / "native_platform.h"}
    allowed_roots = (sdk, BUILD / "config", compiler.parent.parent)
    for item in deps.read_text().replace("\\\n", " ").split()[1:]:
        path = Path(item).resolve()
        if path not in allowed_files and not any(path.is_relative_to(root) for root in allowed_roots):
            raise ValueError(f"Unexpected prerequisite: {path}")

    nm = compiler.with_name("xtensa-esp32s3-elf-nm.exe")
    symbols = subprocess.check_output([str(nm), "-u", str(obj)], text=True)
    (OUTPUT / "undefined-symbols.txt").write_text(symbols)
    for line in symbols.splitlines():
        symbol = line.split()[-1]
        if re.match(r"^(mp_|MP_|nlr_|qstr_|gc_)", symbol) or symbol == "nvs_flash_erase":
            raise ValueError(f"Unexpected runtime/erase reference: {symbol}")
    (OUTPUT / "command.json").write_text(json.dumps(command, indent=2) + "\n")
    print(f"Compiled {obj}; prerequisites and symbols checked; no firmware linked")


if __name__ == "__main__":
    main()

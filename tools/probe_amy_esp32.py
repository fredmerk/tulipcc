# SPDX-License-Identifier: MIT
"""Compile the R11 AMY sources in isolation using the existing ESP-IDF build.

Run Build-Tulip.ps1 first. This probe creates objects and evidence under
tulip/esp32s3/build/m1-011g; it neither links nor runs firmware.
"""

import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tulip/esp32s3/build"
OUTPUT = BUILD / "m1-011g"
AMY = ROOT / "amy/src"
VM_SOURCES = {"amy_midi.c", "parse.c"}
PLATFORM_DEFINES = {
    "ESP_PLATFORM", "GAMMA9001", "IDF_VER", "MAKERFABS", "NDEBUG",
    "SOC_MMU_PAGE_SIZE", "SOC_XTAL_FREQ_MHZ", "STATIC", "TULIP4_R11",
    "_GLIBCXX_HAVE_POSIX_SEMAPHORE", "_GLIBCXX_USE_POSIX_SEMAPHORE",
    "_GNU_SOURCE", "_POSIX_READER_WRITER_LOCKS",
}
VM_SYMBOL = re.compile(
    r"^(mp_|MP_|qstr_|nlr_|gc_|tulip_amy_send_sysex_obj$|tulip_pcm_load_file_obj$)"
)


def run(args, **kwargs):
    return subprocess.run(args, check=True, text=True, **kwargs)


def git(*args):
    return run(["git", "-C", str(ROOT), *args], capture_output=True).stdout.strip()


def compile_flags(entry, sdk, config):
    # The documented Windows checkout path has no spaces. CMake's database
    # uses Windows paths and escaped quotes in preprocessor definitions.
    args = shlex.split(entry["command"], posix=False)
    flags = []
    for arg in args[1:args.index("-o")]:
        if arg.startswith("-I"):
            include = Path(arg[2:]).resolve()
            if include == BUILD / "config":
                flags.append(f"-I{config}")
            elif include == AMY or include.is_relative_to(sdk):
                flags.append(f"-I{include}")
        elif arg.startswith("-D"):
            if arg[2:].split("=", 1)[0] in PLATFORM_DEFINES:
                flags.append(arg.replace(r'\"', '"'))
        elif arg.startswith(("-f", "-m", "-O", "-g", "-W", "-std=")):
            flags.append(arg)
        else:
            raise ValueError(f"Unexpected compiler option: {arg}")
    return flags


def main():
    project = json.loads((BUILD / "project_description.json").read_text())
    cache = (BUILD / "CMakeCache.txt").read_text()
    if project["target"] != "esp32s3" or "MICROPY_BOARD:UNINITIALIZED=TULIP4_R11\n" not in cache:
        raise ValueError("Build TULIP4_R11 before running this probe")
    pin = git("rev-parse", "HEAD:amy")
    if git("-C", "amy", "rev-parse", "HEAD") != pin or git("-C", "amy", "status", "--porcelain", "--untracked-files=no"):
        raise ValueError("The AMY checkout must match the recorded, unmodified pin")

    sdk = Path(project["idf_path"]).resolve()
    compiler = Path(project["c_compiler"]).resolve()
    nm = compiler.with_name("xtensa-esp32s3-elf-nm.exe")
    objdump = compiler.with_name("xtensa-esp32s3-elf-objdump.exe")
    entries = [entry for entry in json.loads((BUILD / "compile_commands.json").read_text())
               if Path(entry["file"]).resolve().parent == AMY]
    if not VM_SOURCES <= {Path(entry["file"]).name for entry in entries}:
        raise ValueError("Missing AMY sources in the firmware compile database")

    config = OUTPUT / "config"
    config.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(BUILD / "config/sdkconfig.h", config / "sdkconfig.h")
    temp = OUTPUT / "tmp"
    temp.mkdir(exist_ok=True)
    env = dict(os.environ, TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
    # Exclude ambient compiler include search paths as well as the VM paths
    # removed from the compile database.
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH"):
        env.pop(name, None)
    env["PATH"] = str(compiler.parent) + os.pathsep + env["PATH"]

    identity = {
        "revision": git("rev-parse", "HEAD"),
        "dirty": bool(git("status", "--porcelain")),
        "version": (ROOT / "VERSION").read_text().strip(),
        "amy_pin": pin,
        "target": project["target"],
        "board": "TULIP4_R11",
        "idf": project["git_revision"],
        "compiler": run([str(compiler), "--version"], capture_output=True).stdout.splitlines()[0],
        "sdkconfig_sha256": hashlib.sha256((config / "sdkconfig.h").read_bytes()).hexdigest(),
    }
    (OUTPUT / "identity.json").write_text(json.dumps(identity, indent=2) + "\n")

    for profile in ("without-tulip", "native-r11"):
        directory = OUTPUT / profile
        directory.mkdir(exist_ok=True)
        commands = []
        with (directory / "undefined-symbols.txt").open("w") as undefined, \
                (directory / "sections.txt").open("w") as sections:
            for entry in entries:
                source = Path(entry["file"]).resolve()
                obj = directory / (source.stem + ".o")
                deps = obj.with_suffix(".d")
                flags = compile_flags(entry, sdk, config)
                if profile == "native-r11" and source.name not in VM_SOURCES:
                    flags.append("-DTULIP")
                args = [str(compiler), *flags, "-MD", "-MF", str(deps), "-MT", "probe",
                        "-c", str(source), "-o", str(obj)]
                print(f"{profile}: {source.name}", flush=True)
                run(args, cwd=directory, env=env)
                commands.append(args)

                # GCC -MD includes system headers. The probe can use only
                # the SDK, toolchain, copied SDK configuration and AMY.
                prerequisites = deps.read_text().replace("\\\n", " ").split()[1:]
                for item in prerequisites:
                    path = Path(item).resolve()
                    if not any(path.is_relative_to(root) for root in
                               (AMY, sdk, compiler.parent.parent, config)):
                        raise ValueError(f"Unexpected compiler prerequisite: {path}")

                symbols = run([str(nm), "-u", str(obj)], capture_output=True).stdout
                undefined.write(f"{source.name}\n{symbols}\n")
                for line in symbols.splitlines():
                    if VM_SYMBOL.match(line.split()[-1]):
                        raise ValueError(f"MicroPython reference in {source.name}: {line}")
                sections.write(run([str(objdump), "-h", str(obj)], capture_output=True).stdout)

        (directory / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")
        print(f"{profile}: {len(commands)} objects, prerequisites and symbols checked", flush=True)


if __name__ == "__main__":
    main()

# SPDX-License-Identifier: MIT
"""Compile the existing R11 LVGL engine and display sources in isolation."""

from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shlex
import subprocess


ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "tulip/esp32s3"
SHARED = ROOT / "tulip/shared"
BUILD = PORT / "build"
OUTPUT = BUILD / "m1-011f2/native"
BINDING = ROOT / "lv_binding_micropython_tulip"
LVGL = BINDING / "lvgl"
AMY = ROOT / "amy/src"
PROFILE = PORT / "native_lvgl_conf.h"
PLATFORM_DEFINES = {
    "ESP_PLATFORM", "GAMMA9001", "IDF_VER", "MAKERFABS", "NDEBUG",
    "SOC_MMU_PAGE_SIZE", "SOC_XTAL_FREQ_MHZ", "STATIC", "TULIP4_R11",
    "_GLIBCXX_HAVE_POSIX_SEMAPHORE", "_GLIBCXX_USE_POSIX_SEMAPHORE",
    "_GNU_SOURCE", "_POSIX_READER_WRITER_LOCKS",
}


def main():
    project = json.loads((BUILD / "project_description.json").read_text())
    cache = (BUILD / "CMakeCache.txt").read_text()
    if project["target"] != "esp32s3" or not re.search(r"^MICROPY_BOARD:[^=]+=TULIP4_R11$", cache, re.M):
        raise ValueError("Build TULIP4_R11 with Build-Tulip.ps1 first")

    # LVGL is tracked in the main tree. The existing configuration and engine
    # must be the recorded source, with no vendor patches in this probe.
    subprocess.run(["git", "-C", str(ROOT), "diff", "--quiet", "HEAD", "--",
                    str(BINDING / "lv_conf.h"), str(LVGL)], check=True)

    sdk = Path(project["idf_path"]).resolve()
    compiler = Path(project["c_compiler"]).resolve()
    entries = json.loads((BUILD / "compile_commands.json").read_text())
    engine_entries = [e for e in entries if Path(e["file"]).resolve().is_relative_to(LVGL / "src")]
    engine = sorted(Path(e["file"]).resolve() for e in engine_entries
                    if not Path(e["file"]).resolve().is_relative_to(LVGL / "src/stdlib/micropython"))
    expected = sorted(p for p in (LVGL / "src").rglob("*.c")
                      if not p.is_relative_to(LVGL / "src/stdlib/micropython"))
    if engine != expected:
        raise ValueError("LVGL source list differs from the existing firmware build")

    entry = next(e for e in engine_entries if Path(e["file"]).name == "lv_init.c")
    args = shlex.split(entry["command"], posix=False)
    flags = []
    # Retain the ESP compiler/SDK settings, but no VM or binding flags/paths.
    for arg in args[1:args.index("-o")]:
        if arg.startswith("-I"):
            include = Path(arg[2:]).resolve()
            if include == BUILD / "config" or include.is_relative_to(sdk):
                flags.append(f"-I{include}")
        elif arg.startswith("-D"):
            if arg[2:].split("=", 1)[0] in PLATFORM_DEFINES:
                flags.append(arg.replace(r'\"', '"'))
        elif arg.startswith(("-f", "-m", "-O", "-g", "-W", "-std=")):
            flags.append(arg)
        else:
            raise ValueError(f"Unexpected compile option: {arg}")
    # The generated Montserrat font sources include "lvgl/lvgl.h". Retain
    # their existing parent include path, with actual prerequisites checked
    # against the LVGL tree and the one shared configuration file below.
    flags += [f"-I{p}" for p in (LVGL / "src", LVGL, BINDING, PORT, SHARED, AMY)]
    flags += ["-DMODULA_NATIVE_LVGL", f"-DLV_CONF_PATH={PROFILE.as_posix()}",
              "-include", str(LVGL / "src/lv_conf_internal.h")]

    OUTPUT.mkdir(parents=True, exist_ok=True)
    temp = OUTPUT / "tmp"
    temp.mkdir(exist_ok=True)
    env = dict(os.environ, TEMP=str(temp), TMP=str(temp), TMPDIR=str(temp))
    for name in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH"):
        env.pop(name, None)
    env["PATH"] = str(compiler.parent) + os.pathsep + env["PATH"]
    macros = subprocess.check_output([str(compiler), *flags, "-dM", "-E", "-x", "c", "-"],
                                     input="", text=True, env=env)
    (OUTPUT / "configuration.txt").write_text(macros)

    allocator = PORT / "native_lvgl_alloc.c"
    display = [SHARED / name for name in ("display.c", "polyfills.c", "keyscan.c", "smallfont.c", "bigfont.c")]
    display += [PORT / name for name in ("esp32s3_display.c", "native_ui.c",
                                        "gt911_touchscreen.c", "esp_lcd_touch.c",
                                        "esp_lcd_touch_gt911.c")]
    source_paths = [(source, OUTPUT / "lvgl" / source.relative_to(LVGL / "src").with_suffix(".o"))
                    for source in engine]
    source_paths.append((allocator, OUTPUT / "lvgl/native_lvgl_alloc.o"))
    source_paths += [(source, OUTPUT / "display" / (source.stem + ".o")) for source in display]
    allowed_roots = (LVGL, sdk, BUILD / "config", compiler.parent.parent, SHARED, AMY)
    allowed_files = {PROFILE, BINDING / "lv_conf.h", allocator, *display,
                     *(PORT / name for name in ("esp32s3_display.h", "pins.h", "tasks.h",
                                                 "native_ui.h", "gt911_touchscreen.h",
                                                 "esp_lcd_touch.h", "esp_lcd_touch_gt911.h"))}

    def compile_source(pair):
        source, obj = pair
        obj.parent.mkdir(parents=True, exist_ok=True)
        deps = obj.with_suffix(".d")
        command = [str(compiler), *flags, "-MD", "-MF", str(deps), "-MT", "probe",
                   "-c", str(source), "-o", str(obj)]
        subprocess.run(command, cwd=OUTPUT, env=env, check=True)
        prerequisites = {Path(p).resolve() for p in deps.read_text().replace("\\\n", " ").split()[1:]}
        if not {PROFILE, BINDING / "lv_conf.h"} <= prerequisites:
            raise ValueError(f"Missing native LVGL configuration in {source}")
        for path in prerequisites:
            if path.is_relative_to(LVGL / "src/stdlib/micropython") or (
                path not in allowed_files and not any(path.is_relative_to(root) for root in allowed_roots)
            ):
                raise ValueError(f"Unexpected compiler prerequisite: {path}")
        print(f"Compiled {source.relative_to(ROOT)}", flush=True)
        return command

    with ThreadPoolExecutor(max_workers=8) as workers:
        commands = list(workers.map(compile_source, source_paths))
    (OUTPUT / "commands.json").write_text(json.dumps(commands, indent=2) + "\n")

    # Keep the native LVGL library and the shared display objects separate.
    archive = OUTPUT / "libmodula_lvgl.a"
    response = OUTPUT / "archive-objects.txt"
    response.write_text("\n".join(f'"{obj.as_posix()}"' for _, obj in source_paths
                                  if obj.is_relative_to(OUTPUT / "lvgl")) + "\n")
    ar = compiler.with_name("xtensa-esp32s3-elf-ar.exe")
    subprocess.run([str(ar), "rcs", str(archive), f"@{response}"], env=env, check=True)
    nm = compiler.with_name("xtensa-esp32s3-elf-nm.exe")
    symbols = subprocess.check_output([str(nm), "-A", "-u", str(archive),
                                       *(str(obj) for _, obj in source_paths if obj.is_relative_to(OUTPUT / "display"))],
                                      text=True)
    (OUTPUT / "undefined-symbols.txt").write_text(symbols)
    for line in symbols.splitlines():
        match = re.search(r"\bU\s+(\S+)$", line)
        if match and re.match(r"^(mp_|MP_|nlr_|qstr_|gc_|tulip_frame_isr$|lvgl_keyboard_read$|send_touch_to_micropython$)", match[1]):
            raise ValueError(f"Unexpected VM reference: {line}")
    alloc_symbols = subprocess.check_output([str(nm), "-u", str(OUTPUT / "lvgl/native_lvgl_alloc.o")], text=True)
    if {line.split()[-1] for line in alloc_symbols.splitlines()} != {
        "heap_caps_malloc", "heap_caps_realloc", "heap_caps_free"
    }:
        raise ValueError(f"Unexpected allocator references: {alloc_symbols}")
    size = compiler.with_name("xtensa-esp32s3-elf-size.exe")
    sizes = subprocess.check_output([str(size), "-t", str(archive),
                                     *(str(obj) for _, obj in source_paths if obj.is_relative_to(OUTPUT / "display"))],
                                    text=True)
    (OUTPUT / "object-sizes.txt").write_text(sizes)
    print(f"Compiled {len(engine)} engine sources, the native allocator and {len(display)} display/runtime sources; no firmware linked")


if __name__ == "__main__":
    main()

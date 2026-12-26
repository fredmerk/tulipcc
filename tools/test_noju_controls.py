"""Exercise the linked Windows NOJU view and owner with an offline AMY core."""

import argparse
import os
from pathlib import Path
import subprocess


ROOT = Path(__file__).resolve().parents[1]
WINDOWS = ROOT / "tulip/windows"
OUTPUT = WINDOWS / "build-standard/native"


def run(configuration):
    obj = OUTPUT / configuration / "tulip/obj"
    toolchain = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN", ROOT / ".idf/host/w64devkit/bin"))
    sdl = Path(os.environ.get("TULIP_DESKTOP_SDL", ROOT / "windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32"))
    lvgl = ROOT / "lv_binding_micropython_tulip"
    env = dict(os.environ, PATH=os.pathsep.join((str(toolchain), str(OUTPUT), os.environ["PATH"])))
    executable = obj / "test_noju_controls.exe"
    response = obj / "test_noju_controls-link.txt"
    args = (obj / "link-args.txt").read_text()
    main = (obj.relative_to(WINDOWS) / "tulip/windows/main.o").as_posix()
    if args.count(main) != 1 or args.count("-mwindows") != 1:
        raise RuntimeError("Unexpected Windows link inputs")
    response.write_text(args.replace(main, "").replace("-mwindows", ""))
    subprocess.run([
        str(toolchain / "gcc.exe"), "-std=gnu99", "-Wall", "-Wextra", "-Werror",
        "-DUNIX", "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL",
        "-DGAMMA9001", "-DLV_CONF_INCLUDE_SIMPLE", "-I../shared", "-I.",
        "-I" + str(obj / "amy_core"), "-I" + str(sdl / "include/SDL2"),
        "-I" + str(lvgl), "-I" + str(lvgl / "lvgl/src"), str(ROOT / "tools/test_noju_controls.c"),
        "@" + str(response), "-o", str(executable),
    ], cwd=WINDOWS, env=env, check=True)
    subprocess.run([str(executable)], cwd=WINDOWS, env=env, check=True, timeout=30)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("configuration", choices=("debug", "release"), default="debug", nargs="?")
    run(parser.parse_args().configuration)

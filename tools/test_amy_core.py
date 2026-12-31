"""Run checked-core fault injection against the Windows Debug build."""

import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = ROOT / "tulip/windows"
OUTPUT = Path(os.environ.get("MODULA_WINDOWS_TEST_OUTPUT", WINDOWS / "build-standard/native"))
OBJ = OUTPUT / os.environ.get("MODULA_WINDOWS_TEST_OBJECTS", "debug/tulip/obj")
CORE = OBJ / "amy_core"
GCC = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN",
                          ROOT / ".idf/host/w64devkit/bin")) / "gcc.exe"


def run():
    if not (CORE / "amy.h").is_file():
        raise RuntimeError("Build Windows Debug with Build-Desktop.ps1 first")
    test_object = OBJ / "test_amy_core.o"
    executable = OBJ / "test_amy_core.exe"
    env = dict(os.environ, PATH=os.pathsep.join(
        [str(GCC.parent), str(OUTPUT), os.environ["PATH"]]))
    subprocess.run([
        str(GCC), "-std=gnu99", "-O0", "-g", "-DUNIX", "-DTULIP_DESKTOP",
        "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL", "-DAMY_NO_BUILTIN_PCM",
        "-D__USE_MINGW_ANSI_STDIO=1", "-I" + str(CORE), "-I../shared",
        "-c", str(ROOT / "tools/test_amy_core.c"), "-o", str(test_object),
    ], cwd=WINDOWS, env=env, check=True)

    args = (OBJ / "link-args.txt").read_text()
    main = (OBJ.relative_to(WINDOWS) / "tulip/windows/main.o").as_posix()
    if args.count(main) != 1 or args.count("-mwindows") != 1:
        raise RuntimeError("Unexpected Windows Debug link inputs")
    args = args.replace(main, '"' + test_object.as_posix() + '"').replace("-mwindows", "")
    symbols = ["malloc", "free", "__imp_InitializeCriticalSectionAndSpinCount",
               "__imp_DeleteCriticalSection", "amy_platform_init", "run_midi",
               "miniaudio_start", "transfer_init", "amy_event_to_deltas_queue"]
    args += " " + " ".join("-Wl,--wrap=" + symbol for symbol in symbols)
    response = OBJ / "test-amy-core-link-args.txt"
    response.write_text(args)
    subprocess.run([str(GCC), "-o", str(executable), "@" + str(response)],
                   cwd=WINDOWS, env=env, check=True)
    subprocess.run([str(executable)], cwd=WINDOWS, env=env, check=True)


if __name__ == "__main__":
    run()

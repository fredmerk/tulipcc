"""Exercise the Windows build-local Miniaudio glue with device API stubs."""

import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
OBJ = ROOT / "tulip/windows/build-standard/native/debug/tulip/obj"
GCC = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN", ROOT / ".idf/host/w64devkit/bin")) / "gcc.exe"


def run():
    patched_source = OBJ / "win_miniaudio.c"
    if not patched_source.is_file():
        raise RuntimeError("Build Windows Debug with Build-Desktop.ps1 first")

    # Keep the pinned API declarations and every line of the glue. Supply the
    # device API from the harness instead of linking the driver implementation.
    source = patched_source.read_text(encoding="utf-8")
    implementation = "#define MINIAUDIO_IMPLEMENTATION\n"
    if source.count(implementation) != 2:
        raise RuntimeError("Unexpected Miniaudio implementation directives in the patched source")
    (OBJ / "win_miniaudio_lifecycle_glue.c").write_text(source.replace(implementation, ""), encoding="utf-8")
    exe = OBJ / "test_windows_miniaudio_lifecycle.exe"
    env = dict(os.environ, PATH=str(GCC.parent.resolve()) + os.pathsep + os.environ["PATH"])
    subprocess.run([
        str(GCC.resolve()), "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
        "-DUNIX", "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL", "-DAMY_NO_BUILTIN_PCM",
        "-I" + str(ROOT / "tulip/windows"), "-I" + str(OBJ), "-I" + str(OBJ / "amy_core"), str(ROOT / "tools/test_windows_miniaudio_lifecycle.c"),
        "-Wl,--wrap=free", "-Wl,--wrap=__imp_CreateThread", "-o", str(exe),
    ], env=env, check=True)
    subprocess.run([str(exe)], env=env, check=True, timeout=10)


if __name__ == "__main__":
    run()

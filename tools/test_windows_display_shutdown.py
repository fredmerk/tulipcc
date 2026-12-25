"""Test native shutdown with a queued SDL quit and an injected texture error."""

import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = ROOT / "tulip/windows"
NATIVE = WINDOWS / "build-standard/native"
LINK_ARGS = NATIVE / "debug/tulip/obj/link-args.txt"
OUT = ROOT / ".idf/windows-quick-win/display-shutdown"
SDL_LAYOUT = Path("_sdl/SDL2-2.30.9/x86_64-w64-mingw32")


def run():
    if not LINK_ARGS.is_file():
        raise RuntimeError("Build Windows Debug with Build-Desktop.ps1 first")
    gcc = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN", ROOT / ".idf/host/w64devkit/bin")) / "gcc.exe"
    sdl = Path(os.environ.get("TULIP_DESKTOP_SDL", ROOT / "windows" / SDL_LAYOUT))
    if not sdl.is_dir() and "TULIP_DESKTOP_SDL" not in os.environ:
        sdl = WINDOWS / SDL_LAYOUT

    OUT.mkdir(parents=True, exist_ok=True)
    shutil.copy2(NATIVE / "SDL2.dll", OUT)
    exe = OUT / "test_display_shutdown.exe"
    env = dict(os.environ, PATH=str(gcc.parent.resolve()) + os.pathsep + os.environ["PATH"])
    symbols = ("SDL_LockTexture", "miniaudio_start", "miniaudio_stop", "amy_stop", "display_teardown")
    subprocess.run([
        str(gcc.resolve()), "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DGAMMA9001",
        "-I" + str(LINK_ARGS.parent / "amy_core"),
        "-I" + str((sdl / "include/SDL2").resolve()),
        str(ROOT / "tools/test_windows_display_shutdown.c"), "@" + str(LINK_ARGS),
        *("-Wl,--wrap=" + symbol for symbol in symbols), "-o", str(exe),
    ], cwd=WINDOWS, env=env, check=True)

    for fault in (False, True):
        env.pop("MODULA_TEST_TEXTURE_LOCK_FAILURE", None)
        if fault:
            env["MODULA_TEST_TEXTURE_LOCK_FAILURE"] = "1"
        result = subprocess.run([str(exe), "--native-midi-test"], cwd=OUT, env=env,
                                capture_output=True, timeout=15)
        output = result.stdout + result.stderr
        assert result.returncode == int(fault), output
        assert (b"Cannot lock display texture: injected texture lock failure" in result.stderr) == fault, output
        offset = 0
        for marker in (b"Native MIDI ready", b"Native instrument unloaded (channel 1 voices 0)",
                       b"Audio teardown complete", b"Native LVGL stopped", b"Display teardown complete"):
            assert marker in result.stdout[offset:], output
            offset = result.stdout.index(marker, offset) + len(marker)
        print(f"{'Texture-lock fault' if fault else 'SDL quit'}: exit {result.returncode}, teardown verified")


if __name__ == "__main__":
    run()

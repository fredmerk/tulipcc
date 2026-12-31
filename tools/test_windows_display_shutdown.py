"""Test Windows readiness and shutdown with controlled, device-free faults."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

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
    symbols = ("native_preset_store", "win_noju_started", "win_noju_stop",
               "SDL_LockTexture", "miniaudio_start", "miniaudio_stop", "amy_stop", "display_teardown",
               "native_lvgl_init", "modula_module_activate", "modula_module_unload", "__imp_SetEvent",
               "__imp_MsgWaitForMultipleObjectsEx", "__imp_midiOutOpen", "__imp_midiOutShortMsg",
               "__imp_midiOutReset", "__imp_midiOutClose", "__imp_CloseHandle", "__imp_Sleep")
    subprocess.run([
        str(gcc.resolve()), "-std=c11", "-Wall", "-Wextra", "-Werror",
        "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DAMY_NO_BUILTIN_PCM",
        "-I.", "-I../shared", "-I" + str(LINK_ARGS.parent / "amy_core"),
        "-I" + str((sdl / "include/SDL2").resolve()),
        str(ROOT / "tools/test_windows_display_shutdown.c"), "@" + str(LINK_ARGS),
        *("-Wl,--wrap=" + symbol for symbol in symbols), "-o", str(exe),
    ], cwd=WINDOWS, env=env, check=True)

    cases = (
        ("preset-stall", True, b"Preset storage shutdown unconfirmed"),
        ("settings-stall", True, b"Preset storage shutdown unconfirmed"),
        ("normal", True, b""),
        ("output-only", True, b""),
        ("default-capture", True, b""),
        ("indexed-capture", True, b""),
        ("texture-fault", True, b"Cannot lock display texture: injected texture lock failure"),
        ("delayed-readiness", True, b""),
        ("quit-startup", False, b""),
        ("late-readiness", False, b""),
        ("cancel-then-corrupt", False, b"Unable to start native instrument"),
        ("cancel-then-rollback-fault", False, b"Unable to roll back native instrument"),
        ("fatal-then-cancel", False, b"Unable to start native instrument"),
        ("startup-timeout", False, b"Native audio startup timed out"),
        ("shutdown-timeout", True, b"Native audio shutdown unconfirmed"),
        ("stop-signal-failure", True, b"Unable to signal native audio stop event"),
        ("midi-quit-startup", False, b""),
        ("midi-startup-timeout", False, b"MIDI startup timed out"),
        ("midi-shutdown-timeout", True, b"MIDI shutdown unconfirmed"),
        ("midi-retention-wait-failure", True, b"Unable to confirm MIDI session release"),
    )
    for name, ready, error in cases:
        env["MODULA_TEST_WINDOWS_LIFECYCLE"] = name
        started = time.monotonic()
        command = [str(exe), "--native-midi-test"]
        if name == "output-only":
            command += ["-d", "7"]
        if name == "default-capture":
            command += ["-C", "-1"]
        if name == "indexed-capture":
            command += ["-C", "4", "-d", "7"]
        if name.startswith("midi-"):
            command += ["--midi-out", "0"]
        stalled = name in ("preset-stall", "settings-stall")
        if stalled:
            command = [str(exe), "--native-midi", "--midi-out", "0"]
        with tempfile.TemporaryDirectory() as bank:
            result = subprocess.run(command, cwd=OUT, env=dict(env, MODULA_TEST_BANK=bank),
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
        elapsed = time.monotonic() - started
        output = result.stdout
        (OUT / f"{name}.log").write_bytes(output)
        retained = name == "midi-retention-wait-failure"
        assert result.returncode == (77 if retained else int(bool(error))), output
        assert (b"Native MIDI ready" in output) == ready, output
        if error:
            assert error in output, output
        if not ready:
            assert b"Native instrument noju active" not in output and b"Native MIDI Note On" not in output, output

        markers = [b"Held and sustained PCM audible"] if stalled else []
        if name == "delayed-readiness":
            markers.append(b"Delayed audio backend ready")
        if ready:
            markers.append(b"Native MIDI ready")
        if name in ("quit-startup", "late-readiness", "cancel-then-corrupt",
                    "cancel-then-rollback-fault", "fatal-then-cancel", "midi-quit-startup"):
            assert b"Native audio startup timed out" not in output, output
            markers.append(b"Startup close acknowledged before the owner returned")
        if name == "startup-timeout":
            markers.extend((error, b"Startup timeout requested stop before the owner returned"))
        if stalled:
            markers.extend((b"Shutdown before drain: 0/6",
                            error, b"Silent through storage timeout", b"Worker joined and durable Save verified",
                            b"Retained instrument unloaded"))
            if name == "settings-stall":
                assert output.count(b"Durable Omni verified after settings stall") == 1, output
            for item in (b"Worker joined", b"Retained instrument unloaded", b"Audio teardown complete",
                         b"Display teardown complete", error):
                assert output.count(item) == 1, output
        elif ready or name == "late-readiness":
            markers.append(b"Native instrument unloaded (channel 1 voices 0)")
        if name == "shutdown-timeout":
            markers.extend((b"Holding audio owner inside teardown", error))
        if name == "midi-startup-timeout":
            markers.extend((error, b"MIDI startup timeout requested stop before the driver returned"))
        if not name.startswith("midi-") or ready:
            markers.append(b"Audio teardown complete")
        if name == "midi-shutdown-timeout":
            markers.extend((b"Holding MIDI worker inside port close", error))
        if name.startswith("midi-") or stalled:
            markers.append(b"MIDI port closed")
        if retained:
            assert b"Display teardown complete" not in output, output
            markers.extend((error, b"Three retained wait failures each requested a sleep fallback"))
        else:
            if not stalled:
                markers.append(b"Native LVGL stopped")
            markers.append(b"Display teardown complete")
        offset = 0
        for marker in markers:
            assert marker in output[offset:], output
            offset = output.index(marker, offset) + len(marker)
        verified = "retention backoff verified" if retained else "teardown verified"
        print(f"{name}: exit {result.returncode} in {elapsed * 1000:.0f} ms, {verified}")


if __name__ == "__main__":
    run()

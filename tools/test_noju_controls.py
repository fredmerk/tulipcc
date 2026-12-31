"""Exercise the linked Windows NOJU view and owner with an offline AMY core."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
WINDOWS = ROOT / "tulip/windows"
OUTPUT = Path(os.environ.get("MODULA_WINDOWS_TEST_OUTPUT", WINDOWS / "build-standard/native"))


def run_with_evidence(command, markers, **kwargs):
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=30, **kwargs)
    sys.stdout.buffer.write(result.stdout)
    sys.stdout.buffer.flush()
    result.check_returncode()
    lines = result.stdout.splitlines()
    for marker in markers:
        if lines.count(marker) != 1:
            raise RuntimeError(f"Expected exactly one {marker.decode()!r} from {command}")
    return lines


def check_trs_stop(lines):
    """Check one continuous capture. Gesture, cabling and silence need an observer."""
    stages = (
        rb"Play exit reason=hold-stop ui=0 panel=0 touch=0 audio=0 recovery=0 hold=1 "
        rb"moves_merged=[0-9]+ touch_overflows=0 touch_resets=0",
        rb"Play TRS wakes=[1-9][0-9]* fifo=0 ring=0 queue=0 frame=0 parity=0 break=0 read=0 flush=0 other=0",
        rb"Play MIDI messages=[1-9][0-9]* overflows=0 errors=0 disconnects=0",
        rb"Play end audio=1 usb=1 first_fault=0 trs=1 main_stack_free=[0-9]+ internal_heap_low=[0-9]+",
        rb"Play platform shutdown result=0",
    )
    records = [line for line in lines if line.startswith(b"Play ")]
    if len(records) != len(stages) or any(not re.fullmatch(p, line) for p, line in zip(stages, records)):
        raise ValueError("Missing, repeated, out-of-order or faulted TRS stop evidence")
    first = lines.index(records[0])
    if any(line.startswith((b"rst:", b"ESP-ROM:", b"Modula platform")) for line in lines[first:]):
        raise ValueError("Restart during or after shutdown")


def run(configuration):
    obj = OUTPUT / os.environ.get("MODULA_WINDOWS_TEST_OBJECTS", f"{configuration}/tulip/obj")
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
    compile_command = [
        str(toolchain / "gcc.exe"), "-std=gnu99", "-Wall", "-Wextra", "-Werror",
        "-DUNIX", "-DTULIP_DESKTOP", "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL",
        "-DAMY_NO_BUILTIN_PCM", "-DLV_CONF_INCLUDE_SIMPLE", "-I../shared", "-I.",
        "-I" + str(obj / "amy_core"), "-I" + str(sdl / "include/SDL2"),
        "-I" + str(lvgl), "-I" + str(lvgl / "lvgl/src"),
    ]
    if configuration == "debug":
        for mode in ("GESTURE", "VOLATILE", "WRITES"):
            play = obj / f"test_play_{mode}.exe"
            flags = (["-DMODULA_PLAY_VOLATILE", "-DNOJU_SOUND_TRIAL"] if mode == "GESTURE"
                     else ["-DMODULA_PLAY_" + mode])
            subprocess.run([*compile_command, *flags,
                            "-I../../tools/test_esp32_midi", "-I../../tools/test_esp32_platform",
                            "-I../esp32s3", "-idirafter", "../../tools/test_esp32_amy",
                            "../../tools/test_esp32_midi/test_play.c",
                            "../../tools/test_esp32_midi/play_touch.c",
                            "../esp32s3/native_midi_ingress.c", "@" + str(response), "-o", str(play)],
                           cwd=WINDOWS, env=env, check=True)
            if mode == "GESTURE":
                run_with_evidence([str(play), "gesture"],
                                  [b"PASS: USB trigger, six voices, timed sweeps and release"],
                                  cwd=WINDOWS, env=env)
                continue
            run_with_evidence([str(play)], (
                b"PASS: R11 USB, bounded owner, PCM fences, storage and retained cleanup",
            ), cwd=WINDOWS, env=env)
            if mode == "WRITES":
                with tempfile.TemporaryDirectory() as directory:
                    record = str(Path(directory) / "midi-v1.bin")
                    for case in ("blank", "legacy", "early", "late", "error", "cancel",
                                 "none", "rejected", "trs", "switch"):
                        run_with_evidence([str(play), case, record], [b"PASS: R11 MIDI preference boot"],
                                          cwd=WINDOWS, env=env)
            for case, marker in (("pointer", b"PASS: pointer navigation"),
                                 ("menu", b"PASS: MIDI menu refresh, active, rejection, acknowledgement and late reply"),
                                 ("serial", b"PASS: TRS framing, six voices, faults, switching, silence and restart"),
                                 ("no_uart", b"PASS: TRS unavailable, explicit USB only")):
                markers = [marker]
                if case == "pointer":
                    markers.append(b"PASS: TRS programs 0-127 and titles 001-128")
                run_with_evidence([str(play), case], markers, cwd=WINDOWS, env=env)
            run_with_evidence([str(play), "ui_fault"], (
                b"PASS: UI fault",
                b"Play exit reason=ui-fault ui=-1 panel=0 touch=0 audio=0 recovery=0 hold=0 "
                b"moves_merged=0 touch_overflows=0 touch_resets=0",
            ), cwd=WINDOWS, env=env)
            failures = {"release": "interface_release result=0xffffffff",
                        "missing": "drain_events result=0x107",
                        "uninstall": "uninstall result=0x103", "task_wait": "task_wait result=0x107"}
            for case in ("empty", "transfer", "before", "during", "deferred", "grouped",
                         "trs", "trs_delete", *failures):
                markers = [b"PASS: Hold STOP"]
                if case in failures:
                    markers.append(("Play USB failure step=" + failures[case]).encode())
                lines = run_with_evidence([str(play), case], markers, cwd=WINDOWS, env=env)
                if case == "trs":
                    check_trs_stop(lines)
    subprocess.run([*compile_command, str(ROOT / "tools/test_noju_controls.c"),
                    "-Wl,--wrap=malloc,--wrap=lv_malloc_core,--wrap=lv_realloc_core,--wrap=lv_free_core",
                    "@" + str(response), "-o", str(executable)], cwd=WINDOWS, env=env, check=True)
    run_with_evidence([str(executable)], (
        b"PASS: RGB332 bounds, transparency and keyboard navigation",
        b"PASS: NO-JU and NO-55 RGB332, PANIC touch, MIDI pulses, losses and review",
        b"PASS: PANIC during blocked Save",
        b"PASS: MIDI settings coalesce across stalled storage, Save, Program Change, Revert and PANIC",
        b"PASS: asynchronous Save, edited reference, MIDI switch, retained stop and restart",
        b"PASS: circular 128 slots, numeric and duplicate name lookup",
        b"PASS: Windows programs 0-127 and titles 001-128",
        b"PASS: previous slot, name and parameters preserved across Save and restart",
        b"PASS: Save completion survives MIDI before LVGL read",
        b"PASS: unified selector, named Save and MIDI programs",
        b"PASS: user preset save, reset, selection and Windows storage",
        b"PASS: MIDI popup, active and unavailable status, and pointer refresh",
        b"PASS: MIDI channels 1-16, Omni, acknowledgement, rapid changes, held notes and sustain cleanup",
        b"PASS: live pitch, waveform dependencies and ADSR on sustained voices",
        b"PASS: Noise slider release to zero after four render refusals",
        b"PASS: Noise CC2 latest target, four render refusals, zero and recall fence",
        b"PASS: 25 widgets, preset readback/recall, six held voices, rejected edits and final convergence",
    ), cwd=WINDOWS, env=env)

    win_midi = (obj.relative_to(WINDOWS) / "tulip/windows/win_midi.o").as_posix()
    if args.count(win_midi) != 1:
        raise RuntimeError("Unexpected WinMM link input")
    # The harness compiles win_midi.c with deterministic WinMM calls and
    # links the real MIDI bridge and AMY from the original build.
    midi_response = obj / "test_win_midi_render-link.txt"
    midi_response.write_text(response.read_text().replace(win_midi, ""))
    midi_executable = obj / "test_win_midi_render.exe"
    subprocess.run([*compile_command, "-DWIN_MIDI_RENDER_TEST", str(ROOT / "tools/test_win_midi.c"),
                    "@" + str(midi_response), "-o", str(midi_executable)], cwd=WINDOWS, env=env, check=True)
    for mode, marker in (
        ("--panic-fence", b"PASS: PANIC queued, in flight, stalled WinMM, new input and removal"),
        ("--input-change-audio", b"PASS: MIDI popup selection, pending and active readback, rejection and failure, and PCM release"),
        ("--combined-midi-load", b"PASS: combined port and channel changes, repeated assignments, queue continuity, disconnect and restart"),
        ("--loss-release-during-failed-cleanup", b"PASS: confirmed input loss releases PCM before blocked reset or unconfirmed close"),
    ):
        completion = f"PASS: WinMM scenario {mode}".encode()
        lines = run_with_evidence([str(midi_executable), mode], (completion, marker),
                                  cwd=WINDOWS, env=env)
        if [line for line in lines if line.startswith(b"PASS: WinMM scenario ")] != [completion]:
            raise RuntimeError(f"Unexpected WinMM completion records for {mode}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("configuration", choices=("debug", "release"), default="debug", nargs="?")
    parser.add_argument("--stop-log", type=Path, help="Only inspect one private UART capture offline")
    args = parser.parse_args()
    if args.stop_log:
        check_trs_stop(args.stop_log.read_bytes().splitlines())
        print("PASS: shutdown log only, physical observations still required")
    else:
        run(args.configuration)

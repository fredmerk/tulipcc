# SPDX-License-Identifier: MIT
"""Run after Build-Desktop. Use --baseline only against pre-fix objects."""
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
WINDOWS = ROOT / "tulip/windows"
NATIVE = WINDOWS / "build-standard/native"
GCC = Path(os.environ.get("TULIP_DESKTOP_TOOLCHAIN", ROOT / ".idf/host/w64devkit/bin"))
SDL = Path(os.environ.get("TULIP_DESKTOP_SDL", ROOT / "windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32"))
config = sys.argv[1]
assert config in ("release", "debug")
obj = NATIVE / config / "tulip/obj"
args = (obj / "link-args.txt").read_text()
glue = (obj.relative_to(WINDOWS) / "win_miniaudio.o").as_posix()
assert args.count(glue) == 1
symbols = ("miniaudio_start", "miniaudio_stop", "win_midi_has_rx_wake",
           "win_midi_wait_control", "win_noju_stop", "SDL_ShowSimpleMessageBox")
env = dict(os.environ, PATH=os.pathsep.join([str(GCC), str(NATIVE), os.environ["PATH"]]))
with tempfile.TemporaryDirectory() as d:
    link = Path(d) / "link.txt"
    link.write_text(args.replace(glue,"").replace("-mwindows",""))
    exe = Path(d) / "loss.exe"
    subprocess.run([str(GCC / "gcc.exe"), "-std=gnu99", "-O1", "-DUNIX", "-DTULIP_DESKTOP",
                    "-DTULIP_WINDOWS_PORT", "-DMODULA_NATIVE_LVGL", "-DAMY_NO_BUILTIN_PCM",
                    "-I.", "-I../shared", "-I"+str(obj), "-I"+str(obj/"amy_core"),
                    "-I"+str(SDL/"include/SDL2"), str(ROOT/"tools/test_windows_audio_loss.c"),
                    "@"+str(link), *("-Wl,--wrap="+s for s in symbols), "-lpsapi", "-o",str(exe)],
                   cwd=WINDOWS,env=env,check=True)
    baseline = "--baseline" in sys.argv
    cases = ["normal", "slow", "return", "lost"]
    if not baseline:
        cases += ["trickle", "idle-loss", "late", "close", "quiet", "normal"]
    for case in cases:
        proc = subprocess.run([str(exe)], cwd=d, env=dict(env, AUDIO_CASE=case),
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
        output = proc.stdout.decode(errors="replace")
        print(case, proc.returncode, output, flush=True)
        failed = not baseline and case in ("return", "lost", "trickle", "idle-loss", "late")
        assert proc.returncode == int(failed) and "Device stopped" in output
        assert ("Visible error requested" in output) == failed
        assert ("Late callback silent" in output) == failed
        assert ("Audio output stalled" in output) == failed
        stats = [dict(re.findall(r"(\w+)=(\d+)", line)) for line in output.splitlines()
                 if line.startswith("case=")]
        assert stats
        last = stats[-1]
        if not baseline:
            assert last["queue"] == "0" and last["free"] == last["pool"]
        if case in ("normal", "slow", "quiet"):
            assert int(last["ticks"]) == 256 and int(last["peak"]) < 4096
            assert int(last["blocks"]) == (32 if case == "slow" else 256)
            assert last["consumed"] == last["added"]
        if case in ("return", "lost"):
            if baseline:
                assert int(last["peak"]) >= (30000 if case == "lost" else 16000)
            else:
                assert int(last["peak"]) < 5000 and int(last["ticks"]) < 40
        if case in ("trickle", "idle-loss", "late"):
            assert 500 <= int(last["elapsed"]) < 2000 and int(last["peak"]) < 4096
        if case == "close":
            assert last["ticks"] == "4"
        print("PASS", config, case, flush=True)

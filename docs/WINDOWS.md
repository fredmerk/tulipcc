# Native Windows foundation

`ROADMAP.md` is the active plan. The standard Windows simulator retains MicroPython. The native LVGL target builds from C without the MicroPython runtime or build rules. M1-001 removed runtime C compilation, and M1-003 removed embedded ULab. No WSL, Docker, global environment edits, release or flash
is needed for this build. The executable retains its historical `tulip.exe` name.

## Prerequisites

Use a short checkout path without spaces (for example `C:\work\modula`). The
current Make response files support Windows command length limits, but paths
containing spaces have not been validated. Use PowerShell 5.1, Git for Windows
(Git Bash at `C:\Program Files\Git`), and these baseline inputs:

| Input | Recorded version / location |
| --- | --- |
| Portable w64devkit | 2.4.0, GCC 15.2.0, Make 4.4.1; `.idf/host/w64devkit/bin` |
| CPython | 3.11.9; `python.exe` on process PATH or `-Python` |
| NumPy for AMY sample generation | 2.4.6 in that Python environment |
| SDL2 MinGW development package | 2.30.9, x86_64-w64-mingw32; `windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32` |

Tool download provenance and the w64devkit archive hash are recorded in
[the workspace setup guide](../.vscode/README-esp-idf.md). Preserve supplied
licenses and notices. No new third-party package is introduced by M0. Review
provenance before acquiring replacement tools; this guide does not authorize
dependency updates or redistribution. Existing asset/license release gates in
[the audit](audit/LICENSE_AUDIT.md) still apply.

In a **new checkout**, initialize the recorded submodule commits:

```powershell
git submodule update --init --recursive
git submodule status --recursive
```

Do not use `--remote`. In an existing checkout, inspect and preserve all local
submodule changes before initialization. The standard build checks all recursive pins; the native LVGL build checks AMY and its recursive pins. Both refuse
missing/mismatched required submodules. Neither fetches, resets, or runs the historical
bootstrap that patches MicroPython for Apple Clang. Existing bootstrap changes
are preserved and make the build identity dirty. Gitlinks are the dependency
lock; the recursive list is captured with test evidence.

For the standard build, GCC 15 diagnoses intentionally fixed-width register-name tables in the pinned
`mpy-cross` source as `unterminated-string-initialization`. The Windows wrapper
passes `CFLAGS_EXTRA=-Wno-error=unterminated-string-initialization` for this host
tool only: the warning stays visible, other `-Werror` checks remain enabled,
and no submodule patch is required. A fresh build using the pinned, unmodified
Makefile was tested with this setting.

## Build and run

From the repository root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Run
```

`-Run` launches the last successful build without recompiling. To build and then
launch, use `.vscode/Simulate-Tulip.ps1`. Both wrappers accept `-ToolchainBin`,
`-SdlRoot`, and `-Python`; equivalent overrides are `TULIP_DESKTOP_TOOLCHAIN`,
`TULIP_DESKTOP_SDL`, and `TULIP_DESKTOP_PYTHON`. No machine/user environment is
modified, and temporary process environment changes are restored on return.

Debug (`-O0 -g`) and Release (`-Os -DNDEBUG`, with symbols retained) have separate
object trees under `tulip/windows/build-standard/debug` and `release`. To force
a clean rebuild, rename the relevant configuration directory while no build is
running. Runtime user data are outside those directories and should be preserved.
When upgrading a build directory from before M1-003, rebuild both
configurations from fresh object trees. Older generated MicroPython files
can still register the removed ULab module.
The last successful build is copied to `build-standard/tulip.exe`, together with
SDL2.dll and `build_identity.json`. Do not redistribute this directory as a
release without resolving the audit gates and obtaining approval.

Runtime data are isolated at `build-standard/data/Documents/tulipcc`; startup
refreshes `sys` from the repository and preserves `user`. HOME is set only in
the launched child's environment. `--console` opens an optional debug console.

### Native LVGL

Build and launch the Windows simulator with native LVGL from the repository root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -NativeLvgl
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -NativeLvgl -Run
```

Add `-Configuration Release` to build Release. This configuration uses
`tulip/windows/build-standard/native/tulip.exe` and has its own build identity.
The native build uses AMY, SDL2, LVGL C sources and the Modula C runtime.
CPython 3.11.9 and NumPy 2.4.6 were validated from a fresh checkout. NumPy
is needed when the generated AMY drum source is absent.
It skips MicroPython QSTR generation and `mpy-cross`. When moving from the
pre-M1-010A native build, rename both native configuration directories
(`build-standard/native/debug` and `release`) before rebuilding so the
previous VM objects and generated headers are archived separately.
Host Python still generates the build identity and AMY assets as needed.
It starts the LVGL screen by default and accepts the M1-005 audio and MIDI
options. Use `--midi-in N` to play from a WinMM input device. The slider controls
AMY's master bus volume, and the button restores it to 100%. Close the SDL window
or press Ctrl-C in an attached console to exit.

The standard build provides the Python launcher and bindings. Build both
configurations before running `python tools/test_windows.py` to exercise the
Python and native LVGL paths in the same run.

## Identification and validation

```powershell
python -c "import subprocess; print(subprocess.check_output(['tulip/windows/build-standard/tulip.exe','--build-info']).decode())"
python tools/test_windows.py
```

`--build-info` prints JSON without initializing audio, video or Python. It embeds
VERSION, full Git revision, dirty state (including submodules and untracked
non-ignored files), target and configuration. It is generated on each Make
invocation and changes the compiled object only when identity changes. Build
from a Git checkout; missing Git identity is an error, not a guessed version.
Ignored generated files/tool binaries are not covered by the dirty bit: retain
tool versions, hashes and build logs for reproducibility. This is not a claim
of bit-identical binaries across machines.

The smoke suite uses a separate `build-standard/m0-test-home`, opens real SDL
windows, initializes audio, tests module imports, script exit codes, screenshots,
resize and repeated WM_CLOSE shutdown with stdin held open. It can emit sound.
It does not certify perceptual audio quality, MIDI hardware or audio deadlines.
Tests select playback/capture index 0 by default; use process environment
`M0_PLAYBACK_DEVICE` and `M0_CAPTURE_DEVICE` to select different indices, or `-1`
for the system defaults. Enumerate devices with `tulip.exe -l` first. The suite
also sends a keyboard command directly to its own SDL window and checks output.

Manual acceptance still requires keyboard editing/paste, mouse/touch controls,
instrument playback, device switching, sustained audio without dropouts, and
closing during active playback. Record device names and exact build identity.
The simulator uses WinMM for short MIDI messages. Pass `--midi-list` to list
ports and select one input and/or output with `--midi-in N` and
`--midi-out N`. Ports are opt-in, and WinMM indices can change when devices
are connected. `tulip.midi_in()` reads messages and `tulip.midi_out(bytes(...))`
sends a complete short message. SysEx and device hotplug are outside this
backend. Shutdown prints queue drops, calls accepted by the output driver,
and WinMM errors when a port is selected.

Native callers can enumerate ports with `win_midi_device_count()` and
`win_midi_device_name()`. Names are UTF-8 and indices are direction-specific.
One worker owns the WinMM handles for the active session. Start and stop
are serialized control operations. Stop signals and joins the worker before
returning. Public send and receive use fixed queues and try-locks. Both queues
drop new messages when full. Output also drops on contention. The input
worker waits for the short receive-side copy to finish before enqueueing.
Queued messages remain in FIFO order.
Quiesce producers before switching ports when their events belong to the
old session.

For the optional hardware smoke test, set `M0_MIDI_IN` and `M0_MIDI_OUT` to
the desired indices before running `python tools/test_windows.py`. The
suite keeps those ports open during the repeated window-close check and
sends Note On, Note Off, CC, Pitch Bend, Program Change and MIDI Clock.
The channel messages use channel 16. Driver counters verify submission.
To verify delivery, observe those messages with
a receiving device or route them through a physical loopback to MIDI input.

To run the MIDI queue tests without audio or physical MIDI hardware, add the
workspace GCC directory to the current process PATH and run from the root:

```powershell
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c -o .idf/m0/test_win_midi.exe -lwinmm -luser32
& ./.idf/m0/test_win_midi.exe
```

For sustained render measurements use
`python tools/test_windows_audio.py --seconds 180 --playback 0 --capture 0`.
This plays eight quiet oscillators and records AMY clock progress. The pinned
Windows audio path does not collect AMY render-load or overload telemetry.
Endpoint indices come from `tulip.exe -l`.
To make an independent clean build, use a separate Git checkout at the desired
revision with all pinned submodules initialized and the same portable tool
versions. Pass `-ToolchainBin`, `-SdlRoot` and `-Python` to reuse approved tool
installations. The checkout generates its own host compiler and AMY data.

Results and remaining limitations are recorded in [M0 results](M0_RESULTS.md).

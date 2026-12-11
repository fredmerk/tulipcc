# Native Windows foundation

`ROADMAP.md` is the active plan. M0 retains MicroPython, TinyCC and existing
dependency revisions. No WSL, Docker, global environment edits, release or flash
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
submodule changes before initialization. The build checks pins and refuses
missing/mismatched submodules; it does not fetch, reset, or run the historical
bootstrap that patches MicroPython for Apple Clang. Existing bootstrap changes
are preserved and make the build identity dirty. Gitlinks are the dependency
lock; the recursive list is captured with test evidence.

GCC 15 diagnoses intentionally fixed-width register-name tables in the pinned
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
The last successful build is copied to `build-standard/tulip.exe`, together with
SDL2.dll and `build_identity.json`. Do not redistribute this directory as a
release without resolving the audit gates and obtaining approval.

Runtime data are isolated at `build-standard/data/Documents/tulipcc`; startup
refreshes `sys` from the repository and preserves `user`. HOME is set only in
the launched child's environment. `--console` opens an optional debug console.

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
The pinned AMY Windows `run_midi` / `stop_midi` are stubs: physical MIDI input is
currently unsupported. Do not report successful imports as MIDI validation.

Results and remaining limitations are recorded in [M0 results](M0_RESULTS.md).

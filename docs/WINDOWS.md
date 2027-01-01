# Native Windows foundation

`ROADMAP.md` is the active plan. Modula Windows builds a standalone C
application using AMY, LVGL and SDL2. The executable retains its historical
`tulip.exe` name. Host Python generates the build identity and stages the pinned AMY core.

## If playback stops

If rendering stops for 500 ms or the engine backlog reaches 4,096 pending
deltas at a control boundary, Modula stops the session and requests an
error dialog. Check the selected output, close competing applications and
restart Modula. Unsaved edits can be lost. No automatic reopen is attempted.
A silently rerouted device may still render blocks and escape detection.
See [Windows audio loss tests](WINDOWS_AUDIO_001_RESULTS.md).

## Prerequisites

Use a short checkout path without spaces (for example `C:\work\modula`). The
current Make response files support Windows command length limits, but paths
containing spaces have not been validated. Use PowerShell 5.1, Git for Windows
(Git Bash at `C:\Program Files\Git`), and these baseline inputs:

| Input | Recorded version / location |
| --- | --- |
| Portable w64devkit | 2.4.0, GCC 15.2.0, Make 4.4.1; `.idf/host/w64devkit/bin` |
| CPython | 3.11.9; `python.exe` on process PATH or `-Python` |
| SDL2 MinGW development package | 2.30.9, x86_64-w64-mingw32; `windows/_sdl/SDL2-2.30.9/x86_64-w64-mingw32` |

Tool download provenance and the w64devkit archive hash are recorded in
[the workspace setup guide](../.vscode/README-esp-idf.md). Preserve supplied
licenses and notices. No new third-party package is introduced by M0. Review
provenance before acquiring replacement tools; this guide does not authorize
dependency updates or redistribution. Existing asset/license release gates in
[the audit](audit/LICENSE_AUDIT.md) still apply.

In a new checkout, initialize AMY at the recorded pin:

```powershell
git submodule update --init --recursive -- amy
git submodule status --recursive -- amy
```

The build verifies AMY and its recursive pins. AMY is the sole project
submodule. Preserve local submodule changes. The wrapper does not fetch or
change pins. CPython 3.11.9 and NumPy 2.4.6 were validated from a fresh
checkout. The native build no longer generates or links the AMY drum banks.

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

Debug (`-O0 -g`) and Release (`-Os -DNDEBUG`, with symbols retained) have
separate object trees under `tulip/windows/build-standard/native/debug` and
`release`. To force a clean rebuild, rename the relevant configuration
directory while no build is running. The last successful build is copied to
`build-standard/native/tulip.exe` with SDL2.dll and `build_identity.json`.
Use the native directory for launching and testing. The application stores
its data in `build-standard/native/data`. Preserve existing user data.
`--console` opens an optional debug console. Distribution requires approval
and resolution of the audit gates.

The LVGL screen starts by default. Use `--midi-in N` to play from a WinMM
input device or select one in the MIDI popup. The master slider controls
AMY bus volume. Its own reset button restores 100%. Close the SDL window or press Ctrl-C in an attached
console to exit.

### Windows audio devices

The launcher and an ordinary `tulip.exe` start use the default output only. NOJU synthesizes its tones without a microphone. The AMY callback zeroes its allocated input block when Miniaudio passes no input and renders at the same block boundary.

| Option | Effect |
| --- | --- |
| `-l` | List devices in the same backend order as startup. Recheck indices after device changes. |
| `-d N` | Select output N. Omit it or use `-d -1` for the default output. |
| `-C N` | Request duplex with input N. `-C -1` explicitly requests the default input. Omit `-C` for output only. |

An unavailable output or explicitly requested capture fails startup. Check the device list and omit `-C` for normal NOJU playback. Device indices are local to the current Windows setup.

### Editing while playing

Hold notes or sustain them with the pedal while changing either tone. Readouts show accepted targets, including during glides. Attack changes during sustain apply to the next key. Pulse width is retained for the next pulse. Tap Bypass or LPF on each mixer to engage or bypass the filter. Editing cutoff or resonance leaves that switch unchanged. A zero-level tone stays muted until you raise its level.

### Shared bar and emergency stop

The [1024 × 600 bar](MODULA_HEADER_001_RESULTS.md) identifies NO-JU, groups the sound and MIDI controls and leaves the six editing panels available. The circular arrow by the volume returns master to 100%. **PANIC** acts on press, even above the Save keyboard or an open dropdown. It cuts held and sustained notes and tails locally. The sound, edits, master and MIDI selection survive. Play a fresh note to resume. A hard cut can click. Device buffering adds latency. A blocked owner can delay the next note.

Tap the MIDI lamp for session drops, receive/send errors and disconnects. **Acknowledge** marks those figures reviewed. Totals remain until the session ends. Off means unassigned, green means an active input, bright green shows recent traffic and amber indicates an unavailable assignment. Detected loss takes priority for at least two seconds from the latest observation. After a confirmed disconnect and retirement the lamp returns to off. Reconnect, Refresh, then explicitly select the input again. Silence alone carries no loss information.

Press the version in the lower right to see target, build, revision and display information. An outside press closes the current menu without operating the underlying control.

### [Live sounds and named Save](NOJU_LIVE_001_RESULTS.md)

Use minus and plus to move through every slot, including EMPTY and INVALID. Plus wraps from 128 to 001 and minus from 001 to 128. Factory 001–064 is read-only. Sounds run from 001 Init and 002 Bass through 016 Night Bloom. A gap shows its number and EMPTY or INVALID in the header and plays original Init without remembering the fallback. While LOADING, additional navigation is discarded. Wait for READY and release before pressing again. PANIC stays available. **Revert to saved** in the preset menu acts on the playing sound.

Open the amber dropdown to browse 001–128. Type on Windows or touch the on-screen keys. 1 and 001 both select Init. 000 and 129 are outside the bank. A partial name matches regardless of case. Next cycles through matches, including duplicate names. Typing moves the highlight without recalling sounds. Use Enter, Select or tap a row to confirm. Cancel or Escape leaves the playing sound unchanged. Out-of-range numbers and unmatched text cannot be confirmed. Program Change on the selected channel or Omni uses zero-based slots. Programs 0, 63, 64 and 127 display 001, 064, 065 and 128 respectively. Bank zero is supported. Revert reloads the acknowledged slot strictly. Selecting the same sound also discards unsaved edits. Playing can continue during these changes.

The bold header identifies the acknowledged position. A trailing star enables the disk button beside plus. Choose User 065 through 128, check occupancy, enter 1–12 printable ASCII characters without outer spaces or a star, then Save. Use the screen keyboard or type on Windows. Enter submits and Escape cancels. Confirm an overwrite explicitly. An accepted Program Change closes the dialog. If Save finished just before the MIDI change, the footer reports the Save outcome and the header shows the newer MIDI sound. While Saving is visible, keep playing and editing. The disk button is unavailable and recall of the destination is busy until completion. A successful Save preserves newer edits and any later selection. The worker also writes the latest startup selection in the background. Allow shutdown to finish before restarting. A startup-reference warning means the change is playing but may not survive restart.

A recovered value exists only in memory and keeps the star visible. **Revert to saved** strictly validates the active slot from the committed session cache. Keep the bank directory exclusive while running. Restart to pick up external file changes. If the record is invalid, the current values and edited indication survive. Restart repeats recovery until an explicit successful Save replaces the bad sound. [Verified behavior](ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery).

Normal startup recalls the last successfully remembered selection. Unsaved edits are lost on exit. First boot uses Init. If recovery fails, check the status and preserve the data directory for diagnosis. Close Modula before copying the entire directory and use only one running writer per directory. See [format and failure semantics](PRESET_001_RESULTS.md).

## Identification and validation

```powershell
python -c "import subprocess; print(subprocess.check_output(['tulip/windows/build-standard/native/tulip.exe','--build-info']).decode())"
python tools/test_windows.py
```

`--build-info` prints JSON without initializing audio or video. It embeds
VERSION, full Git revision, dirty state (including submodules and untracked
non-ignored files), target and configuration. It is generated on each Make
invocation and changes the compiled object only when identity changes. Build
from a Git checkout; missing Git identity is an error, not a guessed version.
Ignored generated files/tool binaries are not covered by the dirty bit: retain
tool versions, hashes and build logs for reproducibility. This is not a claim
of bit-identical binaries across machines.

The smoke suite uses temporary executable copies for storage checks, opens
SDL windows, initializes audio, verifies the build identity, checks startup
failures, plays scripted NOJU MIDI notes, exercises LVGL volume controls and
closes the window during a held note. It can emit sound. It does not certify
perceptual audio quality, physical MIDI delivery or audio deadlines.
Standalone smoke tests pass no audio options by default. Set `M0_PLAYBACK_DEVICE`
to pass `-d` or `M0_CAPTURE_DEVICE` to opt into duplex with `-C`, including
`-1` for default capture. The validation profiles clear both overrides during the run.

Manual acceptance requires instrument playback, mouse controls, sustained
audio and closing during playback. Record device names and build identity.
The simulator uses WinMM for short MIDI messages. Pass `--midi-list` to list
ports, and `--midi-in N` or `--midi-out N` to select them. Output requires an explicit option.
Indices can change when devices are connected. Since D3B4C,
Windows interface removal releases the monitored input. Reconnect, refresh
the list and select the device again to resume. SysEx remains disabled.
Shutdown prints queue drops, driver submissions and
WinMM errors when a port is selected.

Native callers can enumerate ports with `win_midi_device_count()` and
`win_midi_device_name()`. Names are UTF-8 and indices are direction-specific.
One worker owns the WinMM handles for the active session. Start and stop
are serialized control operations. Join the audio-control consumer before
stop, which signals and joins the worker. Both fixed queues drop new messages
when full. TX send uses try-lock acquisition and drops on producer contention.
RX and TX each use a manual-reset event for pending work. The worker and
single audio-control consumer can wait for the short queue locks. Queued
messages remain in FIFO order.
Runtime input selection validates identity and closes old RX admission. The owner releases notes and sustain before the worker retires the one input handle. A failed new open leaves Unassigned. Unconfirmed closure prevents replacement. Matched removal triggers musical release independently of cleanup. Refresh updates the list only.

#### Remembered MIDI settings

Choose an input in the MIDI popup and a channel (1 through 16 or Omni). Modula saves confirmed changes automatically in `data/midi-v1.bin`, independently of the instrument and its sounds. The first session defaults to Unassigned and channel 1. An unreadable or invalid record also uses those defaults.

At startup, a remembered input must have a unique matching interface. **Unavailable** leaves the instrument usable. The popup shows the preferred name. Reconnect, press Refresh and select the device, or press **Unassigned** to forget it even while absent. Changing the channel alone preserves the preference. **MIDI unsaved** warns that the live choice may be lost on restart. Allow shutdown to complete.

An explicit `--midi-in N` overrides automatic input selection for that session only. The remembered channel still applies. A later successful popup selection changes the preference. Diagnostic `--native-midi-test` bypasses persistence. See [D3B5 evidence](NOJU_001D3B5_RESULTS.md).

To run the MIDI queue tests without audio or physical MIDI hardware, add the
workspace GCC directory to the current process PATH and run from the root:

```powershell
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c tulip/shared/modula/midi_settings.c -o .idf/m0/test_win_midi.exe -lwinmm -luser32
& ./.idf/m0/test_win_midi.exe
```

To make an independent clean build, use a separate Git checkout at the desired
revision with the pinned AMY checkout initialized and the same portable tool
versions. Pass `-ToolchainBin`, `-SdlRoot` and `-Python` to reuse approved tool
installations. The checkout generates its own AMY data.

See [M1-010B results](M1_010B_RESULTS.md) for independent validation and
[M1-011A results](M1_011A_RESULTS.md) for the legacy cleanup.

## MODULA diagnostics

The [review capture for #33](https://github.com/fredmerk/tulipcc/blob/e7d5729fd5e6aefd8430d7b74b92c7f2816e6730/docs/design/modula-diag-001.png) is retained as [issue evidence](https://github.com/fredmerk/tulipcc/issues/33#issuecomment-8217201968) outside the delivered tree. Git blob `0c1b00a5efe9236fa48d8850f685b7ae036b3b43` encodes the 1024 × 600 RGB332 framebuffer from the Windows Release controls test at `424545a2` with injected heap and MIDI values.

Tap the MODULA version to sample diagnostics. Close and reopen to refresh. The last header sample supplies RX + TX drops and RX + TX errors separately, excluding disconnects. Opening leaves the lamp and counters intact. Individual 32-bit counters can wrap. Windows resets them at MIDI initialization. R11 Play counts input only and retains counts until reboot. Audio overruns show N/A on both targets because neither player times whole render blocks. R11 qualification times individual cores.

R11 registers a byte reader with `modula_header_set_heap_reader` after header creation. ESP-IDF samples 8-bit internal and external heaps separately before panel allocation. Internal KiB truncate and PSRAM MiB round to tenths. The boot minimum sums regional low points that can occur at different times. A zero total means unavailable (N/A), including absent PSRAM. Windows supplies no ESP heap reader.

## Validation profiles

This is the selection rule for both targets. From the repository root use
Windows PowerShell 5.1 to inspect scope before choosing any checks.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -DryRun -Reference main
```

Use the last relevant accepted and validated ancestor. The default main
works for a task based on that revision. Supply the earlier SHA when
reviewing an accumulated candidate or when main has advanced. Git cannot
establish acceptance. The script reports reference, scope, reason and
recommendation. DryRun or omitting Profile stops before builds and logs.
It examines every intervening commit, the index, tracked working changes
and non-ignored untracked files. Deletions and both sides of renames count,
even when later edits cancel earlier ones.

- **Documentation** alone needs Git, consistency and reference checks only.
  Ignore nonfunctional documentation in mixed changes. An empty comparison
  needs no run. Check that the baseline covers the work under review.
- **Instrument** requires one identified module to own every functional
  path. The explicit NOJU list in [the script](../tools/Invoke-ModulaValidation.ps1)
  covers dedicated code, UI, parameters, presets, resources and harnesses
  even inside shared directories. Review ownership before extending it.
  Reuse existing services. Preserve Modula and AMY. Justify any required
  shared change and obtain Fred's agreement before implementing it.
- **Platform** includes shared audio, AMY, MIDI, services, APIs, architecture,
  memory, drivers, dependencies, builds, installation and partitions.
  Identify affected components and interfaces before selecting checks.
- **Indeterminate** covers an unreliable comparison or unknown ownership.
  Supply `-ImpactConcern` with the reason for uncertain impact, an architectural
  anomaly or a cross-cutting regression even on apparently narrow changes.
  Fix missing or divergent references before running a profile. For platform
  or uncertain impact, propose Full with a concrete reason and wait for
  Fred's explicit approval before running it.

| Stage | Instrument | Platform |
| --- | --- | --- |
| Quick during development | Windows Debug build, linked NOJU controls and offline PCM checks | Build and test affected components |
| Integration before merge | Offline R11 Writes build, then verify module behavior and resource margins separately | Check affected components together and exercise changed interfaces |
| Release on the candidate | Short musical check if needed | Approved Full and relevant hardware checks grouped on the final candidate |

Choose only the missing evidence. Cite prior results with version, revision,
dirty state, target, configuration, dependencies and workload. Reuse results
where inputs and scope match. Repeat only checks invalidated by a change
or incident. Documentation and a fast-forward alone invalidate no functional
evidence. Never run the stages in sequence by default. Release is a decision
stage, distinct from the Windows build configuration. Integration, flash,
runtime activation and distribution each require separate authorization.

For execution replace `-DryRun` with `-Profile Quick`, Integration or Full
using the same reference. Full also requires `-FullApproved` and `-FullReason`
with the approved justification. Instrument scope excludes Full. Use existing
individual commands when a platform bundle would exceed the affected scope.
The script selects the instrument subset automatically. Its R11 build alone
cannot establish behavior or resource margins.

Platform bundles keep the standalone preset contract, Debug build and
Miniaudio stubs. Quick covers WinMM selection, evidence and offline AMY.
Integration includes Release, linked controls, shutdown, result contracts,
Windows coverage with smoke, WinMM, module and AMY checks, ESP32-S3 host
checks and inventory consistency. Full adds the synthetic MIDI benchmark,
legacy DMA configuration, NOJU gain (2,670 cases with zero soft, hard and
rail samples) and two offline R11 builds. See [historical timings](QA_001B2_RESULTS.md).

Platform Integration and Full use default playback. If unavailable, append
`-SkipAudioReason 'No usable audio endpoint in this session'`. Two omitted
cases yield INCOMPLETE with exit zero if otherwise successful. Required
failures exit nonzero. Keep Python assertions enabled. The separate
[R11 offline package check](R11_NATIVE_002_RESULTS.md#reproduce-on-windows)
uses reviewed build inputs and IDF Python without playback or board access.

Executed profiles use a checkout lock and print the log and JSON location
under `.idf/validation/`. Logs can contain local paths. Run standalone builds,
coverage and profiles separately because they share outputs. Use existing
operator procedures for physical MIDI, audio, listening and R11 checks.

## Windows measured-scope coverage pilot

From the repository root, use the documented Windows toolchain and have the
existing Windows build's AMY audio bank available. The reporting environment
uses CPython 3.11 x86-64. First use installs the hash-pinned PyPI wheels in
`.idf/windows-coverage/venv`. The wheel licenses remain in that environment.
[Coverage lockfile](../tools/windows-coverage-requirements.txt) · [gcovr 8.6 provenance and license](https://pypi.org/project/gcovr/8.6/)

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Measure-WindowsCoverage.ps1
```

Use `-SkipAudioReason 'No usable playback device in this session'` if playback
is unavailable. This explicitly skips the successful-playback MIDI and mouse
smoke cases. The expected audio-start failure case still runs. A test failure
returns a nonzero status even when the command produces a report.

Open `tulip/windows/build-coverage/native/report/index.html` for line and
branch coverage. The same directory holds case logs, `test-status.txt`,
`summary.json`, and `unmeasured-sources.txt`. Each run clears its prior coverage
counters and uses the current native link inputs to select counters and notes.
Objects and notes left behind by a source rename stay outside the report.
Run one measurement at a time per checkout because the counters and
reports share a directory. The existing Windows smoke, WinMM MIDI, module
lifecycle, preset contract, checked AMY core and linked NOJU controls tests run
against isolated coverage objects or executables. The linked controls harness
also exercises keyboard input, RGB332 bounds, compositor collisions, Save and
the WinMM bridge. It reuses the coverage output and object paths exported by
the measurement script.

The denominator contains measured Windows and shared native code. Vendor
libraries, imported fonts, generated code, harnesses and mocks are filtered
out. The unmeasured list identifies missing Windows build units and native
R11 counterparts. Compiled first-party files with executable lines and zero
hits can still appear at 0% in the HTML report. At least 80% line coverage of
first-party testable native code remains a long-term, non-blocking objective.

The following pilot counts and Juno file names are historical. The [ROBUSTNESS-001 campaign](ROBUSTNESS_001_RESULTS.md#final-verification-and-acceptance) measured 2,381/3,561 lines on the later NOJU scope.

The recorded baseline at `99329fde` (`0.0.0-dev`, dirty, `windows-x86_64`,
GCC/gcov 15.2.0, gcovr 8.6) is **33.2% lines (677/2,039)** and **27.6% branches
(421/1,525)**. That Windows pilot measured these 15 source files.

- `tulip/windows/`: `main.c`, `native_lvgl.c`, `native_storage.c`,
  `win_console.c`, `win_midi.c`, `win_midi_bridge.c`
- `tulip/shared/`: `amy_connector.c`, `bresenham.c`, `desktop/unix_display.c`,
  `display.c`, `keyscan.c`, `lvgl_u8g2.c`, `modula/juno_module.c`,
  `modula/module.c`, `polyfills.c`

Five smoke cases passed. `test_midi_with_native_lvgl` and
`test_mouse_controls_and_close_during_note` were skipped with the explicit
reason `No usable playback device in the current Windows session`. The MIDI,
module and core/Juno runs passed. The cold attempt took about 68 seconds
including the two playback failures. The recorded valid warm run took 23.5
seconds. Build/reports and the local environment used about 113 MiB together.

The operator's full Windows measured-scope baseline at `8786e778` uses the
same 15 source files. All seven smoke tests passed and none were skipped.
The Windows MIDI, module lifecycle and checked AMY core/Juno tests also
passed. Line coverage was **42.8% (872/2,039)**, branch coverage was
**32.6% (497/1,525)**, and function coverage was **53.9% (90/167)**. The
reported run took 61.3 seconds. These figures describe the Windows scope
before the follow-up fixes and assertions.

### Accepted Windows quick wins

The operator's final run with the accepted quick-win changes measured
**42.9% line coverage (875/2,041)**, **32.6% branch coverage (498/1,527)**,
and **53.9% function coverage (90/167)**. All seven Windows smoke tests ran
and passed with zero skips. The Windows MIDI, module lifecycle and checked
AMY core/Juno tests also passed. The report records 30.2 seconds. This is
the Windows measured-scope baseline after the quick wins.

After a Windows Debug build, `python tools/test_windows_display_shutdown.py`
relinks the simulator into a focused test executable. It exercises a queued
SDL quit and an injected texture-lock failure, checks exit statuses 0 and 1,
and verifies audio, LVGL and display cleanup. The test substitutes the audio
device entry points and uses the real startup and shutdown paths. This
regression runs independently. `Measure-WindowsCoverage.ps1` does not invoke
it, so the focused fault and quit scenarios contribute no coverage counters
to the baseline.

## Native graphics build inputs

Native Windows uses LVGL and the shared framebuffer. The Windows source list
omits the legacy indexed rasterizer, u8g2 LVGL adapter, u8g2 decoder and its
font-data unit. The retro font sources and licenses remain available to
legacy Tulip. The shared bitmap fonts still used by `display.c` and the
keyboard translation in `keyscan.c` remain in the Windows build. The legacy
and native ESP32-S3 build lists are unchanged.

The before and after builds used the same toolchain and base revision
`107a88dce3034d69bf34a752149cbbd00ab98415`. File size includes debug
information. Static writable image size is the sum of the PE virtual sizes
of `.data`, `.bss` and `.tls`, before page rounding. It excludes runtime
allocations and stacks.

| Configuration | Executable bytes before → after | Writable image bytes before → after |
| --- | ---: | ---: |
| Debug | 11,152,114 → 11,033,165 (−118,949) | 51,200 → 47,040 (−4,160) |
| Release | 11,748,017 → 11,611,216 (−136,801) | 46,896 → 42,704 (−4,192) |

Debug and Release built successfully, and all 11 focused lifecycle scenarios
passed. Five smoke cases passed in each configuration. The playback probe
failed to open the endpoint in this session, so `test_midi_with_native_lvgl`
and `test_mouse_controls_and_close_during_note` were skipped explicitly.

The Debug, Release and Coverage executables contain none of the 77 global
symbols defined by the four excluded objects. `scan_ascii`, `key_remaps`
and `native_lvgl_init` remain linked in all three.

### Windows measured-scope baseline after the cleanup

The operator's full run passed all seven smoke tests in 9.627 seconds with
zero skips. The WinMM MIDI, module lifecycle and AMY core/Juno regressions
also passed. The table keeps the earlier run with playback skips for
comparison. The 11 standalone lifecycle scenarios remain outside coverage
collection.

| Metric | Earlier full run, before M2-001E | Cleanup run with playback skips | Accepted operator baseline |
| --- | ---: | ---: | ---: |
| Lines | 42.9% (875/2,041) | 43.2% (744/1,724) | 53.5% (923/1,724) |
| Branches | 32.6% (498/1,527) | 32.3% (446/1,381) | 37.8% (522/1,381) |
| Functions | 53.9% (90/167) | 52.4% (76/145) | 65.5% (95/145) |

The graphics build change reduced the measured source list from 15 files to
13. It removed `bresenham.c` and `lvgl_u8g2.c`, which contributed 404 lines,
204 branches and 27 functions with zero hits. The u8g2 decoder and font data
were already outside the denominator. Separately, M2-001E expanded the
Windows lifecycle code in `main.c` by 87 measured lines, 58 branches and
five functions. Together those changes explain the differences in the
denominators. The two cleanup runs measure the same source scope. The
operator's run also exercised both playback cases. The filters and test
collection are unchanged, and `keyscan.c` remains measured.

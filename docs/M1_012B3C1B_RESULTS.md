# M1-012B3C-1b — Native audio startup integration

**Historical result — integrated and validated offline.** The
[consolidated R11 results](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review)
record later target validation and conditional development acceptance.
Production native audio remains disabled by default.

## Identity

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3c-native-audio-integration` |
| Transfer WIP SHA | `d2441a377b72f86b81bc97717c3724bc4b40e2f1` |
| Validated B3C-1a baseline | `a9c4a9c0` |
| Worktree | Dirty with B3C-1b changes and pre-existing untracked `.vscode/settings.json` |
| Targets | Windows host mocks, native `TULIP4_R11` / `esp32s3` |
| Workspace | `C:\WORSPACE\tulipcc` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`), build-local I2S override |
| Tools | Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`), w64devkit GCC 15.2.0, CPython 3.11.9 |
| AMY / MicroPython | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` / `82e69df33e379bf491bea647e217d6d56c5b8090` |

## Integration review

The transferred WIP already implemented the audio startup option, main-task
notification/recovery loop, reverse-order failed-startup cleanup and UI
shutdown entry point. It also added a host harness with the real native
startup and audio service, module slot and patched ESP backend. Prior WIP
validation results are unknown.

The main task starts audio only after platform, system and user storage,
display and touch readiness. It reports audio readiness after the checked
backend has submitted a rendered block and the registered Juno instrument
has activated. It owns every native audio service call. The existing AMY
audio-task notifier sets bit 31 on the owner task, which waits for the bit
with `xTaskNotifyWait()`. UI startup uses counting notifications beforehand.
An unrelated notification is ignored. Recovery waits indefinitely during
normal operation and uses a 1 s timed wait after a recoverable failure.
The B3C-1a service limits each session to two restarts and each recovery
release episode to three attempts. A restart requires confirmed release
of the existing backend and instrument. The first runtime fault survives
restarts. A terminal runtime failure latches the platform failure and parks
the owner, retaining UI, storage and any unconfirmed audio resources.

Failed startup performs up to three explicit audio release attempts, spaced
1 s apart, before stopping UI and unmounting storage in reverse dependency
order. Ambiguous driver ownership (`AMY_ESP_ERR_DRIVER_STATE`) ends the
attempts immediately. UI/storage/platform stay owned whenever audio release
cannot be confirmed. UI shutdown in turn requires released display and
touch consumers before releasing the buffers. Terminal runtime logging
identifies whether the audio resources were released or retained.

R11 uses WS/LRCLK GPIO 2, BCLK GPIO 8, DOUT GPIO 5 and DIN/MCLK -1.
The host check asserts these explicit configuration values and the I2S
driver's clock and data output mapping (44.1 kHz, stereo, 32-bit Philips
slots, six 256-frame DMA descriptors, TX auto-clear). The configuration
remains background I2S and multicore, with capture, default synths,
startup bleep, MIDI and file hooks inactive. USB and OTA confirmation are
also inactive. The shared Juno and audio-service implementations and the
three AMY patches are unchanged from B3C-1a.

The existing Windows build wrapper accepts `-Native -NativeAudio` for
the offline opt-in build. `-Native` explicitly sets the option OFF even
after an enabled build. Only the native entry point receives the option's
compile definition, so toggling it requires a small incremental rebuild.
The wrapper's native flash guard still applies to both configurations.

## Validation on this workstation

| Check | Result |
| --- | --- |
| Audio-enabled startup integration | Passed six isolated modes: runtime notification/recovery and stale UI count, task/instrument startup acquisition failures, retained startup and delayed release, ambiguous driver ownership, terminal runtime retention, and failed restart within budget |
| UI startup coordinator | Passed all 14 scenarios, including shutdown after a later startup failure with confirmed and unconfirmed touch release |
| Default startup coordinator with actual platform service | Passed all 14 scenarios, including missing audio readiness, closed OTA gate, partial startup cleanup, and retained UI resources |
| Native enabled TULIP4_R11 incremental build | Passed; entry object references the native audio start, stop, recover and fault/state queries and UI shutdown. No MIDI, USB or OTA confirmation calls from the entry point |
| Native default TULIP4_R11 incremental build | Passed; cache OFF and entry object has no audio, MIDI, USB or OTA confirmation references |
| `git diff --check` and `git diff a9c4a9c0 --check` | Passed; new report also checked separately |

The focused audio tests execute the real patched backend against concurrent
Windows FreeRTOS/driver mocks and a Juno lifecycle test descriptor. They
verify ownership and readiness but cannot establish hardware notification
delivery, scheduler timing or actual audio output. The real shared Juno
is compiled and linked in the native build. The complete B3C-1a matrix
was not repeated because its shared engine and instrument code is unchanged.

Both builds use the existing configuration and partition layout. Compile
commands reference `i2s_common.c` and `i2s_std.c` in the build-local override.
The native
SDK configuration SHA-256 is `fe41b61a46b3824658a6d313d468905bd14f72b2a3edb7432ac61ba20e8c11d2`,
partition table `796ceb41bedd953b00f0ceccEFCC43E8971573F12E6B3C95E01F10DFC0C7FB7B`,
and dependency lock `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.

| Native image | Bytes | Free in 3,735,552-byte app partition |
| --- | ---: | ---: |
| Audio enabled | 1,201,520 | 2,534,032 (67.84%) |
| Audio disabled (default) | 1,200,896 | 2,534,656 (67.85%) |

Enabled SHA-256 `a5af9c5e37c8374ceac12691aa14a3cacede99a25342f3945467f57d58dde598`.
Default SHA-256 `5cf25de0e912167af999ebc25d7c26681c99b4cfb3be6df623893a53cfed285b`.
The final build directory contains the default image. Both builds report
`tulip-windows-baseline-54-gd2441a37-dirty`. Existing Kconfig unknown-symbol
and CMake IDF path escape warnings remain. No C warnings in changed sources
were observed in the enabled build.

Evidence for this milestone is under ignored `tulip/esp32s3/build/m1-012b3c1b/`.
Existing B3B2 hardware evidence directories `device-20261221-191526` and
`device-20261221-192242` are present in the local `build/m1-012b3b2/` and
were left untouched. Reconciliation and independent review are still pending.

## Reproduction

From the repository root in native Windows PowerShell with the workspace-local
pinned tools:

```powershell
python tools/test_esp32_amy.py main-runtime main-start-failure main-start-retained `
    main-start-ambiguous main-runtime-retained main-restart-failure
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native -NativeAudio
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
git diff --check
git diff a9c4a9c0 --check
```

The [B2 UI startup reproduction](M1_012B2_RESULTS.md#reproduction) covers the
UI shutdown cases with the updated source. The
[B1 default startup reproduction](M1_012B1_RESULTS.md#reproduction) also
runs `ui-failure-released` and `ui-failure-retained`. Use the new milestone
directory for outputs to preserve historical evidence.

## Remaining gates

The [standalone result](M1_012B3C2B_RESULTS.md) records the exercised public
channel allocation faults. The [integrated result](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review)
records later startup, scheduling, heap, bounded lock, recovery and shutdown
observations. Physical I2S, including post-fault silence, interrupt timing
and full hardware qualification remain open on the [roadmap](../ROADMAP.md).
The overload reset still can silence an active Juno and is recorded for B5 in
the [technical debt register](TECHNICAL_DEBT.md). MIDI/USB integration remains
blocked until B3C is fully validated.

No hardware access, flash, dependency update, commit or push was performed.

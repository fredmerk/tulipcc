# Modula technical debt

This register tracks risks and remaining evidence for both native targets. [ROADMAP.md](../ROADMAP.md) remains the active engineering
plan. The linked audit findings and milestone results contain the detailed
evidence; this register records activation prerequisites and current mitigation.

| Deferred issue | Risk | Current mitigation | Activation prerequisite | Evidence |
| --- | --- | --- | --- | --- |
| File-backed PCM in render contexts | File seek, header read and sample refill can block the render lock or either render worker, missing audio deadlines. | File-backed PCM and native AMY file-hook activation remain deferred. Existing ROM and memory PCM paths remain available. | Establish file ownership outside rendering, implement bounded preload/buffering as needed, and validate sustained audio deadlines under representative sample playback. | [M1-011D execution-context analysis](M1_011D_RESULTS.md#execution-context-analysis), [M1-007 storage migration requirements](M1_007_RESULTS.md#esp32-s3-migration-requirements). |
| File-handle lifecycle | Failed PCM allocation can lose an open handle; failed header parsing can leave a stale handle; a render-side close rejected by the owner guard can strand a slot. Eight slots can be exhausted. | Native hooks remain inactive. Monotonic storage tokens prevent stale handles from reaching a reused slot, and the owner guard blocks incorrect-context operations. | Correct all failure, unload, reset and shutdown cleanup paths; quiesce producers/render before owner-context teardown. Verify bounded handle use under injected failures and repeated start/stop. | [M1-011D execution-context analysis](M1_011D_RESULTS.md#execution-context-analysis), [M1-011C native implementation](M1_011C_RESULTS.md#native-implementation). |
| Synchronous MIDI file transfer and SysEx | UART, USB and sequencer contexts can enter AMY's parser and trigger synchronous file I/O. Failed transfer start/write can leave the sequencer stopped or the transfer incomplete. | Native transfer/dump activation remains deferred. The file-hook owner check prevents unauthorized-context storage calls. | Establish serialized parser/transfer ownership, including sequencer and external clock ingress; validate chunk routing, acknowledgments, cancellation, failure recovery and bounded service time before enabling transfers. | [M1-011D execution-context analysis](M1_011D_RESULTS.md#execution-context-analysis), [M1-011G native parser findings](M1_011G_RESULTS.md#effects-of-tulip-at-the-pinned-revision), existing MIDI ownership findings in [FINDINGS.md](audit/FINDINGS.md). |
| AMY file-hook error propagation | Unsigned byte counts conflate EOF/zero bytes with failures; void seek/close cannot directly report errors. A transfer can appear complete despite an I/O failure or use an unintended file position. | The adapter records a per-call owner error and never casts a negative storage error to a byte count. Native use remains deferred. | Define end-to-end error handling for short/failed reads and writes, seek and commit/close failure, including transfer cleanup and recovery. Validate each caller's behavior before activation. | [M1-011D AMY contract](M1_011D_RESULTS.md#amy-contract-at-the-recorded-pin), [M1-011D execution-context analysis](M1_011D_RESULTS.md#execution-context-analysis). |
| Flash operation interference with audio deadlines | Synchronous SPI flash program/erase and reads can consume execution time and memory/bus bandwidth even in a separate control context, affecting I2S deadlines and display scanout. | Native flash-backed AMY operations remain inactive. The tested R11 passed concurrent scratch LittleFS read/program/erase during Local and full redraws. R11 enables PSRAM instruction fetch and rodata placement; the current configuration mitigates cache-disable stalls without establishing an audio timing guarantee. | Measure worst observed audio/render and scanout timings during representative flash operations, including OTA metadata confirmation, NVS and LittleFS writes. Establish safe ownership and execution windows before enabling these operations during playback. | [M1-011C native storage](M1_011C_RESULTS.md#native-implementation), [M1-011D execution-context analysis](M1_011D_RESULTS.md#execution-context-analysis), [execution model](architecture/EXECUTION_MODEL.md), [M1-011E OTA notes](M1_011E_RESULTS.md#ota-confirmation). |
| AMY ESP32-S3 startup and shutdown lifecycle | Driver and task ownership must survive failed acquisition, render stalls and interrupted shutdown. External MIDI producers need a confirmed stop contract. | B3C-2b passed standalone target faults, readiness, stop, heap and Juno recovery. Integrated R11 testing passed bounded lock and recovery cases, cooperative shutdown, and confirmed release and retention cases. Production native audio remains disabled by default. | Complete physical I2S and post-fault silence measurements, interrupt timing and real-time margins within the supported workload envelope. Establish external producer quiescence before enabling MIDI in B4. | [B3C-2b target results](M1_012B3C2B_RESULTS.md), [B3C-2c integrated results](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review), [execution model](architecture/EXECUTION_MODEL.md). |
| Native audio lifecycle minor findings | The B3B/B3B1 review left non-blocking gaps after the B3C-1a corrections. The AMY overload failsafe resets every oscillator, so NOJU can be silenced while reported active. Legacy firmware wraps `run_amy()` in `ESP_ERROR_CHECK` and can reboot repeatedly on a backend start failure. Legacy AMY retains ambiguous driver state without terminal handling. Windows enforces the bounded lock but not the core pin. The POSIX/ESP bounded lock retries every 1 ms on the owner. The B3B1 CMake glob of the backslash `IDF_PATH` produces CMake developer escape warnings. | The native owner treats ambiguous driver state as terminal and preserves the first fault. Native config uses the board's I2S pins with a compile-time check. The public-channel DMA and PM initialization fault cases passed on the standalone target in B3C-2b. The [supervised overload path](R11_RUNTIME_001_RESULTS.md) has offline evidence. Legacy startup policy remains deferred. The shared legacy DMA clearing change is tracked separately below. | Qualify the checked restart and RAM sound recovery on R11 in B5. Before any legacy change, replace the legacy start `ESP_ERROR_CHECK` with logged degraded startup. Normalize the glob path in a reviewed build change. | [M1-012B3C-1a results](M1_012B3C1A_RESULTS.md), [M1-012B3C-1b results](M1_012B3C1B_RESULTS.md), [M1-012B3C-2b target results](M1_012B3C2B_RESULTS.md), [M1-012B3B1 results](M1_012B3B1_RESULTS.md). |
| Pinned ESP-IDF I2S allocation failure paths | IDF v5.4.1 has a DMA buffer-pointer allocation/cleanup defect and a mutex leak after failed PM lock acquisition. | M1-012B3B1 backports the DMA guard from `21d470d` / `3cbd391`, the NULL-safe v5.4.2 cleanup, and the v6.1 PM error-path correction into a verified build-local component. Host tests and B3B2 target faults passed; B3C-2b also passed standalone public-channel DMA/PM and AMY backend fault cases. AMY retains its conservative ambiguous-OOM policy. | Retain the conservative ownership policy. Complete the integrated physical I2S and interrupt timing gates before activation. | [M1-012B3B SDK findings](M1_012B3B_RESULTS.md#pinned-sdk-failure-boundary), [M1-012B3B1 provenance and results](M1_012B3B1_RESULTS.md), [B3C-2a reconciliation](M1_012B3B2_RESULTS.md#independent-raw-evidence-reconciliation--m1-012b3c-2a), [B3C-2b target results](M1_012B3C2B_RESULTS.md). |
| ESP-IDF migration and backport retirement | The project currently uses v5.4.1 with two targeted I2S corrections. | Preserve the SDK pin and build-local corrections through Modula 1.0.0 stabilization. | Evaluate ESP-IDF 6.1 after stabilization. Compare API and application compatibility, scheduling/audio/display timing, heap and flash resource consumption, and the ability to retire the I2S patches. Obtain approval before upgrading dependencies. | [M1-012B3B1 results](M1_012B3B1_RESULTS.md), [roadmap](../ROADMAP.md). |
| Native LVGL allocation and lifecycle | PSRAM exhaustion or fragmentation can trigger the pinned engine's allocation assertion and reboot during startup or UI operation. Partial initialization or premature shared-buffer teardown can retain allocations or leave scanout referencing released storage. | The native PSRAM profile uses the SDK abort path for internal assertions. M1-012B2 initiates the display on its existing owner task, bounds startup and shutdown waits, and releases buffers only after successful LCD deletion and consumer quiescence. R11 development validation exercised startup, successful cleanup, and retained resources when panel deletion was refused. | Qualify the offline terminal UI policy on hardware. Establish physical scanout and audio deadlines, including the timing tails, and qualify the supported workload envelope. | [M1-011F1 allocator](M1_011F1_RESULTS.md#native-configuration-and-allocator), [M1-011F2 lifecycle](M1_011F2_RESULTS.md#initialization-readiness-and-shutdown), [M1-012B2 results](M1_012B2_RESULTS.md), [execution model](architecture/EXECUTION_MODEL.md), [M1-011E readiness gate](M1_011E_RESULTS.md). |
| Native touch backlog and controller failure | A delayed display owner can exhaust the bounded touch FIFO. Failed GT911 startup can encounter pinned driver early GPIO-error returns that bypass controller cleanup. | Native touch publication preserves ordered samples, fails the UI explicitly on overflow, reports controller initialization and acknowledges wrapper-owned resource release. M1-012B2 starts GT911 after UI readiness and waits for its release during failed startup. R11 development runs observed controller readiness and slider tracking. | Test physical rapid transitions, I2C failure/retry/timeout and controller cleanup, and establish latency and queue capacity under audio/display load. Reuse the existing audit timing evidence. | [M1-011F2 touch publication](M1_011F2_RESULTS.md#touch-publication), [M1-012B2 results](M1_012B2_RESULTS.md), [GFX-003 and T-UI](audit/FINDINGS.md). |
| Native USB host integration | The inherited USB host relied on VM callbacks and VM task notification. Native boot has no VM. Direct MIDI parser ingress also needs explicit ownership and loss handling. | M1-012B1 starts the native platform and storage. The USB host task remains inactive and the compositor has zero-initialized pointer coordinates. | Reuse the USB host driver with native input and MIDI completion ownership, preserve the existing task placement, and report actual host/client readiness to the startup gate. Resolve parser/file-message gating, RX/TX failure and loss recovery in M1-012B4 using the host-tested M2-001F/G paths before service activation. | [M1-012B1 results](M1_012B1_RESULTS.md), [M1-012A results](M1_012A_RESULTS.md), [M1-011E startup checks](M1_011E_RESULTS.md#native-platform-implementation), [execution model](architecture/EXECUTION_MODEL.md). |

These issues remain deferred. Existing audit IDs and historical findings are
retained in [FINDINGS.md](audit/FINDINGS.md) and the linked reports.

## Native test coverage

[CLEAN-BASELINE-001](CLEAN_BASELINE_001_RESULTS.md) records 83.2% line coverage across 23 measured Windows and shared files. Unmeasured R11 execution, driver and timing paths remain open. The largest remaining Windows gaps are display text handling, process startup and shutdown, key conversion and WinMM. Retain reusable interfaces and fault paths when choosing future regressions.

## Sound storage and release evidence

The [bank and synchronous timing results](PRESET_001_RESULTS.md) show a Windows save peak of 139 ms. Qualify continued editing, note release, audio and acknowledged storage outcomes under slow I/O and interrupted writes on both targets. The [#12 regression suite](PRESET_ASYNC_001_RESULTS.md) exercises delayed and failed writes on Windows. Physical R11 storage, stack and scheduling measurements remain open. Startup repair never commits data. [Strict Reset evidence](ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery).

[Final Full](ROBUSTNESS_001_RESULTS.md#final-verification-and-acceptance) failed the PNG inventory check. Review the reference asset and its provenance before distribution. Successful R11 builds do not resolve the [Xtensa incidents](#xtensa-compiler-crashes-unresolved).

## Windows Miniaudio lifecycle

The Windows build-local patch removes the AMY liveness helper and its
unchecked two-second wait. The pinned device callback still renders audio.
The native audio control owner initializes the AMY state, publishes and reads
`amy_global.running` after device startup, and clears it in backend stop
before releasing the device, context and buffer. The Windows link uses the
patched glue. Neither the SDL owner nor the device callback accesses this
flag. Non-Windows paths keep their existing behavior.

The device API remains synchronous. Startup may wait for its driver worker
and device uninitialization may wait indefinitely for that worker. The
pinned Miniaudio internal join and its unchecked wait result are unchanged.
The [M2-001E contract](M2_001E_RESULTS.md#ownership-and-deadlines) still
limits the readiness wait to five seconds and requests cooperative stop.
If the control owner has not exited after the five-second stop budget, main
reports failure, pumps window messages while the message-aware wait works,
and retains dependent resources until owner exit is confirmed. A late
acknowledgment permits cleanup with a nonzero result. A permanently blocked
driver may keep the process alive. Removing the helper does not resolve
driver stalls or complete Windows release qualification.

`python -B tools/test_windows_miniaudio_lifecycle.py` builds the patched glue
against test-only device stubs after a Windows Debug build. It exercises
successful publication, ordered release, failed initialization and start,
stop after failure, repeated stop, and restart. The existing standalone
M2-001E cases continue to exercise delayed owner exit and resource retention.
The glue tests, all 11 focused M2-001E cases and the checked AMY core/Juno
regressions passed. Windows Debug and Release built successfully, and five
smoke cases passed in each configuration. The initial playback probe could
not open an endpoint in the development session. On the existing Windows
Release build with a usable endpoint, the operator passed
`test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`
in **6.841 seconds** total with zero skips. The helper retirement received
human acceptance. The driver stall and internal join requirements above
remain open for release qualification.

### MIDI preferences and physical inputs

The [D3B5 host tests](NOJU_001D3B5_RESULTS.md) cover identity matching and stalled writes. Exercise two physical WinMM inputs with held keys, pedal, channel changes, replacement failure, removal, refresh, clear and restart. R11 still needs an approved transport identity, measured stack margin, flash interference and interrupted-write qualification. Keep audio endpoint recovery separate.

### USB audio reconnect during playback

During D3B4A the operator reported that MIDI was detected after reconnecting the USB audio interface and MIDI device, while audible output did not return. The MIDI diagnostic did not record the active audio backend, endpoint, device state or render callback activity. The audio failure mechanism and recovery remain unqualified.

The native owner starts AMY and a playback device by default (duplex with `-C`). The linked glue prefers DirectSound, then WASAPI, then WinMM and installs a data callback only. Miniaudio 0.11.21 documents backend-specific rerouting and a notification callback. DirectSound can reroute silently. A stopped-device notification is not a portable unplug detector. The existing readiness flag records successful startup and shutdown. It does not confirm continued playback. [Native owner](../tulip/windows/main.c) · [Pinned backend contract](../amy/src/miniaudio.h#L6750) · [Windows glue patch](../tulip/windows/win_miniaudio.patch)

[WINDOWS-AUDIO-001](WINDOWS_AUDIO_001_RESULTS.md) bounds admission on stalled render or excessive backlog and ends the session. Continued rendering into an inaudible endpoint and the original hardware trigger remain unqualified.

A future manual audio reopen could reuse the existing control wake and audio owner for a single stop/uninit, re-enumerate, init/start attempt. Keep the AMY core and instrument alive. Quiesce incoming performance events, release stale musical state, confirm old callbacks have finished and reset input/output ring cursors before admitting playback again. Resolve the requested endpoints afresh and verify callback resumption. Driver calls can block this owner, which also services MIDI. Preserve the existing shutdown deadline and retention policy, and keep unconfirmed teardown from opening a second device. A full live restart is not qualified by the existing stub restart test. Defer until separate audio lifecycle review.

**Current operator recovery.** Lower monitoring volume, release keys and pedal, close Modula normally and wait for the process to exit. Reconnect the interface, confirm the intended Windows playback and recording endpoints, and test playback in Windows. Relaunch Modula with those endpoints, reselect MIDI and verify one quiet note and its release. If owner shutdown stalls, retain the shutdown message and avoid starting a second instance. This procedure starts a fresh session and has not been physically qualified for this failure.

## Windows NOJU audio crackles

The operator heard occasional minor audio crackles during physical MIDI
keyboard validation. Playback passed, and preset selection and ergonomics
were accepted for development. The source of the crackles remains
undetermined. A future investigation should distinguish audio driver
behavior, missed rendering deadlines, UI activity and preset changes.
[NOJU-001D3A results](NOJU_001D3A_RESULTS.md)

## Windows WinMM lifecycle

The SDL main thread starts the selected WinMM ports before it starts the audio
owner. It waits up to five seconds for MIDI readiness while pumping window
messages and gives quit priority over readiness. During shutdown it closes
MIDI traffic, joins the audio owner, then requests WinMM port shutdown and
observes a separate five-second acknowledgment deadline. These budgets bound
failure reporting and follow the existing M2-001E policy. Synchronous driver
calls can outlast either deadline.

The WinMM worker retains port ownership throughout. A late driver return can
complete cleanup, and main releases the session handles only after confirmed
port release and worker exit. A failed port close keeps the worker and its input
notification target alive with traffic closed and restart disabled. While
release remains unconfirmed, main continues to pump window messages without
running LVGL. A failed message wait uses the existing 100 ms sleep fallback.
The process may remain resident indefinitely. An ordinary quit
with confirmed cleanup can return zero. A timeout or a lifecycle error produces
a nonzero result if cleanup eventually completes.

The WinMM harness closes admission and quiesces audio routing before injecting
an input close failure, then posts `MM_MIM_DATA` to the retained callback thread. It
checks that the worker removes the message without publishing RX or calling
the audio routing hook, that session handles remain valid, and that restart is
rejected. The SDL fault harness injects a session handle close failure followed
by three failed message waits. It checks that each failure requests the sleep
fallback before another wait. Both terminal cases run in bounded test processes.
The focused WinMM suite, both standalone retained-session cases, and all 15
SDL lifecycle cases passed. Native Windows Debug and Release built successfully.
The operator confirmed that both remaining Windows Release playback tests,
`test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`,
passed. The WinMM software lifecycle correction received human acceptance.

[D3B4B/C](NOJU_001D3B4_RESULTS.md#d3b4c-native-removal-handling) superseded candidate staging and the initial disconnect failure. Physical switching between two distinct inputs still needs evidence. Verify stale-event isolation, note and pedal release, failed replacement, reconnect and explicit reassignment with both devices.

Modula 1.0.0 release qualification still requires supported WinMM devices in
input-only, output-only, and duplex operation. Verify physical note and sustain
input, outbound bytes at a receiver or loopback, close during live traffic,
and immediate reopen after confirmed release. Exercise unavailable ports and
device disconnect with traffic active. Record the device and driver versions.
The two playback smoke tests require a working audio endpoint and exercise
scripted notes. Synchronous WinMM calls and the separate Miniaudio driver-stall
limits remain open.

## R11 host lifecycle startup assertion

**Current disposition.** STABILITY-001B corrected the reproducible polling race in the Windows mock. The original assertion reports below lack definitive attribution. Neither those reports nor the mock correction establish production timing. Qualify the actual R11 owner and retain the Windows bounded acquisition risk.

The C1 full host suite once failed the synthetic instrument's startup
assertion before fault injection. The full-suite rerun passed. The exact
subtest passed 30 isolated runs. Running it with the preceding owner-cycle
test produced one startup assertion in the preceding test across 30
runs. An additional diagnostic sequence hit its process limit after 14
passes. Neither failure captured a startup error code. The cause remains
open. The harness uses a synthetic instrument and omits NOJU and AMY's
queue implementation. Retain this evidence and capture the startup
result and lifecycle state on recurrence. Existing target qualification
gates still apply. [NOJU-001C1 follow-up](NOJU_001C1_RESULTS.md#r11-host-startup-assertion-follow-up)

During C2, the R11 host suite also intermittently failed the synthetic
owner-state assertion in `main-restart-failure` at `test_native_main.inc:214`.
The same executable passed that scenario in isolation. This scenario leaves
the pre-render hook unset. Its cause remains open alongside the earlier
startup failure. [NOJU-001C2 validation](NOJU_001C2_RESULTS.md#build-and-memory-results)

[STABILITY-001 and 001B](STABILITY_001_RESULTS.md) reproduced missed
render-lock acquisition during synthetic activation and restart. The
Windows mock now uses a timed mutex. ESP-IDF already uses a timed
FreeRTOS take. The exact historical assertions lack sufficient evidence
for attribution. Native Windows AMY still polls during bounded control
acquisition. Capture stage, result, owner state and first fault if a
production startup or teardown fails.

## Xtensa compiler crashes (unresolved)

The [compiler comparison](STABILITY_001_RESULTS.md#xtensa-compilation)
found identical outputs with one and eight jobs, direct compilation and
isolated cold and warm caches. Both R11 profiles built twice with stable
image hashes. Preserve the original reports. Separate ccache temporary
file permission failures have a known explanation and do not establish
the cause of the reported compiler crashes.

### Capture on recurrence

1. Before retrying, save the console output, local timestamp, Git SHA and
   dirty state, build directory, profile and job count. Copy the IDF
   `log/` directory, `compile_commands.json`, `build.ninja`, `.ninja_log`,
   response files and any compiler dump or preprocessed input to a fresh
   ignored evidence directory. Retain the first failure even if a retry
   succeeds.
2. In the workspace IDF shell, copy the full failing command from the
   Ninja failure block. Recover it with `ninja -C build/native-validation
   -t commands <object>` if needed, substituting the affected build
   directory and exact object target. Record working directory, launcher,
   compiler path and version, ccache configuration and stats. The compile
   database can omit the launcher.
3. Capture available RAM, committed bytes and commit limit, free space on
   the build and temporary volumes, and process count and working sets
   for cc1, cc1plus, ccache and Ninja. Sample before and during a monitored
   replay. Preserve relevant Application Error, Windows Error Reporting,
   WHEA and resource exhaustion entries with timestamps.
4. Replay just the saved command in the same directory after preserving
   its outputs. On Windows, save the single trusted compiler invocation
   as `command.txt` in the evidence directory. Run this snippet with the
   workspace Python from the original working directory, adjusting the
   path. It captures raw streams and the launched process exit status.

   ```python
   from pathlib import Path
   import subprocess
   evidence = Path("../xtensa-incident-01")
   command = (evidence / "command.txt").read_text(encoding="utf-8-sig").strip()
   with (evidence / "stdout.bin").open("xb") as out, (evidence / "stderr.bin").open("xb") as err:
       result = subprocess.run(command, stdout=out, stderr=err, shell=False)
   code = result.returncode
   (evidence / "status.txt").write_text(f"{code} (0x{code & 0xffffffff:08X})")
   ```

5. Distinguish the IDF/Ninja exit from the launcher and direct compiler
   exits. Repeat without the launcher and then with an isolated cache,
   keeping separate records per attempt. Compare the failing unit and
   diagnostics before changing concurrency. Keep the original cache,
   toolchain and dependency pins intact.

## R11 hardware qualification and activation

[Supervised NOJU development accepted](B3C_RESUME_001_RESULTS.md#supervised-r11-session-2026-12-28). Compare the quiet Init note against a level reference before considering gain changes. Preserve the one busy edit, retry and capture gap. Use on-board traces and operator observations for redraw, PANIC and software timing checks, including the observed 223.864/104.855/2.092 ms handler/flush/writeback peaks. Include scratch and fault windows only with specific approval.

The tested Direct PSRAM R11 configuration has conditional development
acceptance. Stage 2D background-only bounce is the validated development
fallback and the native scanout default. The following items remain open.

| Deferred item | Remaining evidence or decision |
| --- | --- |
| **P3 — optional external measurements** | Unmeasured, low priority. No 1.0.0 gate or prerequisite for B3C → B4 → B5, activation review or distribution. If useful later, use an oscilloscope, logic analyzer or optical setup to characterize I2S clocks, samples and residual output after faults, LCD line/frame continuity, touch-to-visible and input-to-sound latency, interrupt masking and absolute interrupt latency. No measurement campaign scheduled. |
| Software timing and display tails | Review the impact of the 670.946 ms LVGL handler, 101.570 ms flush and 95.224 ms cache API peaks. The 670.946 ms peak shares a reporting window with the first scratch operation. Exact overlap is unknown. The latter two lifetime maxima appeared in separate report windows more than four minutes after the last scratch operation. |
| Isolated Reference short note | Retain the report as unresolved. The later observed workloads with active notes had no reported recurrence. Review listening and software evidence. A wire capture is optional. |
| **Major: runtime UI faults and owner response** | [#23 offline evidence](R11_RUNTIME_001_RESULTS.md) covers first-fault notification, cooperative audio stop, release and retention. Qualify actual panel and touch shutdown, audible silence and software stop state, failed release and late callbacks on the production path before activation. |
| Full qualification and production audio activation | Agree on the supported R11 operating envelope and close its functional hardware, fault-handling and software timing gates. Obtain separate approval for activation. Keep production audio OFF and keep MIDI, USB host, AMY file hooks and OTA confirmation inactive in the meantime. |

[B3C validation and consolidation](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review)

The default native profile keeps audio disabled and uses Stage 2D bounce.
The terminal UI policy stops audio when enabled because independent user controls remain unqualified. Prior supervised hardware evidence covers the earlier diagnostic path. Production hardware acceptance remains open.

## End-user installation and recovery

[R11-NATIVE-001 #13](https://github.com/fredmerk/tulipcc/issues/13) is required for 1.0.0. The [installation audit](R11_NATIVE_001_RESULTS.md) was accepted in #13. [Offline package evidence](R11_NATIVE_002_RESULTS.md) was integrated in #22. Prove standalone installation without a preinstalled Tulip application or filesystem image. Retain supported ROM, bootloader and OTA infrastructure and verify recovery independently of successful Modula boot.

The [B3C-2c lab workflow](M1_012B3C2C_VALIDATION.md) uses a known R11 and
verified local backups. End-user installation remains deferred during
development. The compatibility, installation and recovery prerequisites
below block the [dual-target 1.0.0 release](../ROADMAP.md#m4--modula-100-native-windows-and-tulip4_r11).

| Deferred issue | Required before end-user activation |
| --- | --- |
| Reversible OTA installation | Define transactional installation, boot selection and rollback. Validate interruptions and failed first boots. |
| Safe return to original Tulip | Define and verify recovery to a compatible original application, including recovery when Modula cannot boot. |
| OTA image validation | Verify integrity, exact length and slot fit, target/board compatibility and bootloader/partition compatibility before activation. |
| Persistent user data preservation | Define storage compatibility and migration across both products, validate preservation and restore, and cover power loss and newer user data. |
| Hardware and software compatibility baseline | Publish supported board and chip revisions, flash/PSRAM, security configuration, bootloader, partition layout, original Tulip versions and supported storage formats. |
| Installation disclaimer and risk acceptance | Document supported scenarios, possible data loss, backup and recovery prerequisites, and obtain explicit acceptance before installation. |

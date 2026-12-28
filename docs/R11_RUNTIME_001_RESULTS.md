# R11-RUNTIME-001 — offline owner supervision

[Issue #23](https://github.com/fredmerk/tulipcc/issues/23) · [Execution model](architecture/EXECUTION_MODEL.md) · [R11 gates](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)

**Review candidate.** See [conditional review follow-up](#conditional-review-follow-up) for the current revisions and results. Initial campaign below. Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 offline. Fast-forwarded to accepted main `f808660587b35439f0d7be438c02e10c474e5d24`. Production changes tested at `783135d7a74a5b2dcea8c089c80bbd6d58b95d23`, tracked tree clean, QA dirty flag true for unrelated untracked editor settings. AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`, IDF 5.4.1, Xtensa GCC 14.2.0, Windows GCC 15.2.0. No device operation, activation, package refresh or deployment.

## Conditional review follow-up

[Owner review](https://github.com/fredmerk/tulipcc/issues/23#issuecomment-8150709086) of `ea7be3fea3fec37592897537a51d1105e3e78881`. Both concerns reproduced against that production code. This section supersedes the initial measurements below for the affected paths only. Same branch, version, pins, Windows host and offline R11 profiles. No Full rerun or hardware operation.

### Second fault before confirmation

The [backend regression](../tools/test_esp32_amy/test_native_main.inc) trips overload on the fill task. The test instrument consumes its RAM selection on successful activation, then synchronously waits for the actual short-write error notification before returning control to the owner's health check. On the reviewed code the second restart missed RAM activation. A supplemental local replay linked the Windows Debug AMY/NOJU objects to native_main and native_audio with an offline backend adapter, injecting I/O failure at the first post-activation status check. The real engine replay showed storage calls increasing from one to two and dirty becoming false.

[The owner](../tulip/esp32s3/native_audio.c) now re-arms the existing selection before releasing any active instance on a backend fault. This deliberately preserves the RAM sound across fault types. Normal startup, ordinary recall and explicit stop are unchanged. No extra snapshot or state. The retry passed with OVERLOAD retained as first cause, I/O visible during the failed attempt, and a third fault exhausting the original two-restart budget.

The [real engine regression](../tools/test_amy_core.c) exercises a second RAM activation with a storage spy. It verifies the selected slot, pan 17, latent width 37, dirty status, all 36 assignments, silence for 128 blocks, fresh Note On/Off, silent tail and an unchanged saved reference after undoing only the edits. PCM signature remained 15619133151748857004. The supplemental owner replay now kept one storage call throughout. Repeating with a named user sound in slot 127 kept the name, selection and dirty state, four storage calls before and after recovery, and the original saved targets 12 and 26. This supplemental check used a disposable host store.

### UI failure after terminal audio

Both new late-fault cases originally reached the parked main task without observing the UI failure. [Main](../tulip/esp32s3/native_main.c) now shares the audio-off notification wait after terminal audio recovery. A stale backend wake cannot trigger cleanup. The first sticky UI error wakes the owner and is reported separately from the original audio cause. The terminal path checks existing audio ownership without another stop attempt or budget reset.

- After two restarts and terminal release, a stale wake followed by coalesced UI notifications reported ESP_ERR_NO_MEM (257) and the earlier I/O fault (-16). Exactly one UI shutdown and platform cleanup ran, with both volumes unmounted.
- With a stalled renderer and all three release attempts consumed, the same UI error and the initial timeout (-14) were recorded. The owner retained the instrument, tasks, core, storage and platform. No UI teardown or automatic retry. Only the fixture released the barrier and performed explicit final cleanup.

### Focused verification

Production and real-engine checks at `f64c933738e24619d3076193e20d2a4be006c9ac`. Pre-existing untracked editor settings remained. An initial local launcher quoting error stopped before running tests. The corrected launcher reused the existing Invoke-ValidationStep checks. Run `2b53d503-13eb-463d-851f-c3b6d26342c1` passed amy-core (4.18 s) and both R11 builds (50.86 s and 46.46 s). The first esp-host-audio run failed because the new mock intercepted an unrelated timed legacy wait. Scoped injection to main scenarios only. The complete affected step passed in 54.23 s, 45 UI/startup cases and 17 backend invocations, all ten required markers exactly once, no skips (run `16203265-79f6-413b-84fd-6c0ee6e73b1b`). The test-only edit was present during the rerun and committed unchanged at `4d1366009b5bf7c4feb7e3c7bcaf6d5f04637549`. No production input changed during these checks. Other results use the previously accepted profile record below.

```powershell
python -B tools/test_esp32_amy.py main-mixed main-late-ui main-late-retained
python -B tools/test_esp32_amy.py
python -B tools/test_amy_core.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native -NativeAudio -NativeValidation -NativeQualification -NativeScanout DIRECT_PSRAM -ValidationWorkload LOCAL
```

| Offline R11 | BIN bytes | Change vs reviewed / main | ELF text / data / bss | Change vs reviewed |
|---|---:|---:|---:|---:|
| BACKGROUND_ONLY audio off | 1,176,912 | -16 / +736 | 545314 / 631488 / 1773377 | -8 / 0 / 0 |
| DIRECT_PSRAM LOCAL qualification | 1,188,080 | +48 / +1,072 | 554086 / 633884 / 1778057 | +52 / 0 / 0 |

The two production files changed by 24 insertions and 10 deletions. No added task, queue, polling, storage format, dependency or retry budget. Respective bootloader, table and effective SDK configuration hashes match the previous builds. Earlier warnings and physical limits remain open. No integration or activation approval is implied.

## Reproduction and decision

1. The old UI worker notified main at startup only. In the gated host overflow replay, 32 accepted touch changes and the refused release ended in ESP_ERR_NO_MEM with **zero pending owner notifications** after join. The owner could continue to treat the UI as healthy.
2. The real pinned AMY failsafe clears deltas and **queues** its destructive reset. Its existing hook runs before queued work is necessarily applied. With six held voices, sustain, a pending note and an unsaved edit, two further Windows engine blocks removed instrument 1. NOJU still reported Init and dirty. Rebuilding immediately in that callback could race the queued reset.

### Terminal UI

[UI task](../tulip/esp32s3/native_ui.c) latches the first runtime error, including the original cache writeback result, and closes touch publication. Overflow discards the invalid backlog. The task gives the existing main task a notification before synchronous cleanup. Final panel and touch status are independent acknowledgements. The owner checks sticky state around its waits. Coalescing, late readiness and a later panel delete failure cannot overwrite the first cause. A slow successful handler leaves audio alone.

[Main](../tulip/esp32s3/native_main.c) also supervises the default audio-off build. There is no qualified independent user control path. Terminal UI failure therefore takes precedence over audio restart. It fails the platform gate, requests cooperative audio release if enabled, then requires both consumers and panel release before display teardown and storage/platform cleanup. Failed release retains dependencies. An ambiguous driver state cannot trigger a restart. UI-only overflow now gives two notifications by display join, before a possible separate touch acknowledgement. No display restart, forced termination or reboot.

The existing limits remain three release attempts per episode, one second between retries, two restart attempts per audio session and 15 seconds for the UI shutdown wait. A synchronous SDK call may outlast a caller budget. Fatal LVGL assertions, CPU lockups and failures outside the reporting interface have no new recovery guarantee.

### Destructive overload

The [pinned staging tool](../tools/prepare_amy_core.py) uses the existing ESP overload hook only for the supervised configuration. When the real threshold trips it routes directly to the backend first-error latch and stop request (-18). This avoids enqueuing a destructive reset and warning tones or printing in the render task. The backend posts the existing fault bit once. The owner performs a checked cold reset through normal release and startup. Legacy and Windows failsafe behavior remains available for the actual reset regression.

[Audio service](../tulip/esp32s3/native_audio.c) reports FAULTED while the owner still owes release. Only the serialized owner admits lab controls. A racing already-admitted edit can finish on the old instance. Its last accepted target survives, rejected edits do not. The old core and pending events must be released before opening another. Lab console input discards partial commands and drains stale bytes in bounded nonblocking slices until empty, preserving complete stop requests. External MIDI remains off.

[NOJU](../tulip/shared/modula/noju_module.c) keeps one slot index across overload teardown. Its existing current and saved sound objects retain edits, latent values, filters, name and dirty comparison. Activation reuses format_patch and amy_voice_open. There is no overload fallback to Init, preset read, write, preference change or note replay. A failed activation leaves the resume slot available for a budgeted retry. Explicit stop cancels it. A successful backend submission plus confirmed module activation and healthy backend/UI are required to report running. Exhaustion leaves the service stopped or retained. Audio can be interrupted during recovery. No promise of gapless fault handling.

## Validation

From the Windows repository root:

```powershell
python -B tools/test_esp32_amy.py ui
python -B tools/test_esp32_amy.py main-overload main-ui main-ui-retain main-ui-recovery main-ui-stall
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Quick
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full
```

- Development Quick passed 6/6 (51.35 s). [Real AMY regression](../tools/test_amy_core.c) also runs through Windows coverage. The real destructive reset is followed by checked unload, core replacement, injected oscillator allocation failure, inactive recall/edit rejection and retry. Checked six voices × six assignments, pan 17 and latent width 37, dirty selection, silence for 128 blocks, fresh Note On/Off and a silent tail. Fresh PCM signature 15619133151748857004 in Debug and coverage. The coverage run measured 650.4 µs for the offline rebuild including the failed attempt. This excludes I2S and scheduler release.
- [Host suite](../tools/test_esp32_amy.py) runs 16 UI cases, 14 UI startup/cleanup cases, 15 audio-off owner cases and 14 checked backend invocations including five new main scenarios. The concurrent backend uses production staged api.c/i2s.c, native owner and module slot with engine leaves and drivers mocked. A fill-task injection trips the actual threshold logic three times. Verified one notification per start, revoked state, stale wake, two restarts then terminal release. Tested UI-only fault, coalesced short write and panel retention, UI failure during recovery, locked render and missed stop acknowledgement. Existing delayed release, contention and startup paths stay in scope.
- Supplemental local probes under ignored build/runtime used the existing LVGL archive and cache shims for direct viewport regression (one allocation failure point), and linked native_main and native_audio to the Windows Debug engine with an offline backend adapter. The latter forced the legacy destructive reset, checked RAM recovery and silence, played a fresh note and then injected UI failure during a second sustained six-note chord with a queued edit. Two starts, two confirmed releases, no recovery storage access and one platform cleanup. These supplemental probes used mocked hardware, independently of the profile counts. Initial probe links needed the two font objects and a distinct mock store symbol.

## Host comparison

Nine alternating trials per revision using the same Windows Debug objects and GCC -O0, recompiling the NOJU module from each revision. The common test body warms 40 blocks, then performs one accepted pan change and one render per block with six voices and sustain for 256 blocks. Medians of run means except the worst single block. Reset timing includes two following blocks on the unchanged Windows failsafe. Wall times include scheduling noise.

| Measurement | Main | Candidate |
|---|---:|---:|
| Render mean / worst µs | 70.04 / 421.0 | 70.64 / 151.4 |
| Control mean µs | 5.14 | 4.82 |
| Legacy reset + two blocks µs | 64.0 | 65.3 |
| Peak sampled delta depth / rejected edits | 6 / 0 | 6 / 0 |
| Tracked AMY heap bytes / timed allocations | 117,876 / 0 | 117,876 / 0 |

Both remain below the 5,805 µs block period in this sample. The [accepted Windows Release workload](NOJU_001D3B5_RESULTS.md) measured 33.8 / 273.6 µs mean / peak. Full measured 32.5 / 219.5 µs Release and 82.9 / 516.3 µs Debug over 1,063 blocks each. Both received 336 and sent 16 with zero drops, no over-period renders and no start gaps above 1.5 periods. Sampled Release peak private memory remained 6,068 KiB. Paced Release storage-barrier replay saw queue peak 18, zero wrapped render malloc calls and 73.1 µs peak route time. No inference about board timing or end-to-end latency.

### Profile record

Full `50aea528-e575-4da3-ac6d-598cb72c6c93` at 783135d7 **failed the result contract** after 401.47 s. 21/22 steps passed, zero skips. The host audio executable passed all assertions and exited zero, but two distinct UI cases emitted the same success line. The validator correctly required exactly one occurrence. Commit `4e21bdbb0df074e653db7ee29f43d6a4a1c6d17e` changes only which success line the racing case prints. The first attempt to load the validation function was blocked by the shell execution policy before tests ran. With the documented process-only PowerShell flags, the complete esp-host-audio step passed all seven original required patterns exactly once in 48.32 s (`124df450-4fe0-4f61-a97a-00cfaef93483`). No assertion or validation rule relaxed. Reused the other 21 results. No second Full run. Both R11 builds and the 556-case gain gate (zero soft, hard or rail hits) passed in Full.

## Linked resource changes

Compared with [accepted main images](NOJU_001D3B5_RESULTS.md#r11-and-remaining-gates) using Xtensa size/nm, Windows section size and file lengths. Values in bytes.

| R11 profile | BIN main → candidate | Delta | ELF text / data / bss | Section deltas |
|---|---:|---:|---:|---:|
| BACKGROUND_ONLY, audio off | 1,176,176 → 1,176,928 | +752 | 545322 / 631488 / 1773377 | +648 / +96 / +16 |
| DIRECT_PSRAM LOCAL, qualification audio | 1,187,008 → 1,188,032 | +1,024 | 554034 / 633884 / 1778057 | +892 / +128 / +16 |

The native link retains the owner even with production audio off. New named state includes the supervisor handle and sticky error (4 bytes each), resume slot (4), and two one-byte qualification flags. Direct scanout retains a 4-byte SDK result instead of a boolean. Aggregate section changes include alignment and diagnostics. Windows Release PE 12,056,189 (+596), .text 747,712 (+144), .rdata 4,423,808 and .data + .bss 71,264 unchanged. No new runtime task, queue, allocation in rendering, callback I/O, affinity change or new driver wait. The audio-off owner waits on notification in place of parking permanently. Cold recovery reuses the existing task lifecycle and owner-side allocation. Control stack margins on hardware are unmeasured.

Both effective sdkconfig, partition tables and respective bootloader hashes match the [audit inventory](R11_NATIVE_001_RESULTS.md#offline-inventory). Existing unknown Kconfig symbols XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND, CMake developer warnings and Windows AMY pointer-size warnings remain. The #22 packages still identify earlier images. No hash allowlist is needed by runtime QA.

## Open before hardware acceptance

Retain the [#20 evidence and limitations](B3C_RESUME_001_RESULTS.md) and [B3C-2c release/retention evidence](M1_012B3C2C_VALIDATION.md). After separate approval, capture I2S, LCD, touch, interrupt and control timing through healthy six-voice edits, terminal scanout failure, release refusal, sustained overload and restart exhaustion. Verify actual stop latency, wire silence, no stale note or pedal, fresh note response and stack/heap margins. Probe real USB/MIDI producer shutdown only at its approved gate. The lab console drain is compiled offline, without a physical UART test. This work does not qualify B3C, B4, B5, M2-001H or #13, enable production audio or confirm a trial image. Stop for human integration review.

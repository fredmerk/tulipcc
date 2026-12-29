# R11-PLAYABLE-003 | MIDI IN TRS and Hold STOP

[RC1 qualification, host measurements and remaining physical checks](RELEASE_QUALIFICATION_001_RESULTS.md)

## Internal candidate scope and evidence, 29 December 2026

[Freeze and checks](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191622460) and [internal lot](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191731893). Windows x86-64 Release and TULIP4_R11 Writes share the UI. The lot label is Modula 1.0.0-rc.1 internal. Embedded VERSION remains 0.0.0-dev. The following contract supersedes earlier UI numbering, touch admission and trial plans in this report. Historical measurements retain their original labels.

* Display slot + 1. Factory 001–064 is read-only, with 001 Init, 002 Bass through 016 Night Bloom and 017–064 EMPTY. User 065–128 is writable in disk mode. Accept decimal 1 through 128 before subtracting one. Keep name search, visible occupancy and explicit overwrite confirmation. Preserve existing names including legacy names, IDs, files, preferences and wire programs. No migration.
* The owner handles local and MIDI selection identically. Programs 0/63/64/127 display 001/064/065/128. EMPTY and INVALID show the position and apply original Init without committing the fallback. A malformed request leaves the sound alone. Reset reloads the acknowledged sound strictly. [Startup recovery](ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery) can repair a value in memory without rewriting the record.
* [Source exclusion](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8182079548) closes ordinary R11 touch admission, drains the queue, loads and reopens on terminal acknowledgement with release required. PANIC and Hold STOP remain available. The audio and MIDI paths keep their existing budgets. An outside press dismisses the current menu without invoking the control beneath. Tap the footer version for build identity.
* [Volatile 3a2df2cd](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8160162215) received a favorable report for +/− and editing. Writes 8aa22d88 had intermittent touches. [Save survived a reboot](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8183391487) on that build. [CAL 09](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8187470031) established the preferred 1024 × 600 rank 1 profile on one unit, checked after a power cycle. Direct coordinates depend on the controller configuration. Verify GT911 compatibility and independent restoration with Tulip under #13.
* [Writes dea6d9c2](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191375006) was written and verified. Its 20-second trace establishes platform, storage, display, touch and audio readiness with later startup still pending. Fred reports continuous MIDI loops, preset changes and edits working well. No measured duration or counters accompany that observation. Keep individual READY/Disk, WRITES detail, navigation, outside dismissal, PANIC, Save/restart and transport checks separate from that report. No board observations transfer to the renumbered build.
* Keep [#29 voluntary shutdown](R11_PLAYABLE_002_RESULTS.md), formal B3C → B4 → B5 and both release qualifications open. Host PCM, mock transports, simulated shutdown and offline images cannot establish physical deadlines, latency, listening quality or resource margins. See the [release contract](../ROADMAP.md#release-contract-and-remaining-work).

## READY and LOADING | historical 29 December review

[Human specification](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8179080904). Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 offline (ESP-IDF 5.4.1). Branch `task/30-r11-playable-003`, base `922009541e6bcafa883a79b6172965b8c515c8d6`, tested [52dbdfd8](https://github.com/fredmerk/tulipcc/commit/52dbdfd8b428676305c4d3035a3864396450746f). Tracked tree clean, Git dirty from the existing untracked `.vscode/settings.json`. The report and roadmap follow in a documentation commit. Earlier records below describe previous decisions. **Stop for human review.** No board or serial access, flash, reset, activation, restoration, partition or bootloader changes, distribution or main integration. Physical Writes stays on hold. Keep #29, #30, #13 and the physical gates open.

### Behavior and concurrency

* Replayed two taps with the first request outstanding, then MIDI 004 before LVGL readback. At the base, the second tap later selected 002 in RAM and Writes. Now the second tap is discarded and both show and play 004. This reproduces a deferred selection on the host. It does not establish why the operator experienced intermittent taps or lag.
* [The shared view](../tulip/shared/modula_ui/noju_view.c) enters LOADING in the LVGL click or selection callback. It disables navigation, flushes the indication before handing off the request and uses the transparent top layer to intercept contacts. PANIC remains above it. A captured press waits for release even after READY. [R11](../tulip/esp32s3/native_ui.c) consumes the bounded backlog under this protection before applying readback, retaining normal overflow recovery and Hold STOP checks. SDL processes queued events before the LVGL timer. Only the sent token completes a load. Owner shutdown cancels the transaction. Save uses its own completion and remains unavailable in RAM.
* [The serialized owner](../tulip/shared/modula_ui/noju_owner.h) accepts zero-based Load slots including 000. The published cursor and result describe the last navigation. The preset ID and values describe the actual sound. EMPTY and INVALID now recall original Init. Other errors try Init and show ERROR. A refused fallback reports failure. A fallback preserves any pending startup selection and marks the sound switched for concurrent Save. Factory data, strict Revert, explicit Saves to 064–127, synthesis and the bank remain unchanged.
* Within a MIDI batch, programs execute in wire order. A touch load serviced after the batch wins over those programs. A subsequent program wins even before UI readback and retains the terminal UI token. No admission fence or artificial Note Off for loads. R11 already calls owner service after at most 32 UART bytes and 64 ingress items, even with more queued. Windows services controls before waiting again after at most 64 messages. A 64-byte UART burst acknowledged the load with 32 bytes still queued. No starvation reproduced. Retained the event relay and budgets without polling or new tasks.

### Load measurements

[Debug pointer bench](../tools/test_esp32_midi/test_play.c) with the real LVGL input path, simulated UART, actual NOJU and offline AMY. Six keys held for half the run, then released under sustain. Verified PCM on every block and silence after pedal up. Six bank-select messages per 256 frames at 44.1 kHz give 3,100.78 bytes/s of simulated wire time (99.2% of 3,125). Each mode delivered 3,072/3,072 with zero receive errors, 64/64 loads and zero renders over 5,805 µs in 512 blocks.

Mean / maximum in µs from the start of the simulated tap, with render measured separately. The synthetic 15 ms finger interval advances LVGL ticks only. The host calls exchange directly and completes partial flushes in memory. These timings exclude real frame scheduling, panel scanout, TRS transmission and DMA.

| Mode | Loading label | Loading flush | Owner ACK | READY flush | PCM render |
|---|---:|---:|---:|---:|---:|
| RAM | 26.35 / 53.70 | 238.55 / 568.30 | 253.76 / 604.30 | 644.34 / 2589.70 | 48.97 / 154.70 |
| Writes | 27.62 / 57.10 | 247.04 / 478.50 | 263.02 / 503.10 | 637.46 / 2077.60 | 52.63 / 308.40 |

For a like-for-like check, a separate local Debug RAM probe rebuilt the view and Playable owner from each revision against the same host objects. It alternated 000 and 001 for 64 taps under the same 512-block load and explicitly flushed both versions before handoff. Seven runs per revision, alternating order. Median of per-run means / largest observation in µs. All 14 runs had zero losses and zero late renders.

| Host stage | 92200954 | 52dbdfd8 |
|---|---:|---:|
| Tap to label | 24.59 / 298.5 | 32.74 / 212.1 |
| Tap to indication flush and submission | 176.95 / 708.2 | 264.20 / 829.7 |
| Tap to ACK | 194.04 / 752.8 | 283.06 / 890.8 |
| Tap to settled UI flush | 1689.79 / 3408.9 | 1989.29 / 5797.9 |
| Render only | 66.08 / 371.9 | 69.50 / 351.9 |

The extra visual feedback and transaction increased measured UI work in this comparison. The largest UI observation approaches a block period. Rendering runs independently on the product. Physical responsiveness and deadline margins remain unknown.

* Both modes exercise 128 positions in each direction, delayed acknowledgement, repeated taps, master, menu, a queued press/release at readback, an unrelated publication, rejected load, cancellation and resume, PANIC and a held STOP contact across acknowledgement followed by deliberate stop. The Writes fixture blocks Save, selects its busy target, completes Save before a different load, refuses both load and fallback, then recalls the saved sound. [Windows](../tools/test_noju_controls.c) also covers numeric and name lookup, invalid records, live parameters, concurrent persistence and restart. UART faults, scanout faults and USB teardown failures remain separate injected cases.
* Relative to the [previous Full](#resources-and-offline-validation), the smaller four-byte/event-pair loop measured 4.47 → 1.47 and 1.66 → 1.71 µs to control, 79.05 → 49.45 and 47.85 → 47.25 µs per block (RAM, Writes). Release combined render mean/max 39.1/214.3 → 36.4/347.3 µs, 1,063 blocks, 336 RX and 16 TX, no losses, overruns or gaps above 1.5 periods. The live controls probe rose from 53.87/169.30 to 122.94/457.90 µs, zero overruns. Ten-control readback 36.50/51.88 → 35.45/53.01 ms across 64 batches. Host timings vary with scheduling. Separate WinMM saturation RX 2,240/2,240, p95 0.022 → 0.063 ms. TX lost 12 → 6 of 2,240 with zero TX errors. R11 Playable has no TX.

### Resources and builds

* Product +166 / -77 lines in seven files, tests +210 / -18 in two. Release Windows linked text 5,275,928 → 5,276,876 bytes, data 68,208 and BSS 3,072 unchanged. Host snapshot 1,412 → 1,416 bytes, session 4,448 and job 88 unchanged. Combined sampled private peak 6,084 → 6,068 KiB with 129 handles before and after. No render allocations recorded during paced Save. Release LVGL peak rose from 75,095 to 91,272 bytes when the test opened three searches without a frame between cancellations. A local replay restoring one frame after each of those three cancellations allowed asynchronous panel cleanup and measured 75,183 (+88), with 63,046 in use at the open dropdown in both new runs. Retain the higher stress peak for review.
* Both Playable builds use 48,396 static DRAM bytes (+8, data 11,612 and BSS 36,784), IRAM text unchanged at 70,147. No additional task or queue. Main, display, USB, relay and optional writer stacks remain 16,384 / 8,192 / 4,608 / 2,048 / 8,192 bytes. Replaying Writes compiler commands with `-fstack-usage` on both revisions gave unchanged individual frames in bytes for owner service 2,512, start 2,368, finish job 1,456, view sync 1,520, take request 32, exchange 400 and play service 48. New navigate and touch drain each use 32. Nested calls, including the explicit LVGL refresh, are outside these estimates.

Built Volatile and Writes sequentially using a build-local copy of [.vscode/Build-Tulip.ps1](../.vscode/Build-Tulip.ps1) pointing at the original Enter-TulipIdf.ps1, with `--ccache` and isolated `build/nav-volatile` and `build/nav-writes` outputs. Checked image magic, size below 0x390000, appended digest, ELF binding, project version, UART console, compile database and symbols. Both Playable sdkconfig files and partition tables match the corresponding fix-* builds byte for byte. Only Writes links native preset storage among the two variants. Both references exclude Playable, TRS and USB host installation. The old fix-* image hashes still match the previous report. IDF warned about XTAL_FREQ_AUTO, SPIRAM_CACHE_WORKAROUND and enabled experimental audio. Generated CMake VerifyGlobs also warned about a Windows path escape. Both clean output directories built successfully.

| TULIP4_R11 application | Before bytes | After bytes | Delta | Candidate modula.bin SHA-256 |
|---|---:|---:|---:|---|
| Volatile | 1,304,336 | 1,304,960 | +624 | `565406ce051bbb7266d950c93a2e3726492c8e6119cfca1746663e5131fa0d7c` |
| Writes | 1,306,208 | 1,306,816 | +608 | `2200344fe9d053c0fdb8b7fa9f1fd6b7cbba88f655ebc5ff67c7f557b5b76186` |
| Default | 1,178,112 | 1,178,112 | 0 | `31226960c6faa204cbf717871f23f327b1140b2984c858ccf2717188658290ee` |
| Direct LOCAL qualification | 1,189,296 | 1,189,296 | 0 | `6bbb7494934c5274d4c05993ba465b6ae9a87f0409c96d439ad42a1bc0594e29` |

### Automated validation

The targeted Debug suite passed. The initial base replay passed both pointer cases but later failed the single WinMM discovery read at test_noju_controls.c:684. This did not recur on the candidate. During development, old gap expectations were replaced with checks of the selector and actual Init. The pointer fixture also needed top-layer layout before PANIC hit testing. Sandbox write denials on local caches and compiler temporary files were resolved by rerunning with workspace access.

From the repository root, use Windows PowerShell 5.1 and the [documented profiles](WINDOWS.md#validation-profiles).

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python tools/test_noju_controls.py debug
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full -SkipAudioReason "Issue 30 offline only - no physical audio endpoints"
```

Full run `53e9e43e-f316-4323-a562-b797e3f755d8` in 527.22 s. **INCOMPLETE, 23 PASS, 0 FAIL, one allowed SKIP**. Coverage ran with the two physical desktop playback cases excluded (LVGL MIDI and mouse/close during a note). Windows lines 3,779/4,720 → 3,828/4,772 (80.2%), functions 340/392 → 344/396 (86.9%), branches 2,899/4,306 → 2,925/4,346 (67.3%). R11-only paths are outside this coverage. Passed 51 UI and audio-off cases, 12 ingress cases, storage remount and protection, shutdown, legacy DMA and license inventory. All 2,670 gain cases passed, zero soft/hard/rail hits. The log matches the previous SHA-256 `82f3d6d7afe5c36ce9bd56cc3b7b19202d00de10a61857274fdf4da64c147d71`.

The Playable host fixture injects the queued gesture at the drain boundary. The real GT911 queue, UART, DMA, physical Hold STOP, listening, display response, flash coexistence, heap minima and stack high-water marks still need separate target qualification. No physical latency or root cause is claimed.

---

## Follow-up to the unexpected stop

**Offline review candidate, no device operation.** [Human review](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8159088599) on `task/30-r11-playable-003`, starting at `8e500f25`. Tested [3a2df2cd](https://github.com/fredmerk/tulipcc/commit/3a2df2cd79b854f9151c67c024d917955cd2b4f3), Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 with ESP-IDF 5.4.1. Tracked tree clean during validation. The pre-existing untracked `.vscode/settings.json` remains local. The report is a separate documentation commit.

### What stopped the sound?

The [physical record](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8158835629) applies only to the previous Volatile image. Notes were audible and silence persisted after an unexpected stop while editing an unidentified parameter. There was no intentional Hold STOP. The log recorded 3,174 messages, zero overflows, one unclassified RX error, zero reported disconnects, `audio=1 usb=1 first_fault=0 trs=1` and platform result 0. It establishes successful teardown. It does not identify the exit reason or link RX to the stop. **The physical cause remains unknown.**

* Reproduced a terminal UI fault on the old Windows bench. Filling all 32 touch entries with a press and motion left no space for release. The former overflow test passed by expecting `ESP_ERR_NO_MEM`. This can end the control loop even with healthy audio.
* [Touch queue](../tulip/esp32s3/native_ui.c) retains its original capacity. At half capacity a trailing movement can be replaced, keeping the original press and release. With the consumer held, 96 pressed positions merge 80 movements. Exhaustion by transitions instead cancels the gesture. LVGL resets its pointer before release, and a contact still down must lift before readmission. The test observes a fresh gesture and no UI fault. A separate real LVGL reset between press and release leaves the preset unchanged.
* The [GT911](../tulip/esp32s3/gt911_touchscreen.c) still clamps calibrated edges to 0..1023 and 0..599. A scan gap over 150 ms cancels a held contact. To accept LVGL long press, the first and latest points must both be inside the STOP hit area, the contact fresh and no cancellation or queued transition pending. Cases cover short press, rejected hold, drag into the target, stale data, timeout and deliberate hold. A genuine scanout error remains terminal. Tests cover panel faults, UI failure during a sustained chord and independent USB/TRS teardown and retention.
* Before releasing drivers, [main](../tulip/esp32s3/native_main.c) reports `Play exit` with reason (hold-stop, ui-fault, audio-terminal, recovery-silence or play-start), UI, scanout, touch startup, first audio fault, recovery, STOP state, merged movements, overflows and resets. `Play TRS` separates notifications, FIFO, ring, full event queue, framing, parity, break, read, flush and other faults. These RAM counters classify observed faults up to the first fence of each incident. No continuous tracing or new persistent writes.

### Preset navigation

Two quick + taps across an outstanding load followed by MIDI Program Change 4 reproduced **cursor 004 with sound 002**. The publication could move the selector while the second request was still waiting. [The view](../tulip/shared/modula_ui/noju_view.c) now preserves that target through acknowledgement. The repeat gives **002 / 002** in both builds. A later MIDI recall moves the cursor normally. Rapid edits can share a pending request. Each accepted step moves the cursor and the latest valid request wins.

The buttons keep their 40 x 36 layout. The 3 px extension on each side gives 46 x 42 targets clear of the dropdown. The header immediately shows the browsed number. For a gap, e.g. `016  EMPTY / 015`, the number on the right is the accepted sound. The [pointer tests](../tools/test_esp32_midi/test_play.c) traverse 128 positions in each direction under sustain, including 127 / 000, all 16 factories and edge taps. The [desktop controls bench](../tools/test_noju_controls.c) also exercises stored slots, EMPTY, INVALID, edited sound retention, pedal, dropdown and direct lookup. No change to the NOJU bank, synthesis, parameter map or storage format.

### UART wake and timing

In [IDF 5.4.1](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_driver_uart/src/uart.c#L1189-L1256), the select callback misses BUFFER_FULL and BREAK. A queue set would require consuming members according to its own selection protocol. The [relay](../tulip/esp32s3/native_trs_midi.c) instead blocks on the existing 16-entry driver queue. It peeks, notifies the same main task and blocks for acknowledgement to prevent repeated wakes on the same data. It runs on main's core (CPU0, priority 2), takes no driver lock across the wait and is deleted before uninstall. No new data queue. Main remains the only reader. It checks at most 32 bytes per pass, fences suspect input, revisits a full fragment or arrival during read and checks faults between passes. The normal wait is indefinite. Other sources still notify the same owner.

* The Windows UART mock runs the actual relay to its blocking points with deterministic scheduling. First fragmented note after idle, notification before wait, arrival during read, isolated BREAK, fault classes, 64-byte burst, stale tokens, switching, PANIC, recovery, sustain and stop are covered. In each profile 512 data notifications grouped into 256 pairs produced 256 relay wakes and zero losses. No periodic TRS wake while idle. Other owner work can still service TRS.
* Supplementary paired Volatile probe using the serial case in both Git revisions, same Debug host objects, nine runs each alternating order. Median of per-run means over 256 four-byte iterations with two events each. Polling made 1,000 reads in 1,000 simulated idle ticks, the relay made zero. Immediate injection through control took 0.489 vs 2.327 us. Including render, edits and view exchange gave 56.010 vs 57.731 us. This measures host overhead including the emulated notification. The old one-tick wait adds nominally 0..1 ms depending on phase (0.5 ms mean if uniform), excluded from the CPU probe. No R11 latency gain is inferred.
* Full Debug logged 4.47 / 1.66 us from injection through service and 79.05 / 47.85 us per six-voice block (Volatile / Writes). The previous 99.43 / 77.14 us loop used one event per batch and lacked the wake measurement. Use the paired probe for like-for-like comparison. Hardware FIFO threshold eight and timeout two symbols remain unchanged. Scheduling, actual first-byte-to-audio latency, display response and DMA deadlines require physical measurement.

### Resources and offline validation

Against the accepted branch tip, 9 product files changed (+206 / -62 lines) and 9 test or validation files (+249 / -35). The bank file remains Git blob `061be24b786614ae7d750ae1d56a999450b8262d`. Builds used the same Windows Playable wrapper settings in isolated `build/fix-volatile` and `build/fix-writes`, with ccache and final reconfiguration at the tested SHA. The existing `build/trs-*` digests below in the historical record still match. No serial, flash, activation, restoration or integration.

| TULIP4_R11 application | Previous bytes | Current bytes | Delta | Current SHA-256 |
|---|---:|---:|---:|---|
| Volatile | 1,302,304 | 1,304,336 | +2,032 | `817231713a35285ee030d880bfdbbde88356633e3e22cd3eaac95455bda9f12f` |
| Writes | 1,304,192 | 1,306,208 | +2,016 | `3324837f22ac61f5e0d6281b70a8d05e339e90c2624ae3f553c3358c83ff52bc` |

* Both fit below 35% of 0x390000. Checked ESP image magic, appended hash, ELF binding, version, UART console, unchanged sdkconfig and partition bytes, compile flags and linked symbols. Only Writes links native preset storage in Playable. Bootloader sources and settings unchanged. Generated bootloader binaries differ only at the build time and trailing checksum/digest. Existing IDF warnings about XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND remain.
* Each variant uses 48,388 static DRAM bytes (11,612 data + 36,776 BSS, +80 overall). IRAM text 69,875 to 70,147 (+272). Existing stacks unchanged. The relay adds 2,048 dynamic stack bytes plus the FreeRTOS task control block and allocator overhead. No new ring, per-message allocation or audio work. Writes compiler frame estimates in bytes via `-fstack-usage` are 48 relay, 80 start (was 64), 96 read (was 80 polling), 48 play_service (was 32), 400 exchange and 96 USB run (unchanged). These exclude nested calls. Previous physical lows of 8,520 main stack and 257,584 internal heap cannot be extrapolated.
* Windows Release linked text grew by 184 bytes, data and BSS unchanged. LVGL peak 75,089 to 75,095 bytes. Combined process sampled private peak 6,076 to 6,084 KiB, with 129 handles before and after. These are host observations.
* Release combined workload held at 1,063 blocks with 336 RX, 16 TX and zero losses. Mean/max render rose from 24.2/158.0 to 39.1/214.3 us. Zero over period and zero start gaps over 1.5 periods. The controls probe moved from 52.59/155.90 to 53.87/169.30 us render, zero overruns. Readback for 64 ten-control batches moved from 35.88/51.08 to 36.50/51.88 ms. Timing is load dependent. In the separate WinMM saturation test RX accepted 2,240/2,240, p95 0.024 to 0.022 ms. TX dropped 12 instead of 7 out of 2,240 with zero errors. R11 has no MIDI TX.
* Windows measured coverage increased from 3,768/4,709 to 3,779/4,720 lines (80.0 to 80.1%), 339/391 to 340/392 functions (86.7% both) and 2,882/4,290 to 2,899/4,306 branches (67.2 to 67.3%). R11 code is outside this metric.
* Targeted UI and Debug controls passed before Full. The final [Windows validation profile](WINDOWS.md) ran once at `3a2df2cd`, run `7b4e5896-8223-46a6-99c6-09f1a04656ed`. **INCOMPLETE, 23 PASS, 0 FAIL, 1 allowed SKIP** in 532.24 s (previous 567.94 s, incremental build state varies). Coverage ran, with two physical playback smoke cases explicitly skipped (native LVGL MIDI and mouse/close during a note). The 51 UI/startup cases, 12 ingress scenarios, recovery and retention tests passed. Both Playable mocks passed USB absent, simulated transfers, deferred cleanup, failed release and TRS shutdown paths. The 256 factory pairs passed. The 2,670-case gain log is byte-identical to the previous one, SHA-256 `82f3d6d7afe5c36ce9bd56cc3b7b19202d00de10a61857274fdf4da64c147d71`, zero soft/hard/rail hits.
* Reference images passed image and ELF checks, retained their expected audio and validation flags, and exclude Playable, its USB host and TRS module. Common touch changes affect both. Default now 1,178,112 bytes (+320), SHA-256 `08282db87e52f0e47875ba10ee3d0a3696938c5780368513a8bce5bd702eaa0a`. Direct qualification now 1,189,296 (+352), SHA-256 `3a5f0c8a6854862aec2b89c5a406ac7c2e10296e276c6db4946f9657d5b229aa`.

### Decision for the next session

Request a separate human decision on **one application-only Volatile flash** of the image above after preflight. Boot needs its own authorization. Leave USB-KEY empty. Check low-volume startup, free TRS play, successive +/- taps including gaps, live parameter sweeps, six notes, pedal, MIDI recall and PANIC/resume. End with deliberate Hold STOP on a sustained chord. Capture the two new diagnostic lines, MIDI counts, resource minima, all release flags and platform result. Confirm silence and inert controls. If it ends early, preserve logs and screen state without restarting. No Writes trial or integration proposed. #29, #30, #13 and physical milestones remain open.

---

## Historical baseline before the follow-up

The remainder records the preceding build, its polling implementation and the plan at that time. The decision above supersedes the earlier session proposal.

**[Issue #30](https://github.com/fredmerk/tulipcc/issues/30) · offline candidate for review.** Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 (ESP32-S3, workspace ESP-IDF 5.4.1). Branch `task/30-r11-playable-003` was created at the verified local and remote #29 tip [5e043ede](https://github.com/fredmerk/tulipcc/commit/5e043ede495c6ccedb5f1fd5168da155cbfa41fc). Tested code [2a297613](https://github.com/fredmerk/tulipcc/commit/2a2976136192a4834312b61475ea2c85c2e5578a), tracked changes committed. Git reports dirty due to the pre-existing untracked `.vscode/settings.json`, left untouched. The reporting commit adds this file only.

The [#29 report](R11_PLAYABLE_002_RESULTS.md), [first boot](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8154744268) and [Hold STOP review](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8157700100) remain the baseline. That physical boot ran the earlier Volatile image without a keyboard. The corrected USB teardown has host evidence only. The intermittent preset +/- buttons remain in #29. No device access, serial session, flash, reset, activation, wiring trial, distribution or merge. The B3C, B4, B5 and #13 gates remain open.

## Input and owner

* The [R11 schematic](pcbs/tulip4_r11/tulipv4_r11.sch) connects MIDI_IN_CONN2 P$2/3 through R5 (220 ohms) to U7 AN, P$4/5 to CAT, and P$1 to GND. U7 (H11L1SR2M) VO and pull-up R9 feed IO12/MIDI_IN. [Board definitions](../tulip/esp32s3/boards/TULIP4_R11/mpconfigboard.cmake) select the MAKERFABS / TULIP4_R11 [pin map](../tulip/esp32s3/pins.h#L100-L126). The [Tulip guide](getting_started.md#L47) specifies a 3.5 mm Type A adapter from five-pin DIN MIDI OUT. Check the [MIDI Association wiring diagram](https://midi.org/updated-how-to-make-your-own-3-5mm-mini-stereo-trs-to-midi-5-pin-din-cables) for tip to DIN 5, ring to 4, sleeve to 2. Type B reverses tip and ring. Adapter continuity, actual unit revision and electrical behavior were not tested.
* [UART1](../tulip/esp32s3/native_trs_midi.c) is unused by the other native Playable services. RX only, GPIO12, 31,250 baud, 8N1, no flow control. No TX pin or TX buffer. UART0/CH340 remains the 115,200 diagnostic and recovery port on IO43/44. No MIDI OUT, USB Device or change to bootloader, partitions or OTA confirmation.
* On initial startup the existing selector defaults to **MIDI TRS** if ready. A failed driver leaves **Unassigned** and marks TRS unavailable. **USB MIDI** requires explicit selection after enumeration and each reconnect. USB arrival or loss while playing TRS leaves that source alone. Driver readiness says nothing about cable presence. Idle time never disconnects a source. PANIC is the recovery control if a release was lost by unplugging the cable. Audio recovery starts unassigned as in #29.
* [The main owner](../tulip/esp32s3/native_play.c) keeps the USB task's token zero during TRS. Each change fences admission, silences notes and sustain, drops parser and queue state and flushes UART input before reopening. USB transfer retirement and stale-token filtering stay in #29's task. UART FIFO/ring overflow, a saturated event queue, break, frame, parity or read error discard the suspect fragment, count loss or error and fence again. An unsuccessful flush disables TRS. Hold STOP waits for silence and writer drain before driver release. Both transports must confirm release before UI and storage teardown. A failure retains dependencies and the existing LVGL stop screen.
* [M2-001F](M2_001F_RESULTS.md) handles fragments, status and real-time interleaving. Both transports use the same short-message subset and [channel, bank and pedal router](../tulip/shared/modula_ui/midi_route.h). Bank-zero Program Change uses the existing cached slot policy. Unsupported messages, including SysEx and clocks, cannot enter the voice router. No MIDI file commands, new preference schema, instrument change or preset edits.

## Resource and timing boundaries

No new task, application-managed allocation or extra ingress ring. The existing main, display and USB stacks reserve 16,384, 8,192 and 4,608 bytes. Writes can add the same 8,192-byte writer. Replaying the Writes compiler commands with `-fstack-usage` in a separate output gave individual frames of 80 bytes for trs_midi_poll, 64 for trs_midi_start, 32 for play_service, 400 for exchange, 96 for USB run and 48 for receive (previously 64). Owner service/start/finish remain 2,512/2,368/1,456. These estimates exclude nested calls.

The IDF UART driver allocates one 256-byte RX ring and 16 event slots at startup, plus its driver state, FIFO scratch, synchronization objects and allocation overhead. See [IDF uart_alloc_driver_obj](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_driver_uart/src/uart.c#L1670-L1705). The existing 128-byte M2 ring per source, 32-byte fragment limit and 64-item processing budget are unchanged. The existing USB IN transfer remains single-buffered.

At ten bits per byte, the nominal maximum is 3,125 bytes/s. The driver ring alone represents 81.92 ms of bytes. The event queue can saturate sooner. The FIFO threshold is eight bytes with a two-symbol RX timeout. While TRS is active the main task checks up to 32 bytes and at most 16 event indications per pass, then waits at most one scheduler tick (1 ms configured) or until notified. In other modes it waits for notifications as before. A tick sets the wait. It does not bound measured end-to-end latency. Scheduling, driver buffering, writer stalls, I2S deadlines, displayed response, actual loss, heap minima and stack margins still require the R11.

## Images and isolation

Built Volatile and Writes in `tulip/esp32s3/build/trs-volatile` and `build/trs-writes` with a build-local copy of the Windows Build-Tulip.ps1 Playable settings, separate output paths and ccache. Both were reconfigured and built at 2a297613. Compared to the #29 correction, whose code b493b1d1 is unchanged by its report commit 5e043ede. Checked image header, length against 0x390000, appended digest, ELF binding, UART console, partition table, compile database and linked symbols. The new images retain Direct PSRAM, USB host and normal audio. Only Writes links native_preset_store among the playable variants.

| Application | #29 bytes | #30 bytes | Change | SHA-256 of #30 modula.bin |
|---|---:|---:|---:|---|
| Volatile | 1,300,768 | 1,302,304 | +1,536 | `c4b19c5118b21f09fa8d0a6aa69843d72e51667a76d89e9801b942706bb6ff2c` |
| Writes | 1,302,672 | 1,304,192 | +1,520 | `bd31bf14a0fce4cc127cd39ea1794d74155430bba26bace58f006b1d528f6099` |

Each variant has 11,612 bytes of .dram0.data and 36,696 of .dram0.bss, giving 48,308 static DRAM bytes (+8). .iram0.text remains 69,875 bytes. Both occupy less than 35% of an app slot. The original play-* and corrected stop-* image digests still match #29. Archived its default and qualification references separately before Full rebuilt those directories.

## Automated evidence

[The extended host bench](../tools/test_esp32_midi/test_play.c) runs in Debug through [test_noju_controls.py](../tools/test_noju_controls.py). From the root, use the documented [Windows profiles](WINDOWS.md) and the command below to repeat the campaign with physical playback excluded.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full -SkipAudioReason "Issue 30 offline only - no physical audio endpoints"
```

The targeted run and the linked Debug step of Full each passed 30 process runs (15 per mode). These use real AMY/NOJU PCM, LVGL, owner, parser and USB/TRS adapter code with a simulated UART, USB, scheduler and hardware release boundaries.

* Retained both original playable runs and all 20 #29 Hold STOP cases. The USB uninstall refusal case now also starts with sustained TRS notes. Two more stop cases per mode exercise active TRS with six sustained notes and USB empty, then a simulated UART deletion failure. Checked silence before release, one USB uninstall on normal shutdown, one UART deletion attempt and retained UI/storage on failure.
* The no-driver case starts unassigned, rejects TRS and plays after explicit USB selection. The serial case covers idle input, fragmented and running status, clock, SysEx, unsupported controls, zero velocity, notes, pedal, all 16 channels and Omni, bank filtering and factory, reserved and empty programs. Verified the 32-byte pass limit, stale USB completion, stale UART bytes, unassignment, USB disconnect during TRS, panic, restart, non-replayed tails and fresh attacks.
* Injected FIFO and driver overflow, full event queue, frame/parity/break and read failure. Each serial run recorded three drops and four errors on purpose, plus a fifth error when flush failed and TRS became unavailable. No unsolicited loss in the six-voice loop. No UART bytes or timing came from a physical device.
* Full Debug ran 256 blocks of 256 frames with six sustained voices, MIDI, live edits and LVGL synchronization. Mean time per combined iteration was 99.43 µs Volatile and 77.14 µs Writes. The nominal 256-frame period at 44.1 kHz is 5,805 µs. These are offline Windows timings under variable load, which cannot establish R11 headroom or rank the variants.
* The unchanged Release combined workload matched #29 at 1,063 blocks, 336 RX and 16 TX with zero losses and zero renders over period. This run reported 24.2/158.0 µs mean/max and no start gap above 1.5 periods (#29 had one). The controls probe went from 50.64/164.10 µs to 52.59/155.90 µs mean/max with zero overruns. Separate WinMM burst RX remained 2,240/2,240, p95 0.024 ms versus 0.081 ms. Saturated Windows TX dropped 7/2,240 versus 3/2,240, with zero TX errors. R11 Playable has no MIDI TX.

Full run `0f720d78-de6e-4e17-aed7-76eef219d402` took 567.94 s. **INCOMPLETE, 23 PASS, 0 FAIL, 1 allowed SKIP**. Windows coverage ran with 3,768/4,709 lines (80.0%), 339/391 functions (86.7%) and 2,882/4,290 branches (67.2%). The step records the explicit omission of the two desktop audio endpoint smoke cases (native LVGL MIDI and mouse/close during playback). R11-only code is outside those coverage percentages. All 2,670 NOJU gain cases ran with zero soft, hard or rail hits.

Default and Direct LOCAL qualification both rebuilt at 2a297613. Their sizes remain 1,177,792 and 1,188,944 bytes respectively. Comparing the archived binaries shows differences confined to the build time, ELF digest, image checksum and trailing digest. Neither reference compiles native_trs_midi.c or links the TRS entry points, Playable owner or USB host installation. The generic IDF UART functions were already linked in all profiles. [Native audio](../tulip/esp32s3/native_audio.c) explicitly disables AMY MIDI. Only Playable configures this new UART1 listener.

## Proposed single physical session after separate authorization

Review the exact Volatile image and the recovery conditions from #29 first. Keep USB-KEY empty. With separately approved power, wiring, application write and start, use one candidate for the whole session. At low monitoring level check quiet boot and MIDI TRS selection, then a single note on channel 1, six voices, pedal, live edits and a bank-zero program. Try Unassigned, return to TRS and verify only fresh notes sound. Confirm PANIC silences a held chord and fresh notes resume. Finish with Hold STOP during a sustained chord. Check sustained silence, inert menus, zero unexpected MIDI errors and the log sequence `audio=1 usb=1 first_fault=0 trs=1`, then `Play platform shutdown result=0`. If release is uncertain, retain the log and screen state and stop. Leave USB keyboard and Writes for separate review. No intermediate flash.

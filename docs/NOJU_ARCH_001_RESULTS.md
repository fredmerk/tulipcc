# NOJU-ARCH-001 | Instrument and AMY boundary

[Issue 9 and owner criteria](https://github.com/fredmerk/tulipcc/issues/9) · 2026-12-27 · [accepted by the owner](https://github.com/fredmerk/tulipcc/issues/9#issuecomment-8125266166) at 16564132. The review reused the recorded evidence. The bounded single layout, idle restrictions and open qualification gates remain.

Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 offline, ESP-IDF 5.4.1. Base `2a2e60ffc54552a2e1d35d6ca28a3e06bec9494a`. Tests used that revision with the task changes present (dirty). AMY remains `a3bd14b6c6594ac01ee075e30e07c511bb89c471`. No dependency, factory exclusion, attribution, transport, activation or qualification policy changes.

## What changed

The [instrument](../tulip/shared/modula/noju_module.c) owns two tones, tuning, editable values, four original sounds, wire formatting, six requested voices of six oscillators, offsets 0 and 5 and 100 ms smoothing policy. AMY allocates those voices and still handles note stealing, key release and sustain. The four middle oscillators must be explicitly muted because Note On fans out across the block.

The original module included `amy.h` and implemented the following mechanics. They now live in [one shared AMY compilation unit](../tulip/shared/amy_voice_control.c) against the prepared pin. It has no dependency on NOJU, UI, MIDI or preset IDs.

| Original engine coupling | Reason retained inside AMY |
|---|---|
| `amy_core_pin/unpin`, render lock, `amy_global.config`, pre-render hook, instrument existence and bus | One exclusive binding. Open pins the core, checks channel and hook availability and installs the callback under lock. Close detaches before unpinning. The existing 100 ms render-lock bound applies to open, recall and close. A failed close retains the binding for retry. |
| Instrument voice count, stride, `voice_to_base_osc`, `osc_to_voice`, `synth`, oscillator status, waveform, LPF and breakpoint pointers | Registration can succeed with an incomplete block. Verify unique complete reverse mappings and targets before mutation. Cached identities fence recycled voices at render time. These are references into AMY's allocation, never a second allocator. |
| Default events, store/load/reset, patch number and delta list, free pool, OOM count, reset, replay with base offset, settle, zero-voice release | Use AMY's wire parser and allocator. Replaying a trusted template into checked blocks preserves voice identity on idle recall. Preflight 96 × 7 + 72 nodes, verify actual length and clean scratch storage. Queue, key/pedal and audible-tail guards still apply. |
| Queue lock/try-lock, free list, system clock, wrap-aware insertion, queue size | Ordinary individual events cannot guarantee six timed pan updates or none. Reserve all six before publishing in time order. Reject on contention or exhaustion. |
| Coefficients, delta tags, `play_delta`, log-frequency and sample conversions, envelope storage | Event scheduling alone cannot reproduce the C2/C3 ramp. Retarget from the current applied value, ease at hard mute, land exactly on target. Only idle edits touch existing envelope segments or replace waveform. |

[Preparation](../tools/prepare_amy_core.py) is unchanged. The three checked patch inputs, bank exclusion, idle query, orphan cleanup, queue try-lock and native pre-render insertion remain necessary. Both builds compile the extension directly alongside prepared AMY. No upstream edits or new text patches. The real-time path adds no task, lock, queue, allocation or wait. The render owner advances at most ten ramps across six voices before oscillator work and before I2S peer notification. The host backend mock checks this order on both cores. Physical scheduling remains unmeasured.

## Developer guide

- [Stable A/B IDs and units](../tulip/shared/modula/noju_parameters.h) index `controls` by pair. `modula_noju_range`, `modula_noju_initial` and `modula_noju_mode` are pure queries. The [view](../tulip/shared/modula_ui/noju_view.c) supplies labels and formatting, uses the Init bank for defaults and computes availability from its acknowledged snapshot. The master remains a Modula control.
- [Windows owner](../tulip/windows/win_noju.c) consumes coalesced requests, processes waveform first and pan last, and publishes readback. Each edit goes through `modula_noju_set_parameter` and [`amy_voice_apply`](../tulip/shared/amy_voice_control.h). Instrument bounds and applicability precede the zero-wait render lock. Pan and idle edits then try the queue lock. Rejection keeps the accepted target. Smooth gain, LPF frequency/Q, sine detune and pulse duty. Pitch, other detune, waveform and ADSR remain idle-only.
- Startup and recall share `load_sound` and engine replay via `amy_voice_open` or `amy_voice_recall`. Commit defaults only on success. Destructive failure clears the preset and still requires `amy_voice_close`. The accepted targets and factory identity describe the edited sound relative to the original bank, including base tuning. Ramp progress, mappings, locks, timed events, key and pedal state are transient.
- To add a parameter, append a stable pair, update the table, factory defaults, mode/translation and view binding, check the request mask and extend the independent contract in [test_amy_core.c](../tools/test_amy_core.c) and linked UI tests. For a sound, add a stable [catalog ID](../tulip/shared/modula/noju_presets.h) and bank entry, then verify recall and PCM. Layout changes require checking offsets, mute wire, patch length, pool bound, mapping and both render budgets together.
- Future controller sources should submit the same owner requests. Live recall including Program Change requires coherent multi-field application and safe transitions for today's idle-only fields while preserving key/velocity/pedal state. Reusing reset/replay during playback would break continuity. A future shared catalog can key by instrument plus sound identity and own metadata, schema versions, factory/user access, storage, save/recall/reset and interchange. Validation and application stay instrument-specific. None of those features ship here.

## Comparison

Count physical lines including comments and blanks. Complexity proxy sums one per C function plus each `if/for/while/case/?/&&/||` outside comments and strings. It describes source decisions, not measured CPU cost.

| Changed production C/H scope | Lines before → after | Functions | Decision score |
|---|---:|---:|---:|
| NOJU module | 562 → 264 | 26 → 17 | 205 → 93 |
| Parameter header | 72 → 80 | 0 | 0 |
| NOJU view | 612 → 589 | 31 → 31 | 185 → 174 |
| Engine extension including header | 0 → 434 | 0 → 16 | 0 → 150 |
| Total | 1,246 → 1,367 | 57 → 64 | 390 → 417 |

C/H +609 / −488. Production build lists +3 / −1. Test and test-build additions +10. The net increase buys explicit units, modes, conversions, lifecycle results and checked layout bounds. Removed duplicated slider ranges, Init values, per-tone mixer tables, edit eligibility rules and waveform default remapping. Retained immutable originals, 48 bytes of targets, four-byte preset ID, 120 bytes of ramps and 24 bytes of mapping cache. The engine adds one layout pointer and a four-byte block count.

Windows Release `nm -u` on `noju_module.o` went from 34 imports (32 engine, two CRT) to five (four typed operations plus snprintf). Source and compiler dependency inspection found **zero private AMY references** and no transitive `amy.h` in the instrument. The extension alone uses those 32 engine imports plus the instrument limit query. The shared public header includes only standard integer and boolean definitions.

### Offline comparisons

Baseline artifacts were captured before editing. Windows Release identity was `9bb6adf9` dirty and cached IDF project descriptions said `a3d6adfa` dirty. Both revisions have identical production sources to accepted main (intervening changes limited to QA and docs). These are retained artifacts, not clean rebuilds. The separate PCM comparison used the actual accepted Git sources.

| Bytes, before → after | File | Text | Read-only data | Data | BSS |
|---|---:|---:|---:|---:|---:|
| Windows Release PE | 11,823,146 → 11,831,886 | 715,120 → 716,112 | 4,422,256 → 4,421,984 | 51,632 → 51,664 | 3,072 → 3,072 |
| R11 audio off | 1,167,536 → 1,168,128 | 466,060 → 466,572 | 619,864 → 619,944 | 11,324 unchanged | 12,880 → 12,888 |
| R11 Direct PSRAM LOCAL qualification | 1,176,032 → 1,176,688 | 471,612 → 472,192 | 622,024 → 622,104 | 11,400 unchanged | 17,248 → 17,256 |

PE virtual sizes and R11 app BIN with ELF `.flash.text/.flash.rodata/.dram0.data/.dram0.bss`. IRAM text stayed at 68,859 / 69,571 B. Both Xtensa instrument objects import only the four operations, snprintf and compiler float division. Debug metadata and alignment affect file sizes. No new PSRAM reservation or dynamic object. [Historical Direct PSRAM run](M1_012B3C2C_VALIDATION.md) reported minimum free internal/DMA 286,344/278,856 B (overlap) and PSRAM 14,715,068 B on an earlier instrument. Current board heap, stack, cache, DMA and audio timing need hardware.

| Windows workload | Before | After |
|---|---:|---:|
| Debug combined render mean / max µs | 78.73 / 279.1 | 93.13 / 302.8 |
| Debug ten-control submission mean / max µs | 23.42 / 42.2 | 32.96 / 85.8 |
| Release combined render mean / max µs | 36.01 / 302.0 | 36.32 / 360.3 |
| Release ten-control submission mean / max µs | 13.56 / 107.8 | 12.13 / 37.0 |
| Release 64 batches to UI readback mean / max ms | 36.26 / 53.12 | 34.70 / 50.91 |
| Release combined MIDI render mean / max µs | 54.5 / 563.7 | 45.1 / 461.1 |
| Tracked AMY heap core / steady B | 90,284 / 117,876 | 90,284 / 117,876 |
| Allocation attempts during active edits | 0 | 0 |
| MIDI-only / mixed high-water, 2,048 nodes | 108 / 120 | 108 / 120 |

First four rows use medians of run means and worst observed maxima for the isolated C4 test (192 blocks at 44.1 kHz, 256 frames, batch every four blocks). Five Debug pairs and ten Release pairs with alternating order for Release. Linked identical engine inputs per configuration except for the task changes, using accepted harness assertions even with optimized objects. Debug submission cost increased, with no corresponding slowdown in optimized median submission. The more variable maxima do not establish a timing guarantee. UI and combined MIDI figures use the earlier QA run and this Full run. Both Release MIDI runs had zero renders over the 5,805 µs block period. These are scheduler-sensitive observations. One preliminary Debug MIDI run had one start gap over 1.5 periods despite zero over-period renders. Keep audio continuity qualification open. Each pan costs six deltas, all other edits zero. Saturation reached 2,046 nodes, rejected the next pan atomically and preserved readback. Existing busy, pin retention, teardown and retry assertions passed.

### Evidence and gates

- Temporary offline capture using accepted `tools/test_amy_core.c` and the same Debug AMY link inputs. Recompiled accepted instrument and view for the comparison, tapped direct fill-buffer calls from module activation through the combined workload. All 8,936,448 PCM bytes matched (SHA-256 `b267c9dcb2cfef8a3d2fc3298e95f85e58629656c3631a0d683c44daab1a1dec`). No listening inference. Release gain replay matched the [accepted CSV](validation/noju-gain-001/metrics.csv) byte for byte, including 556 rows and 15 WAV hashes. Zero soft, hard or rail samples.
- The independent C contract now compares all 24 Init values and bounds to the schema and checks conditional modes. Real linked instrument and engine tests exercised all four presets, six held notes, sustain and tails, idle rejection, waveform dependencies, ramp retargeting and convergence, recall, lock contention, rollback, teardown and restart. Windows coverage measured 129/129 instrument lines and 249/259 extension lines, all 33 functions. Campaign total 2,117/3,219 → 2,162/3,261 lines, with changed denominator.
- `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full` took 342.76 s. **FAIL, exit 1**. 19 passed, zero skipped. The sole failure was the [previously recorded](QA_001B2_RESULTS.md) license inventory mismatch for `docs/design/noju-ui-v2.png`. No waiver. Windows Debug/Release builds, result contract, CLI/burst, playback, LVGL, WinMM, shutdown, coverage, ESP host audio/I2S, legacy DMA, RX/TX, gain and both R11 builds passed. IDF warned about unknown XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND settings. The separate [R11 audio test project](../tools/test_esp32_amy_target/main/CMakeLists.txt) also built and linked offline using the [standalone procedure](M1_012B3C1C_RESULTS.md) in a fresh build directory. It was not run on hardware.
- No flash or activation. Physical R11 simultaneous display/audio/MIDI, dual-core deadlines, heap and stack minima, two-device MIDI and audible continuity remain open. No change to the existing R11 gates.

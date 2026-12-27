# ROBUSTNESS-001 input validation

Modula 0.0.0-dev, Windows x86-64 and TULIP4_R11 offline, ESP-IDF 5.4.1. Tested with task changes on [accepted main fc39a1da](https://github.com/fredmerk/tulipcc/commit/fc39a1da5a428ae35b35c85d7da2c78ff84b8fcb). [Baseline measurements](PRESET_001_RESULTS.md). Pending human review.

## Boundaries and decisions

| Path | Finding and disposition |
|---|---|
| [Windows arguments](../tulip/windows/main.c) | Audio indices used atoi and could alias valid devices. Check the entire decimal argument, conversion errors and signed AMY range −1 (default) through 127. MIDI device indices retain 0 through INT_MAX and existing catalog checks. Device availability still belongs to the driver. |
| [MIDI](../tulip/shared/modula/midi_short.h) | WinMM already checked short messages. The [direct route](../tulip/windows/win_midi_bridge.c) trusted the caller and narrowed length before validation. Require a non-null frame, exact supported length and seven-bit data before locks, clock, channel mapping, key or pedal bookkeeping. Share the same rules with WinMM and R11 short TX. Check channel 0–16 before narrowing. Program and bank selection remain disabled. |
| [R11 streams](../tulip/esp32s3/native_midi_ingress.c) | Existing source, generation, fragment size and capacity checks precede copy. Keep per-source running status, real-time interleaving, bounded SysEx and loss/reset handling. Complete-frame validation cannot replace the stream parser. No transport redesign. |
| [View](../tulip/shared/modula_ui/noju_view.c) and [owner](../tulip/windows/win_noju.c) | Narrow fields could hide malformed values. Unchecked mask and action combinations could dispatch a different operation or accept part of a bad batch. Check widget indices, dropdown counts and wide offset sums. Keep signed 32-bit requests and preflight masks, master, IDs, operation, ranges and applicability including proposed waveform. Reject the whole malformed request and publish invalid status with unchanged targets. Valid requests still use per-edit busy, queue and idle results. |
| [NOJU](../tulip/shared/modula/noju_module.c) and [AMY](../tulip/shared/amy_voice_control.c) | Existing unsigned ID bounds and authoritative ranges protect table indices. Check signed 64-bit values before narrowing, pitch arithmetic or wire lookup. AMY gets instrument-generated wire or typed coefficients. Reject nonfinite edits and unsafe millisecond conversions before engine locks. Layout, wave mapping and musical units remain trusted instrument responsibilities. No external AMY wire input. |
| [Bank](../tulip/shared/modula/preset.c) | Existing descriptor, slot, exact length, identity, schema, checksum and catalog checks precede offset use and publication. Preserve alternate-copy commit and strict runtime get, save, recall and reset. A valid checksum alone says nothing about musical validity or authenticity. |

At startup with no prior selection, a structurally valid user record may have **one** independent out-of-range target replaced by its Init value in scratch memory. The instrument validates the whole result again before apply. Report PRESET_RECOVERED and leave the file unchanged. Invalid base tuning, waveform, filter cutoff (including topology), multiple bad values or a damaged/incompatible record use Init. Zero cutoff remains legal bypass. Runtime rejection retains the playing sound. An actual engine failure still follows existing failure and ownership rules.

The active native instrument persists the bank and selected slot. There is no new preference, import or command interpreter. Historical Python/TinyCC tooling, unconnected future controls and trusted build configuration are outside this runtime boundary.

## Automated evidence

- [Offline core](../tools/test_amy_core.c) exercises 24 IDs × 16 signed cases using each range's two endpoints and both neighbours, zero, −1, INT_MIN/MAX, UINT_MAX, INT64_MIN/MAX, 256, 65536 + min and 2³² + min. Check status, previous target, unchanged queue on rejection and immediate valid recovery. Also six invalid ID inputs, invalid field/slot, NaN, both infinities and negative/oversized release times.
- The same test rejects null and lengths 0, 1, 2, 4, 259 and SIZE_MAX for a Note On. Seed 0x11c0ffee, 32-bit LCG (1664525, 1013904223), 256 high-bit note/velocity mutations. Each must leave the queue unchanged and admit the next valid note. Check audible output and teardown. [WinMM](../tools/test_win_midi.c) covers seven families × 16 channels with correct and short lengths, system messages, contention, loss and restart. [R11 mock](../tools/test_esp32_midi/test_ingress.c) adds SIZE_MAX and interruption of a partial message by unsupported status followed by fresh traffic.
- [UI harness](../tools/test_noju_controls.c) rejects 11 malformed batches with unchanged values, preset, edit flag, volume and queue, each followed by a valid acknowledgement. [Smoke](../tools/test_windows.py) adds 12 invalid audio arguments across capture and playback.
- [Generic bank](../tools/test_preset.c) adds null, UINT_MAX and SIZE_MAX calls to two independent schemas, all truncations and byte mutations of an 18-byte fixture, oversize, wrong identity/schema and interrupted writes. Five checksum-valid NOJU fixtures verify strict runtime rejection, one startup repair and four fallbacks. Existing checksum damage, reset, restart and PCM checks remain.
- Pinned MinGW lacked libasan and libubsan at link. The standalone bank suite passed GCC -O2 -Wall -Wextra -Werror with -fsanitize=undefined -fsanitize-undefined-trap-on-error. No ASan or whole-engine sanitizer claim.

## QA results and costs

[QA entry point](../tools/Invoke-ModulaValidation.ps1) and [coverage](../tools/Measure-WindowsCoverage.ps1) now require the core boundary marker. Quick passed 6/6 in 19.43 s (baseline 17.68 s). Full **failed** in 361.52 s, 19 passed, three failed, zero skipped (baseline 369.15 s, 21/22). Preserve the original results.

- Both NOJU suites initially failed because the new valid master acknowledgements left AMY events queued before an idle-only edit. The test now renders the events and verifies return to the previous depth. Separate Debug and Release reruns of [the entire linked suite](../tools/test_noju_controls.py) passed including MIDI loss, shutdown and restart. A subsequent stronger assertion that each valid note enters the queue passed in the focused Debug core rerun. No production change for either test adjustment.
- The outstanding failure is the existing [inventory discrepancy](QA_001B2_RESULTS.md) for docs/design/noju-ui-v2.png. No waiver. The focused results do not change Full's recorded status.
- Windows Debug/Release builds, shutdown, smoke, MIDI, coverage, ESP audio/I2S/DMA mocks, ingress (12 scenarios, 278 messages/notices), TX (11), gain and both native R11 offline builds passed. Windows campaign lines 2,343/3,503 → 2,381/3,561, functions 228/298, branches 1,553/3,116. Standalone tests are outside that coverage denominator.
- Debug PCM matched both retained traces byte for byte across 8,936,448 bytes. [556-row gain replay](validation/noju-gain-001/metrics.csv) identical including WAV digests and zero soft/hard/rail counts. Original patches, idle recall, six voices, 36 oscillators and smoothing unchanged.

| Image and sections in bytes, baseline → task | EXE or app BIN | Text | Read-only data | Data | BSS |
|---|---:|---:|---:|---:|---:|
| Windows Release | 11,879,385 → 11,885,875 | 726,304 → 727,200 | 4,423,392 → 4,423,552 | 52,496 → 52,656 | 3,072 unchanged |
| R11 default | 1,169,296 → 1,169,616 | 467,696 → 468,020 | 619,960 unchanged | 11,356 unchanged | 12,944 unchanged |
| R11 Direct PSRAM LOCAL | 1,179,232 → 1,179,552 | 474,644 → 474,968 | 622,152 unchanged | 11,432 unchanged | 17,312 unchanged |

Same PE virtual sections and ELF flash and DRAM sections as PRESET-001. Windows gains 160 writable bytes with wider mailbox and view state. Both offline images add 320 bytes with unchanged writable sections and unchanged IRAM text (68,859 / 69,571 bytes). The R11 builds exclude the Windows editor and unreferenced code. No new allocations, threads, queues, locks or render work. Parsing and recovery stay on the control side.

| Windows workload | Baseline | Task |
|---|---:|---:|
| Mixed block mean / peak µs | 38.56 / 280.3 | 51.49 / 274.8 |
| Ten-control submission mean / peak µs | 12.69 / 163.4 | 17.69 / 246.1 |
| AMY core / steady tracked bytes | 90,284 / 117,876 | 90,284 / 117,876 |
| MIDI-only / mixed peak deltas | 108 / 120 | 108 / 120 |
| Release 64 batches to UI mean / peak ms | 35.71 / 52.80 | 35.40 / 51.23 |
| Release combined MIDI render mean / peak µs | 44.4 / 265.7 | 42.8 / 115.9 |
| Synthetic burst RX / TX peak entries of 256 | 30 / 79 | 126 / 154 |
| Synthetic burst RX / TX dropped of 2,240 each | 0 / 4 | 0 / 5 |

First two rows use medians of run means / worst peaks over ten alternating retained and new Release pairs, same 192-block workload. The slower medians prompted a second set of 20 pairs. Mixed means were 39.67 → 37.75 µs and submissions 13.94 → 13.69 µs, so the direction did not repeat. These host results cannot resolve small changes. Zero tracked edit allocations after warm-up. Burst TX remains nonblocking and can reject on contention below capacity. Both bursts drained fully, RX p95 0.036 → 0.072 ms. A separate burst repeat reached RX/TX 54/182 with 0/2 drops, illustrating variability.

The linked Release rerun during coverage work accepted 336 RX and 16 TX with no drops, unchanged handle count and zero render overruns in 1,063 blocks at 256 frames / 44.1 kHz. Three scheduling gaps exceeded 1.5 periods (maximum 10.92 ms). Host timings vary with scheduling and do not establish deadline guarantees.

No flashing, activation, dependency or release changes. Physical R11 audio and MIDI timing, memory headroom, flash interference, power interruption, equipment tests and listening remain open. Synchronous storage can still delay the owner. No change to the deferred storage scheduling work.

# MODULA-HEADER-001 review

[Issue #19](https://github.com/fredmerk/tulipcc/issues/19) · Modula 0.0.0-dev · Windows x86-64 · TULIP4_R11 offline builds · human review pending

Tested code `5c223efa61d2ff66809964723dfd78ff9453c627` on `modula/header-001` from accepted main `44b3a924a67dacac2b28bb506af971ab0cc3db7e`. Build identity reported dirty=true from one preserved untracked editor setting. No tracked edits during Full. The subsequent documentation commit supplies evidence only.

**Result.** Final Full passed all 22 steps in 276.112 s with zero failures and zero skips. A Release timing outlier from the first campaign remains unexplained. Do not infer physical continuity or audible stopping latency from offline PCM.

![NO-JU clean view](design/header-001/clean.png)

[Edited](design/header-001/edited.png) · [Search and Revert](design/header-001/dropdown.png) · [Named Save](design/header-001/save.png) · [Long and missing MIDI names](design/header-001/midi.png) · [Loss review](design/header-001/loss.png)

## What changed

- The shared [LVGL bar](../tulip/shared/modula_ui/header.c) draws the family mark from [two descriptor fields](INSTRUMENTS.md#header-identity), creates the selector, disk, input, channel, lamp, master and red stop. NOJU still owns the six panels and instrument binding. No change to `noju`, bank identity, files or MIDI numbering. The arrow next to master restores volume. The footer reports state only.
- Revert to saved uses strict Reset on the acknowledged slot. It is outside the 128 rows. Empty/invalid browsing, wrap, lookup, duplicate names, edited or recovered star, named Save, overwrite and Save/MIDI completion remain covered. The Save shield intercepts touches outside the dialog. PANIC stays above it without stealing keyboard focus.
- [PANIC ordering](architecture/EXECUTION_MODEL.md#shared-header-and-emergency-cut-19) uses an aligned word latch, the existing pre-render hook, RX lock, callback thread and serialized owner. No new threads, queues, allocators, dependencies, port open or MIDI output. A WinMM marker fences queued and in-flight Note On/Off and pedal events, including same-tick messages. Old overflow recovery cannot discard the first new key. Port release acknowledgements remain independent. The gate fails closed if marker posting fails and the worker retries. Input upstream of Windows posting cannot be identified as old.
- The existing 100 ms MIDI timer samples acknowledged assignment and cumulative counters. The green pulse lasts 140 ms from observation, quantized to UI frames. Off means unassigned, amber unavailable. Red dominates activity for at least 2,000 ms after the latest observed drop, transfer error or disconnect, then reflects actual state. Acknowledge changes review state only. Filtering, unsupported traffic and inactivity do not increment loss. Metering counts accepted short packets and successful sends even when musical routing filters a channel. Upstream losses remain unknowable.

## PANIC evidence

At 44,100 Hz the 256-frame period is 5.805 ms. **Zero nonzero samples from the first tested block**, with subsequent silence and fresh Note On/Off verified. Times below include producing that block on demand. They measure host execution, not playback time. Lock fixtures withhold render or queue ownership until the zero-wait service attempt returns. The blocked Save fixture presses via LVGL while the serialized owner is stopped inside storage and keeps it blocked for another 100 ms.

| Condition | Queue depth | Full µs through first silent block |
|---|---:|---:|
| Six held, render contention | 19 | 153.90 |
| Pedal, queue contention | 19 | 122.00 |
| Release tails | 18 | 5.80 |
| Rapid recall, saturated for a six-delta edit, owner deferred | 2047 | 54.90 |
| Blocked Save, pointer to PCM (Debug / Release) | — | 47.10 / 26.10 |

The first four rows use the coverage core harness. The same four checks took 68.40, 43.20, 4.50 and 48.00 µs in development Quick. A focused development Debug run reached 218.60 µs including rescheduling the lock holder. No worst-case bound is established.

The six-voice tests include pedal-only sound, release tails, rapid recall, edits, a pending attack, repeated presses, retained targets, teardown with a pending request and subsequent initialization. No new AMY allocations were observed. The linked mock holds device discovery, fills RX, simulates an already popped note, posts notes and CC64 across the marker, then verifies only the fresh note arrives. It also exercises matched device loss. Linked pointer cases cover Unassigned, the adjacent gap, preset and channel dropdowns, search, Save and overwrite keyboards, MIDI selector and counter panel. RGB332 assertions check JU and 55, invalid bounds, different accents, glyph containment and half-brightness luma separation. Controlled timestamps cross 32-bit wrap, burst changes, repeated drops, review and reconnection.

The cut is deliberately hard. A discontinuity can click. No human listening or artifact-free claim. A block already being rendered can finish before the cut. Mixer, OS and device buffers add unknown delay. A stalled renderer cannot progress. New MIDI can queue immediately after the marker but storage, driver or owner stalls can postpone delivery and bounded queues can overflow. The old sound does not need a successful driver call or Save completion to stop.

## Timing and resources

Baseline [#18](NOJU_LIVE_001_RESULTS.md) used `582dda06` (code integrated at `44b3a924`), Full `31ea0e45`. Same linked workloads and standard Release settings. Windows CPU is sampled process time as a percentage of one core. One run per column unless stated. These are noisy wall-clock observations.

| Windows measure | #18 | #19 |
|---|---:|---:|
| Release 64 ten-edit batches, readback mean / max ms | 35.31 / 51.74 | 33.29 / 34.40 |
| Release edit CPU | 6.2% | 3.7% |
| Concurrent render blocks, mean / max µs | 357, 115.84 / 1012.10 | 339, 57.97 / 245.50 |
| Channel-change maximum µs over 16 blocks | 48.40 | 16.30 |
| Alternating stored recalls mean / max µs | 3350.59 / 4397.10 | 3593.59 / 4117.50 |
| Combined Release CPU, blocks | 2.03%, 1063 | 0.76%, 1059 |
| Combined Release mean / max render µs | 46.5 / 406.7 | 30.1 / 218.5 |
| Combined Release worst start gap ms / gaps above 1.5 periods | 7.716 / 0 | 6.628 / 0 |
| Combined Debug mean / max render µs | 71.9 / 505.9 | 68.5 / 251.5 |
| Combined Debug worst start gap ms / gaps above 1.5 periods | 6.591 / 0 | 6.671 / 0 |
| Combined Release sampled private peak KiB | 3296 | 3308 |
| Normal RX / mock TX p95 ms | 0.036 / 0.279 | 0.066 / 0.324 |
| Burst RX / mock TX p95 ms | 0.052 / 2.547 | 0.032 / 1.066 |
| Burst RX / TX high water, messages | 64 / 191 | 60 / 87 |
| Burst RX / TX drops, 2240 offered per direction | 0 / 5 | 0 / 4 |
| Largest preset redraw, pixels | 491236 | 491236 |
| LVGL clean / Save / dropdown live bytes | 56811 / 63022 / 62102 | 57065 / 63487 / 62911 |
| LVGL observed peak bytes | 74215 | 75048 |

Both configurations delivered 336 RX and 16 TX per 16-cycle combined run with zero drops, zero render calls over budget and unchanged handle counts. Release's maximum concurrent render left 5.559 ms of compute margin. Debug edit readback averaged 35.66 ms (51.19 max) at 3.4%, with 365 blocks averaging 111.77 µs (325.00 max). The synthetic burst drained completely. Both normal runs offered 93 messages each direction with no drops. Normal p95 increased, RX maximum rose from 0.134 to 0.187 ms and TX maximum fell from 0.696 to 0.609 ms. These samples cannot establish a throughput trend.

### Timing investigation

The first Full Release outlier affects starts, even with short render calls. The combined harness serializes LVGL, control service, mock transitions, timer waits and offline filling. Its gap includes work and scheduling outside the renderer. It has no physical audio stream. In that first run the process spent 62.5 ms of CPU in 7,262 ms elapsed, so the low CPU ratio cannot be interpreted as an optimization. The harness reports late starts separately from its functional verdict.

At `30cc9db1` the initial Release run showed three gaps above 1.5 periods, worst **584.478 ms**, across 1,252 blocks (25.1 / 219.3 µs mean / max render, zero overruns). Three consecutive isolated runs of the identical Release test executable with `--combined-midi-load` gave 1,062 / 1,062 / 1,060 blocks. Maxima were 6.450 / 6.509 / 6.442 ms between starts and 247.3 / 253.9 / 232.1 µs inside rendering, zero long gaps or overruns. Each delivered 336 RX / 16 TX without loss. The only intervening source change for final Full concerns an Xtensa compile-time check. No time threshold was relaxed. The tests do not distinguish a scheduling pause from a stall elsewhere in the combined loop. Check real device output and scheduler traces if this recurs.

### Memory and image size

Windows uses the libc LVGL allocator. Its built-in monitor reported zero. The linked probe wraps malloc, realloc and free at LVGL's core boundary and sums CRT usable sizes. The #18 reference was remeasured on the original Release objects before production changes. Totals include all LVGL allocations seen by the probe and exclude unrelated process memory. Extra scenarios change peak history. The LED panel measured 59,037 bytes live. A burst updated 529 pixels, another burst during the same pulse flushed zero. Preset draws stayed partial.

| Bytes | #18 | #19 | Change |
|---|---:|---:|---:|
| Windows Release PE file | 11954966 | 11995797 | +40831 |
| PE .text | 737392 | 741216 | +3824 |
| PE .rdata | 4423392 | 4423520 | +128 |
| PE .data + .bss | 60432 + 3072 | 60656 + 3072 | +224 |
| R11 default BIN | 1173456 | 1173696 | +240 |
| R11 Direct BIN | 1183392 | 1183632 | +240 |
| Default / Direct .flash.text | 471832 / 478772 | 472076 / 479020 | +244 / +248 |
| Default / Direct .flash.rodata | 619976 / 622168 | 619976 / 622168 | 0 |
| Default / Direct .iram0.text | 68859 / 69571 | 68859 / 69571 | 0 |
| Default .dram0.data + .dram0.bss | 11356 + 15032 | 11356 + 15032 | 0 |
| Direct .dram0.data + .dram0.bss | 11448 + 19392 | 11448 + 19392 | 0 |

PE virtual section sizes and ELF allocated sections are measured separately from complete files. The PE file also includes symbols and non-loaded material. Firmware figures use application BIN sizes, not full partitions. R11 uses ESP-IDF 5.4.1, default native and local Direct qualification builds. Neither enables this Windows UI on the board. Internal free heap, PSRAM use under play, real CPU/deadlines, touch, backlight and storage interference remain unmeasured.

ESP-IDF project version `tulip-windows-baseline-127-g5c223efa` in both build descriptions. The smallest app partition reports 69% / 68% free respectively. Both `amy_voice_control.c.obj` files were checked with the pinned `xtensa-esp32s3-elf-objdump -dr` and symbol tables. The request uses `s32i.n`, the pending check uses `l32i.n`, both with `memw`. Neither object references an external atomic helper. This verifies the generated operations for this toolchain. Existing SDK configuration warnings remain, including XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND in the default build.

| Local artifact | SHA-256 |
|---|---|
| Windows Release | `650e86d0e1e319ac12467d19c4e71f855f420eb40a15809981134b9b0f1e1475` |
| R11 default | `2521183acce17323fdfde81332c90aae09be5004b4bd1b39c752acf2a70b5271` |
| R11 Direct | `8f856e9be0b623de5479dbb37fee3acb76397ad7cb9a73e7bfbcef9315eb5496` |

## Validation record

Development Quick passed 6/6 in 17.80 s (`fe10024e`, working tree before the final overflow and ellipsis refinements). The first Full (`b7fc4e00`, `30cc9db1`) returned FAIL after 335.55 s. Twenty steps passed and both R11 builds failed the same compile-time assertion. GCC on this Xtensa target could not guarantee lock-free operations for the whole atomic type. PANIC only loads and stores. The correction keeps the general assertion on Windows, checks aligned 32-bit words on Xtensa and retains acquire/release builtins. The object inspection below checks those specific operations. Final Full (`e5015be0-0b91-47e5-a096-c09ecd756484`) ran without a skip option on the committed code. The documented [profiles](WINDOWS.md#validation-profiles) require the PCM marker in Quick and coverage. Both linked configurations require the RGB332/touch, blocked Save and WinMM fence markers exactly once, alongside the existing navigation and Save/MIDI checks.

| Full step | Seconds | Result |
|---|---:|---|
| preset-build | 0.484 | PASS |
| preset | 0.127 | PASS |
| windows-debug | 8.351 | PASS |
| miniaudio-glue | 1.517 | PASS |
| result-contract | 4.915 | PASS |
| windows-release | 8.470 | PASS |
| midi-cli-and-burst | 13.683 | PASS |
| noju-debug | 14.466 | PASS |
| noju-release | 14.244 | PASS |
| windows-shutdown | 27.986 | PASS |
| windows-coverage | 29.324 | PASS |
| esp-host-audio | 37.039 | PASS |
| esp-host-i2s | 0.708 | PASS |
| esp-midi-ingress-build | 2.532 | PASS |
| esp-midi-ingress | 0.095 | PASS |
| esp-midi-tx-build | 2.279 | PASS |
| esp-midi-tx | 0.104 | PASS |
| license-inventory | 0.277 | PASS |
| esp-host-legacy-dma | 7.308 | PASS |
| noju-gain | 22.703 | PASS |
| r11-default | 40.131 | PASS |
| r11-direct-qualification | 39.078 | PASS |

- Six CLI/evidence tests including burst, 15 shutdown cases, seven Windows smoke tests including real playback startup and storage, standalone WinMM, module lifecycle and both canaries passed. The validation contract deliberately injects failures and a blocked prerequisite. Those expected child messages are internal test cases.
- Linked Debug and Release each completed four WinMM audio scenarios. Engine evidence includes 86 and 56 allocation-failure cases and two mutex failures per configuration, 16 ordered recall pairs (edge 128 PCM16, pitch 261.65 Hz) and 192 mixed edit blocks. AMY heap 90,284 B core and 117,876 B steady. Zero edit allocations and delta high water 108 MIDI-only / 120 mixed. All 556 gain cases matched the reference CSV byte for byte (SHA-256 `8a41d14c3e753cca505e0a070c7da437f3e046eff1f72c6efc293015817ee69b`), with zero soft, hard or rail hits.
- Windows filtered coverage moved from 2,647/4,056 to 2,801/4,291 lines (65.3% both), 246/331 to 255/345 functions (74.3% → 73.9%) and 1,792/3,620 to 1,865/3,780 branches (49.5% → 49.3%). The header accounts for 183/223 lines. Separate linked scenarios contribute assertions outside these counters.
- ESP host tests included 13 acquisition/first-block failures, 325 consumer-quiescence checks, 14 DMA allocation failures, legacy DMA defaults, 12 ingress scenarios with 278 observations and 11 TX scenarios. Full checked 244 assets and one dependency. The post-documentation inventory includes six additional capture hashes and was checked separately. No release clearance.
- Development corrections included rebuilding stale debug objects, using a valid level edit, isolating PANIC from the sustained navigation test, using writable strings for LVGL ellipsis after reproducing a write fault, and testing overflow with timing packets while pre-marker notes are intentionally gated. No acceptance checks were dropped.

## Capture provenance

Six original 1024 × 600 screenshots came from the linked Release [test harness](../tools/test_noju_controls.c) via `MODULA_CAPTURE` during Full. Each indexed PNG preserves every framebuffer byte with the RGB332 levels expanded uniformly for viewing. No retouching, external image, font file, runtime artwork or device data was introduced. Long names, unavailable rows, corrupt slots and loss totals are synthetic fixtures. The palette is a preview. Check the physical display separately.

The [asset inventory](audit/ASSET_INVENTORY.csv) records the rendered Modula documentation outputs and their Git blobs. The UI uses the repository's LVGL styles and compiled Montserrat and Font Awesome glyphs. See [LVGL notices](../lv_binding_micropython_tulip/lvgl/LICENCE.txt) and [OFL FAQ 1.1](https://openfontlicense.org/ofl-faq/) on rendered graphics. The existing [font and binary audit](audit/ASSET_AUDIT.md) remains open for distribution.

## Owner checklist

1. At safe listening volume select a keyboard, test channel and Omni. Hold six notes, use sustain, release keys and change preset. Edit a tone. Check the star, master and active port.
2. Press PANIC once during sustain and again during a long tail. Listen for delay, clicks and any late restart. Play and release a fresh note. Verify the edit, channel, port and volume survived.
3. Repeat over search, Save, overwrite, MIDI and lamp panels. Check that PANIC neither saves nor reverts. Check master restore separately. Browse 127 → 000 → 127, search by number and name, then use Revert to saved.
4. Check NO-JU and controls at dim brightness. Observe idle green and activity, unplug, inspect red and acknowledge counters. Confirm no automatic substitution. Reconnect, Refresh and select explicitly.

Human review, physical two-device MIDI, physical timing and R11 touch/audio remain open. Preserve B3C → B4 → B5 and all activation gates. No firmware flash, partition change, hardware enablement, preferences, #12, #13 or integration.

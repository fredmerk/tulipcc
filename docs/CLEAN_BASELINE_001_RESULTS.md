# CLEAN-BASELINE-001 | Native baseline and measured coverage

[Issue #25](https://github.com/fredmerk/tulipcc/issues/25) · Modula 0.0.0-dev · software candidate for human review

## Evidence and scope

Local main was fast-forwarded to accepted remote main `6d83638eb9e34a609d50a200a6265cc87f1a411c` before branching to `task/25-clean-baseline-001`. [NOJU-BANK-001](NOJU_BANK_001_RESULTS.md) ran at `f7d3db5087704d604ba5efc1d003671bf7d67a77`. The sole difference to accepted main is its results document. Reused its 22-step Full without rebuilding the baseline. Full candidate code and tests at `0fe309d324fdd0a5eddbfe07117830b0cefbd827`. Tracked trees clean at Full launch, dirty flag true on both from pre-existing untracked `.vscode/settings.json`. Windows x86-64 GCC 15.2.0, TULIP4_R11 offline ESP-IDF 5.4.1 Xtensa GCC 14.2.0, AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.

Local ignored archives under `tulip/windows/build-standard/clean-baseline-001/{before,after}/` contain gcovr HTML, summary, test logs, Windows PE and nm/size output, both R11 ELF, maps, images, sdkconfig and sections, audition CSV and gain JSON. Full logs in `.idf/validation/` under `e51352e6-de25-40b7-879f-cf946a8eed76` and `a75a6e66-2655-4aa5-914a-7a36ed7d217a` respectively. Commands from the repository root

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Quick
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full
python -B tools/noju_gain_001/measure.py --listen
```

## What changed

| Production source metric | Before | After | Change |
|---|---:|---:|---:|
| Physical lines | 14,588 | 14,576 | −12 |
| Nonblank | 13,253 | 13,244 | −9 |
| Nonblank after stripping C comments | 12,237 | 12,225 | −12 |
| Conditional groups | 327 | 325 | −2 |
| Alternative arms | 76 | 75 | −1 |

Counted 74 tracked C/header files from both Git trees. Take the 23 paths below, add paths from `unmeasured-sources.txt` (module registry and R11 counterparts), add existing same-stem headers and tracked headers matching `tulip/windows/*.h`, `tulip/shared/modula*/*.h`, `tulip/esp32s3/native*.h`, deduplicate. Count split lines, non-whitespace lines and an approximate lexical count removing block and line comments while preserving quoted strings. Count line-leading preprocessor if/ifdef/ifndef and elif/else after whitespace. Includes retained branches inside mixed units. Excludes test, build, generated, vendor, font, standalone archived port and documentation files. Git numstat under tulip including build rules gives +30/−42. Test growth is separate.

- [Native build graphs](../tulip/esp32s3/native.cmake) and [Windows Makefile](../tulip/windows/Makefile) always select MODULA_NATIVE_LVGL. Removed the MicroPython STATIC=static alias from those flags, the isolated AMY target and two probe allowlists. Remaining STATIC tokens in shared connector VM code require the opposite profile. Kept the LVGL selector, platform and scanout switches, WinMM baseline CLI, NOJU smoothing override, fault injection, validation and activation guards. The historical isolated probes are outside Full.
- [Display](../tulip/shared/display.c) and [keyboard](../tulip/shared/keyscan.c) now keep lvgl_is_repl and the two VM keyboard globals with their non-native consumers. The three VM globals represent four payload bytes. They were already absent from the native linked images. Removed the redundant tentative tfb_active declaration and the lines_bitmap extern whose commented allocation disappeared in 25bd57a1. Combined duplicated TDECK geometry/font branches and nested platform tests. The standalone refill probe retains its own timer include (see follow-up below).
- The new rectangle regression failed on accepted Release at `check_dim_xywh(2, 2, UINT16_MAX, 1)`. Narrowing the last pixel allowed an out-of-range readback. Wide exclusive ends now reject wrap and empty rectangles. Three loops no longer repeat pixel bounds guaranteed by the full rectangle check. Plain blit still clips its destination, with wide counters so a destination of 65,535 cannot wrap the loop. RGBA clipping and transparency remain intact.
- Sprite collision storage is owned by display_init through display_teardown. All 32 slots remain available. The maximum pair index is 495. A touch contributes ID 31 even when drawing sprite 31, so the writer can reach bit 496. The previous 128-byte allocation included 65 unreachable bytes. The new 63-byte request includes the touch bit, and reset clears it. The linked harness checks the last pair both ways, same ID, touch, reset and exact-end sprite loads. No serialized record, public layout, queue, task or musical setting changed.

## Kept deliberately

The [E4 retention decision](MICROPYTHON_RETIREMENT_E4_RESULTS.md) protects legacy port and shared glue evidence. Retained the mixed sources and transport references. Uncalled reusable functions for text, graphics, keyboard, storage and synthesis remain. The optional compositor needs sprite and text buffers. A 614,400-byte RGB332 frame and 61,440-byte LVGL band serve different lifetimes. Direct scanout uses the panel framebuffer. No double counting the frame as a separate heap allocation there.

Windows nm shows the two 4,256-byte MIDI input snapshots, 4,448-byte preset session, 2,080-byte RX and TX queue symbols and separate UI/owner state. Publication across threads and detached Save lifetime justify retaining them. R11 qualification retains the 1,888-byte file table through storage handle lifetimes. AMY PCM and synthesis tables are pinned dependency assets. No arbitrary changes to audio buffers, stacks, allocator or DMA reserves.

## Coverage and tests

| Windows measured scope | Accepted | Candidate | Covered delta | Percentage point change |
|---|---:|---:|---:|---:|
| Lines | 3,044/4,694 (64.8%) | 3,900/4,690 (83.2%) | +856 | +18.3 |
| Functions | 277/380 (72.9%) | 342/380 (90.0%) | +65 | +17.1 |
| Branches | 2,085/4,282 (48.7%) | 2,953/4,272 (69.1%) | +868 | +20.4 |

Changes in points use unrounded ratios. Same Windows Coverage build, GCC/gcovr filters, native link inputs policy and 23 files. No exclusions added. Coverage went from six to eight successful invocations, no failures or skips. Both ran seven smoke cases, WinMM, module normal and two canary modes and the real engine suite. Priorities by risk and reuse

1. Reuse the standalone preset contract in coverage. Check short/null/out-of-range cache and Save requests, invalid instrument payload, read-only and stopping outcomes, no writes or changed selection on rejection, and stale completion identity with the active job still owned.
2. Run the existing linked NOJU controls suite with coverage objects. Capture real LVGL, storage worker, MIDI input/acknowledgement, stalled Save, PANIC and four linked WinMM scenarios. Much of the increase comes from measuring existing regressions already run in Debug and Release.
3. Add deterministic RGB332 bounds, exact-end buffer access, transparency, sprite collisions, keyboard modifier and navigation checks in that same process. No new framework or lowered gate.

Matched by filename and source line for unchanged units, and exact byte lines in Python difflib.SequenceMatcher equal blocks (autojunk disabled) for display.c and keyscan.c using the Full revision. Parsed gcovr HTML covered and partial-covered rows as hits and checked each against JSON totals. Of 4,675 matched measured lines, 3,042 stayed hit, **843 gained hits**, 790 stayed uncovered and zero lost hits. Unmatched old rows had 2 hits out of 19, new rows had 15 out of 15. Net +856 therefore includes +13 on unmatched rows. The four-line denominator reduction alone would move baseline by under 0.06 percentage point. Branches can vary with event delivery, e.g. one fewer observed outcome for SDL focus loss at unix_display.c line 402. No file disappeared.

| Measured file | Lines before and after | Functions | Branches | Matched lines gained / lost |
|---|---:|---:|---:|---:|
| tulip/shared/amy_connector.c | 31/41 to 31/41 | 3/4 to 3/4 | 6/12 to 6/12 | 0 / 0 |
| tulip/shared/amy_voice_control.c | 410/430 to 422/430 | 25/26 to 26/26 | 388/478 to 401/478 | 12 / 0 |
| tulip/shared/desktop/unix_display.c | 110/155 to 110/155 | 9/13 to 9/13 | 40/66 to 39/66 | 0 / 0 |
| tulip/shared/display.c | 135/538 to 262/534 | 12/41 to 27/41 | 40/452 to 141/442 | 114 / 0 |
| tulip/shared/keyscan.c | 0/194 to 64/194 | 0/6 to 2/6 | 0/203 to 61/203 | 64 / 0 |
| tulip/shared/modula/midi_settings.c | 57/57 to 57/57 | 5/5 to 5/5 | 58/78 to 60/78 | 0 / 0 |
| tulip/shared/modula/midi_short.h | 15/16 to 15/16 | 2/2 to 2/2 | 20/22 to 20/22 | 0 / 0 |
| tulip/shared/modula/module.c | 73/73 to 73/73 | 10/10 to 10/10 | 63/72 to 63/72 | 0 / 0 |
| tulip/shared/modula/noju_module.c | 258/277 to 275/277 | 38/40 to 40/40 | 203/275 to 235/275 | 17 / 0 |
| tulip/shared/modula/preset.c | 119/202 to 197/202 | 15/22 to 22/22 | 115/274 to 233/274 | 78 / 0 |
| tulip/shared/modula/preset_worker.c | 0/33 to 32/33 | 0/6 to 6/6 | 0/30 to 16/30 | 32 / 0 |
| tulip/shared/modula/record.h | 7/7 to 7/7 | 2/2 to 2/2 | 4/4 to 4/4 | 0 / 0 |
| tulip/shared/modula_ui/header.c | 183/223 to 223/223 | 10/13 to 13/13 | 49/104 to 78/104 | 40 / 0 |
| tulip/shared/modula_ui/midi_input_view.c | 173/257 to 246/257 | 9/14 to 14/14 | 82/199 to 167/199 | 73 / 0 |
| tulip/shared/modula_ui/noju_view.c | 296/601 to 568/601 | 24/41 to 40/41 | 183/542 to 411/542 | 272 / 0 |
| tulip/shared/polyfills.c | 13/30 to 13/30 | 5/13 to 5/13 | 2/2 to 2/2 | 0 / 0 |
| tulip/windows/main.c | 231/370 to 231/370 | 16/18 to 16/18 | 138/286 to 138/286 | 0 / 0 |
| tulip/windows/native_lvgl.c | 35/36 to 35/36 | 3/3 to 3/3 | 14/22 to 15/22 | 0 / 0 |
| tulip/windows/native_storage.c | 35/58 to 54/58 | 3/6 to 6/6 | 25/78 to 42/78 | 19 / 0 |
| tulip/windows/win_console.c | 16/23 to 16/23 | 2/2 to 2/2 | 10/22 to 10/22 | 0 / 0 |
| tulip/windows/win_midi.c | 641/730 to 644/730 | 59/62 to 59/62 | 536/741 to 542/741 | 3 / 0 |
| tulip/windows/win_midi_bridge.c | 88/126 to 115/126 | 14/16 to 15/16 | 58/100 to 86/100 | 27 / 0 |
| tulip/windows/win_noju.c | 118/217 to 210/217 | 11/15 to 15/15 | 51/220 to 183/220 | 92 / 0 |

Highest remaining gaps include text and display helpers (272 lines), Windows process startup and shutdown (139), key conversion (130) and WinMM (86). Keep real device hotplug, timing-sensitive shutdown and exceptional backends separate from these cheap deterministic checks. The 80% long-term objective remains non-blocking and this measured scope excludes R11.

## Host resources and audio

| Windows bytes | Before | After | Change |
|---|---:|---:|---:|
| Debug PE | 11,440,522 | 11,439,886 | −636 |
| Debug .text | 1,481,792 | 1,481,632 | −160 |
| Debug .rdata / .data / .bss | 4423168 / 72464 / 3072 | 4423168 / 72464 / 3072 | 0 |
| Release PE | 12,058,237 | 12,057,601 | −636 |
| Release .text | 747,712 | 747,632 | −80 |
| Release .rdata / .data / .bss | 4424704 / 68192 / 3072 | 4424704 / 68192 / 3072 | 0 |
| AMY tracked core / steady heap | 90284 / 117876 | 90284 / 117876 | 0 |
| Compositor internal payload / PSRAM | 61136 / 1290240 | 61071 / 1290240 | −65 / 0 |

PE includes debugging, symbols and layout. GNU size -A measures linked sections separately. Windows Release nm size spans for display_invert_bg fell 128 to 112 bytes while clipped display_bg_bitmap_blit rose 192 to 208. The 65-byte saving is requested payload only, independent of allocator rounding. Allocation count stays 17 with overlays. Default and direct R11 profiles omit overlays, so their expected saving is zero. No measurement of total process peak or physical heap.

| Timed probe, µs unless specified | Before | After |
|---|---:|---:|
| Debug render mean / max | 57.8 / 555.9 | 57.9 / 195.1 |
| Release render mean / max | 30.5 / 213.2 | 40.3 / 313.3 |
| Release longest start gap | 7390.3 | 6639.2 |
| Release renders over period / gaps over 1.5 periods | 0 / 0 | 0 / 0 |
| Coverage combined edits render mean / max | 72.10 / 303.50 | 78.82 / 264.60 |
| Coverage ten-control batch mean / max | 136.45 / 303.00 | 154.51 / 354.40 |
| Coverage live recall owner / render maxima | 189.00 / 455.30 | 183.80 / 364.40 |
| Live transition max boundary step, PCM units | 348 | 348 |
| Timed edit allocations / MIDI-only and mixed high-water | 0 / 108 and 120 | 0 / 108 and 120 |

At 256 frames and 44.1 kHz the period is 5,805 µs. Start gaps can exceed one period. Release mean rose 9.8 µs in these individual runs. Debug mean changed 0.1 µs. Compared Release objdump disassembly of amy_render, amy_simple_fill_buffer, amy_voice_open and amy_voice_apply. Only call addresses differed with identical named callees. No evidence to assign the host variation to changed DSP or to infer hardware deadlines. Instrumented probes are compared only to instrumented probes.

## R11 offline builds

| Bytes | Background audio off before → after | Direct PSRAM LOCAL qualification before → after |
|---|---:|---:|
| BIN | 1,177,776 → 1,177,792 (+16) | 1,188,944 → 1,188,944 |
| ELF on disk | 11,233,392 → 11,228,496 | 11,326,492 → 11,321,596 |
| GNU size text | 545314 → 545318 | 554086 → 554086 |
| GNU size data / BSS | 632352 / 1773377 unchanged | 634748 / 1778057 unchanged |
| .flash.text | 475172 → 475176 | 483232 → 483232 |
| .flash.rodata | 620952 unchanged | 623272 unchanged |
| .iram0.text | 68859 unchanged | 69571 unchanged |
| .dram0.data / .dram0.bss | 11372 / 15160 unchanged | 11448 / 19528 unchanged |

Default display_init changed from 144 to 146 bytes in Xtensa nm. Aggregate linked text rose four bytes and image packing grew by one 16-byte step. No corresponding RAM saving. ELF includes debug data, and GNU size BSS includes address-space dummy sections. Use the named DRAM rows for live static RAM comparison. Both sdkconfig hashes match #24, as do partition table and respective bootloaders. BIN SHA-256 values from Full

- Background `0eb4145761e45c27b1b7daf2d8e7ebbfb94afe04240d9e8585da84528909a142`
- Direct qualification `276e82fa951c90a77d9c3775b750d4e8b52f04d60348094127a58e081ef57044`

## Validation time and equivalence

| Elapsed seconds | Accepted | Candidate |
|---|---:|---:|
| Development Quick | 23.60 | 24.83 |
| Full, 22 passed / 0 failed / 0 skipped each | 454.34 | 624.27 |
| Standalone preset execution | 0.115 | 0.110 |
| Linked Debug / Release tests | 19.00 / 18.79 | 18.54 / 18.15 |
| Windows coverage step including build | 39.12 | 84.38 |
| Gain | 139.01 | 161.78 |
| Windows Release build | 7.39 | 46.66 |
| R11 default / qualification build | 49.39 / 49.88 | 79.93 / 80.57 |

Quick `4f56e763-6d82-4075-9a1b-0e995fdcca97` passed 6/6 with no skips. Earlier development Quick passed 6/6 in 48.95 s with Debug recompilation. Full grew 169.93 s including rebuilds following flag and Makefile changes. Coverage's new linked controls invocation took about 19 s by consecutive report log timestamps. Do not attribute all cold build costs to the extra cases. Both Full runs include six CLI tests, 17 shutdown scenarios, 45 ESP UI/audio-off owner cases, I²S and legacy DMA, MIDI ingress/TX, audio fault recovery, license inventory and both offline builds. Debug and Release linked controls logs each rose from 21 to 22 PASS records. Counts describe different nested suites and are not additive.

All 16 [NOJU audition](NOJU_BANK_001_RESULTS.md) WAV hashes and metrics matched. The entire audition CSV SHA-256 remains `b09c7de54ec8017bf0e91bbf277fb72d93ee4d40bed0e88884786eaf52bbc1e2`. All 2,670 gain rows were identical, JSON SHA-256 `2109c4473ff9438d5aaeec829769a70726621453a0fe2193a1aa729e6b35809c`. Zero soft, hard or rail hits. All 256 live recalls with six voices and 36 assignments, PANIC, MIDI, Save, strict Reset, startup and compatibility checks passed. No preset, audio engine, storage schema or activation change.

### Focused follow-up

The supplemental [viewport harness](../tools/test_esp32_ui/test_native_viewport.c) sits outside Full. Its old 61,136-byte internal payload assertion was updated to exactly 61,071 after confirming the original against accepted sources. Initial local harness setup needed the workspace assembler on PATH and array arguments for a single define. A separate refill-only compile then exposed a missing declaration for esp_timer_get_time. The standalone probe can run without MODULA_NATIVE_VALIDATION. Restored the explicit timer include in `2a7bdfc02fc227fde9670687837f1a3de888953d`. Neither Full R11 compile database defines MODULA_REFILL_PROBE, and Windows does not define it. Reused unchanged Full results and reran all four affected viewport configurations with the final sources.

Host GCC -O2, native RGB332, existing LVGL archive, fonts and stage 2c/2e timer/cache shims. Each profile passed before and after, including failure injection and teardown. No device access.

| Viewport profile | Allocation failure points | Internal before → after | PSRAM payload unchanged |
|---|---:|---:|---:|
| Compositor | 17 | 61136 → 61071 | 1290240 |
| Compositor with refill probe | 17 | 61136 → 61071 | 1290240 |
| Background only | 2 | 0 → 0 | 675840 |
| Direct PSRAM | 1 | 0 → 0 | 61440 |

These are requested payloads measured by the host fixture. Physical R11 heap, stack, I²S, listening and timing qualification remain open under B3C → B4 → B5 and installation/recovery under #13. No hardware access, flash, deployment, distribution or integration. Await owner review.

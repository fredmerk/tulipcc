# NOJU-LIVE-001 — live preset review

[Issue #18](https://github.com/fredmerk/tulipcc/issues/18) · Modula 0.0.0-dev · Windows x86-64 and offline TULIP4_R11 · awaiting owner approval

Accepted base `156892abbced4f4b311573d976f75f2bbf1afa82`. Candidate `4dd12a2875fcd4f85b7ddd55647a89916960b49e` on `modula/noju-live-001`. Full reported dirty because the pre-existing untracked editor setting remained in place. There were no tracked modifications during the run. Documentation follows separately. No dependency changes, hardware activation, flash, partition changes or integration.

## What changed

The previous selector split factory and user sounds. The owner rejected recall during playback and the MIDI bridge discarded Program Change. The old replay path resets oscillators and cannot safely replace a playing chord. On this branch the [selector](../tulip/shared/modula_ui/noju_view.c) and [MIDI bridge](../tulip/windows/win_midi_bridge.c) both reach the same [instrument validator](../tulip/shared/modula/noju_module.c) and [preset bank](../tulip/shared/modula/preset.c).

- Slots 000–003 select Init, Bass, Pluck and Pad (instrument IDs 1–4). Slots 004–063 remain empty or reserved. User IDs equal slots 064–127. Plus and minus skip gaps without wrapping. Program Change always addresses a slot directly. The bridge consumes it in receive order on the selected channel or Omni. A nonzero Bank Select MSB or LSB suppresses programs on that channel until cleared. Channel or source cleanup also clears these bits. No generic AMY dispatch.
- The owner publishes one generation of all targets, curves' inputs, both LPF switches, acknowledged identity, edit and recovery state. The Windows owner builds a bounded user directory at startup and updates it on Save. Actual recalls validate storage again. External writers and automatic directory refresh are unsupported. The bold heading tracks acceptance. Loading is pending, and the sound may still be converging after acceptance. The view coalesces rapid steps. Request tokens distinguish MIDI publications from UI completions. A generation change discards stale edits, dismisses an open Save and preserves a newer pending load. Rejected loads retain the current sound. A failed startup-reference write after successful apply reports the playing selection and a warning.
- All 24 values exist even on Init. Width remains stored while on sine or triangle. Cutoff and Q remain editable under bypass. Zero gain stays muted and zero sustain remains valid. A filter switch never changes the waveform or raises gain. Reset strictly reloads the committed sound. Startup alone may repair one eligible independent bad value in RAM. A recovered record retains its warning and star until explicit successful Save or clean replacement, even when edits return to the recovered values. Structural errors, truncation, invalid wave, tuning, cutoff or multiple bad fields remain outside repair.
- A dialog selects a user destination, reports occupancy, accepts keyboard or touch entry and requires a second action for overwrite. Cancel submits nothing. Save is disabled when clean. The [owner](../tulip/windows/win_noju.c) verifies the source revision and generation, rechecks occupancy, and serializes the complete accepted sound with its name. A newer accepted selection cannot be saved by an older request. Only a committed Save replaces the reference and clears the star. A subsequent edit can immediately dirty it again.

## Format and compatibility

The generic library still caps payloads at 64 bytes. It accepts one explicitly configured older size/schema and invokes an instrument upgrade on a checksummed local copy, then uses the usual validation. NOJU retains the 17-byte catalog and its v1 header. Each data copy carries its own schema. The two-copy transaction stages the inactive record, then publishes the catalog. A failed catalog write can leave an unreachable copy. Startup and strict Reset use only the committed copy.

| Record | Encoding |
|---|---|
| v1, 52 bytes | Two base frequencies followed by 24 little-endian 16-bit targets in ID order. On read, legacy zero cutoff becomes bypass with a 1,000 Hz latent setting, matching the old oscillator default. Unnamed records gain the stable label User NNN. |
| v2, 64 bytes | Same words with bit 15 of each cutoff indicating bypass. The lower bits retain 100–8,000 Hz. Bytes 52–63 hold 1–12 printable ASCII bytes, excluding the edit star and leading/trailing spaces. Zero pad shorter names. The owner supplies a separate terminator in RAM. |

No automatic data migration. Explicit Save writes v2. Old applications cannot read a newly saved v2 record. Preserve a complete directory backup before testing with valuable presets.

## Musical and concurrency boundaries

[AMY voice control](../tulip/shared/amy_voice_control.c) uses the existing idle replay for an actually quiet instrument. For playing or queued work, it takes the render lock then tries the queue lock, preflights voice assignments, both envelope stores and matching lane coefficients, then retargets both lanes before either render core can consume them. No voice stealing, secondary bank, new worker or new queue. The instrument uses public engine targets. It never reads AMY internals.

- Six voices retain all 36 assignments, MIDI ownership, note clocks, velocity and pedal state. [Live edit mechanics](NOJU_LIVE_EDIT_001_RESULTS.md) anchor running envelope segments individually. Finished attack stays finished. A release can be retimed but cannot restart a completed tail. A new onset uses the selected envelope and joins current global coefficient ramps.
- Gain, tuning including hidden base Hz, duty, cutoff and Q retarget from applied values over at most 18 blocks (104.49 ms at 44.1 kHz / 256 frames). Pan supersedes any queued older pan values in place while preserving MIDI ordering and uses AMY block interpolation. Rapid changes can restart a ramp. Targets can settle before or after an envelope reaches its natural destination.
- The [prepared engine](../tools/amy_live_edit_a3bd14b.patch) crossfades shape at shared phase and blends dry and filtered audio across one block (5.805 ms) on active topology changes. It uses a fixed dry block per render core. This adds work to simultaneous dual-tone shape/filter changes. There is no storage, new allocation or logging in this render operation. The MIDI owner still performs synchronous storage outside both engine locks.

## Automated evidence

- Development Quick passed 6/6 in 22.12 s. After that run the tests gained catalog-write fault injection, successful confirmed replacement, saturation recall, v1 zero-cutoff and source-loss-during-transition checks. Full results below apply to the final code. Early development caught a misplaced acknowledgement condition at compile time, a test looking for a nested overwrite label only at screen level, and a literal newline escape joining two evidence markers. These were corrected and the affected suites rerun.
- [Core checks](../tools/test_amy_core.c) compare all 16 ordered factory pairs under pedal against newly replayed reference coefficients. They verify six unchanged onsets, all 36 mappings, unchanged allocation count, no queued stale pan and both lanes' resolved shape, topology, tuning, gain, pan, duty, Q and cutoff after 18 blocks. The 0.00001 coefficient tolerance covers float and wire conversion. The left-channel boundary guard is 1,024 PCM16 units (3.125% full scale) for this deterministic fixture. The maximum observed step was 128. Hysteretic crossings measured 261.65 Hz for MIDI 60 after a rapid return to Init, within 2 Hz for finite sampling. Attack, sustain, release, retrigger, staggered and new notes, loss cleanup, silence, same-sound reload, A→B→A and A→B→C are covered across the combined suites. A PCM bound cannot certify absence of audible clicks.
- [Linked LVGL checks](../tools/test_noju_controls.c) exercise all 24 controls on 000–003, 064 and 127 while playing. Checks include the dropdown, stepping across gaps, direct MIDI acceptance, 004/015/016/063/065 rejection, malformed input, Omni, wrong channel, nonzero bank, switch round trips, all four screenshots, name limits, Cancel, failed and successful overwrite, stale Save after Program Change, failed reads and failed startup writes. [WinMM simulation](../tools/test_win_midi.c) injects a program through the worker before loss with blocked cleanup. Existing strict storage and restart tests cover corrupt records, v1 compatibility, a 12-byte name, startup recovery without file mutation and rejected Reset. A full AMY queue still admits a complete recall without growing the pool or rearranging notes.
- In an additional temporary Release probe, a saved dual-zero-level sound reached silence, the held key became audible again after Init and Note Off returned to silence. Alternating Pad and Init on six held voices for 96 consecutive blocks changed both shapes and filters. A malloc wrapper saw zero allocations during the measured loop. Render including a peak scan averaged 60.55 µs and peaked at 76.80 µs. Submit averaged 8.35 µs and peaked at 24.20 µs with a memory store. This simulated load is separate from real file persistence.

Final Full `88b03d8f-1b9d-4fc3-b785-5a13bf290b5a` passed **22/22 in 358.361 s**, zero skipped or failed (baseline 22/22 in 358.555 s). Windows Debug/Release builds 6.32/47.96 s, MIDI CLI 12.61 s, linked Debug/Release 14.01/13.72 s, shutdown 26.87 s, coverage 64.25 s including all seven smoke tests, ESP host audio 37.00 s, legacy DMA 7.08 s, gain 21.65 s, R11 default/Direct 47.74/48.12 s. Preset, miniaudio, result contract, ESP I2S and MIDI ingress/TX, and license inventory passed. Both linked logs contain the named Save/program marker and coverage contains the 16-pair marker. Filtered coverage changed from 2,435/3,614 to 2,633/3,948 lines (66.7%), 231/301 to 244/324 functions and 1,626/3,192 to 1,781/3,524 branches. The denominator expanded faster than covered lines. The gain harness now checks the explicit LPF state. Its 556-case CSV including PCM digests matched [the original](validation/noju-gain-001/metrics.csv) byte for byte, with zero soft/hard/rail counts. Existing warnings include pinned AMY pointer casts and R11 XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND configuration symbols.

### Resource and timing comparison

Matched Windows Release and ESP-IDF 5.4.1 offline configurations. The accepted [#17 baseline](NOJU_LIVE_EDIT_001_RESULTS.md) has the same production sources as 156892ab. File sizes include symbols where present. Section sizes are bytes. Timings are observations on a non-real-time host.

| Measure | Accepted main | Candidate |
|---|---:|---:|
| Windows EXE | 11,893,231 | 11,944,130 |
| PE text / rdata | 728,464 / 4,423,488 | 735,328 / 4,423,168 |
| PE data / BSS | 52,656 / 3,072 | 60,496 / 3,072 |
| AMY tracked heap core / steady | 90,284 / 117,876 | 90,284 / 117,876 |
| Delta high water MIDI / mixed | 108 / 120 | 108 / 120 |
| Paired combined render µs | 30.10 / 349.8 | 29.70 / 173.1 |
| Paired ten-control submit µs | 9.87 / 78.9 | 9.97 / 37.6 |
| Linked control readback mean / max ms | 34.52 / 51.43 | 35.06 / 50.93 |
| Linked MIDI render mean / max µs | 47.8 / 343.6 | 36.1 / 260.1 |
| Worst Release MIDI start gap ms | 6.921 | 6.727 |
| Standalone RX / TX peaks of 256 | 256 / 128 | 69 / 200 |
| Standalone RX / TX drops of 2,240 | 42 / 8 | 0 / 2 |
| R11 default BIN | 1,170,096 | 1,173,456 |
| Default flash text / rodata | 468,500 / 619,960 | 471,832 / 619,976 |
| Default DRAM data / BSS / IRAM text | 11,356 / 12,944 / 68,859 | 11,356 / 15,032 / 68,859 |
| R11 Direct PSRAM LOCAL BIN | 1,180,032 | 1,183,392 |
| Direct flash text / rodata | 475,448 / 622,152 | 478,772 / 622,168 |
| Direct DRAM data / BSS / IRAM text | 11,432 / 17,312 / 69,571 | 11,448 / 19,392 / 69,571 |

Windows executable +50,899 file bytes and writable sections +7,840 bytes. This includes the owner directory, UI option cache, snapshot copies and dry scratch. No additional threads, synchronization primitives, audio queues, voice blocks or AMY dependencies. The overlay allocates LVGL objects on the UI thread. Total dynamic UI memory and peak stack were not isolated. Both R11 images grew by 3,360 bytes. Writable static sections grew by 2,088 bytes default and 2,096 bytes Direct, including 2,048 for two dry blocks. Direct object debug information shows oscillator state growing from 456 to 460 bytes, still within the same 480-byte aligned component. The Windows equivalent remains 504 bytes. R11 builds exclude the Windows mailbox and do not demonstrate the playable R11 UI.

Paired rows give median of run means / worst maximum over 20 alternating pairs on the common 192-block combined workload, using retained #17 Release objects and the candidate Release build. The prior rejection probe after the timed section is now an invalid-slot rejection. Over ten separate Release runs of the 16-pair test, maximum factory recall cost was 14.0 µs on the control owner, maximum render 171.7 µs (3.0% of one period). The 256-frame period is 5,805 µs. The linked MIDI run delivered 336 RX and 16 TX without loss in 1,058 blocks. Process CPU was 1.53% of one core, sampled private memory 3,300 / 3,304 / 3,232 KiB at start / peak / stopped, and handles 122 before and after. No over-period render or gap over 1.5 periods in either linked configuration. Debug's worst gap was 8.345 ms. A scheduling gap can exceed a period even when render cost is low.

The standalone transport burst deliberately stresses scheduling. Two TX drops remain, with no outstanding messages. Results varied on #17 too. No guarantee of lossless overload. The historical six short-lived allocations for six MIDI Note Off dispatches remain distinct from transition/render allocation checks. The shape crossfade still adds a second LUT pass on a changed block. Dual-tone waveform and filter changes remain an R11 timing risk.

### Storage latency

Release measurements use the real Windows file store in a temporary directory with six voices. Twenty consecutive Program Changes to the same user slot took 97.57 µs mean / 217.20 µs maximum on the owner. Forty reads consumed 1.843 ms total with no catalog writes. Alternating slots 064 and 127 twenty times took 3.562 ms mean / 3.990 ms maximum. Forty reads consumed 3.898 ms and twenty startup-reference writes 67.078 ms in total. Debug maxima were 0.247 and 5.677 ms. An earlier development run reached 33.120 ms for one alternating selection. These calls can delay the next MIDI message for multiple periods. Audio can render after the engine lock is released, before directory persistence returns. The harness measured owner latency separately from render time. It does not establish a maximum real-world disk stall or gap-free output on all systems.

## One operator review

On the validation workstation, open `.idf/noju-live-001/NOJU-LIVE-001.zip` or the individual files in the same directory. Generated files remain outside Git. The four PNGs are native 1024 × 600 RGB332 framebuffer captures of clean, edited, dropdown and Save states. They show test fixture names in a temporary directory. Touch comfort, long-name legibility and actual display brightness need physical review.

1. Compare held-before/after and pedal-before/after at fixed, comfortable volume. These matched, unnormalized stereo PCM16 WAVs come from the offline Windows Release engine at 44,100 Hz, 215,040 frames each (4.88 s). Held starts with Init on key 60. Pedal starts with six Pad voices, keys released at 0.58 s under pedal. The five requests are Bass at 0.78 s, Pluck at 1.45 s, Init at 1.50 s, Pad at 1.56 s, then Bass (held) or Init (pedal) at 2.23 s. Key or pedal up at 3.28 s. Base rejected all five per take. Candidate accepted all five.
2. The first 34,560 frames match exactly within both pairs. The first different sample occurred one frame into the next rendered block (about 23 µs of audio after the block boundary). This measures PCM divergence for a boundary-aligned offline request. Real input also incurs routing, validation, block scheduling, device buffering and potentially synchronous storage. The largest left-channel boundary steps were 20 and 74 PCM16 units. The final 4,096 frames are silent. Listen for natural changes, especially a genuinely quiet Pluck, and for unwanted clicks, attacks or hanging releases.
3. On Windows with an expendable data directory, hold overlapping keys, add pedal, step through sounds and send rapid program numbers. Check new notes, tails and eventual silence. Edit width before selecting pulse and adjust cutoff before engaging LPF. Save a named copy, cancel and confirm overwrite, switch via MIDI with Save open, Reset and restart. Review selector, star, master and MIDI accessibility together.

Physical R11 dual-core timing, stack, RAM/PSRAM headroom, touch, storage interference, interrupted writes and sound remain unqualified. Hardware MIDI, two-device switching and activation still require their existing gates. Preserve B3C → B4 → B5. Synchronous storage [#12](https://github.com/fredmerk/tulipcc/issues/12), PANIC, preferences and new factory sounds stay separate. No human acceptance is claimed.

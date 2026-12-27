# NOJU-LIVE-EDIT-001 — playing while editing

[Issue #17](https://github.com/fredmerk/tulipcc/issues/17) received [owner acceptance for integration](https://github.com/fredmerk/tulipcc/issues/17#issuecomment-8127430555). Physical R11 qualification remains open. Modula 0.0.0-dev. Accepted base 210ff199fb2ab5d1be924b45c81345cb7867f22e. Code and tests b84844a76aca0bc3428d131846fd7b8b1b27febd. Windows x86-64 and ESP32-S3 TULIP4_R11 offline. The final Full checkout had no tracked modifications. The identity reports dirty because of an unrelated untracked editor setting. No generated audio in Git.

## Musician's contract

All 24 applicable targets can change during playback. No idle exception requested. The Windows view reports what the owner accepted. The sound may still be converging. A busy render lock or full pan queue can reject an edit without changing that target. The view retries short contention at most twice. Invalid batches are rejected before mutation. Saving captures accepted values even during a glide. Loading, resetting and changing whole presets still require idle. [Storage and recovery](ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery) and [instrument ownership](NOJU_ARCH_001_RESULTS.md) remain applicable.

| A / B ID | Range in the [NOJU schema](../tulip/shared/modula/noju_module.c) | Sound during editing |
|---|---|---|
| 1 / 2 Pan | 0–100 | Six timed deltas per tone, existing block pan interpolation |
| 3 / 4 Level | 0–40% | Existing 100 ms gain ramp with easing at mute |
| 5 / 6 Cutoff | 100–8,000 Hz | Existing log frequency ramp. A preset's zero bypass disables cutoff and Q |
| 7 / 8 Resonance | Q 0.50–1.20 | Existing linear coefficient ramp |
| 9 / 10 Detune | −50…+50 cents, center 50 | Sine glide extended to sounding triangle and pulse voices |
| 11 / 12 Pulse width | 10–90% | Existing duty ramp. Only available with pulse selected |
| 13 / 14 Pitch | −12…+12 semitones, center 12 | Glide from applied tuning to the latest combined pitch and detune |
| 15 / 16 Waveform | Sine, triangle, pulse | Same phase, old shape down and new shape up across one block. No Note On |
| 17 / 18 Attack | 1–5,000 ms | Retime a running attack from its current scale. A completed attack stays complete |
| 19 / 20 Decay | 1–5,000 ms | During attack, schedule the new decay. During decay, retime only what remains. After decay, affect future notes |
| 21 / 22 Sustain | 0–100% | During attack, change the decay destination. During decay, approach the new destination over the remaining interval. At hold, approach it over four blocks, including recovery from zero |
| 23 / 24 Release | 1–5,000 ms | Before release, update the coming tail, including while pedal-held. In release, retime from the current scale. Completed tails stay silent |

Each note starts with the latest full ADSR. Once AMY starts release, attack, decay and sustain edits affect future notes only. Pedal-held notes follow their current phase until pedal up. A real retrigger clears the previous note's temporary segment. Each voice uses its own clocks. Different keys can therefore be in attack and hold under one knob.

## Implementation and limits

Previously NOJU required idle for pitch, non-sine detune, waveform and ADSR. Simply changing the widget would leave the engine guard intact. Replacing absolute breakpoint times could also replay attack or jump in level. The [shared voice editor](../tulip/shared/amy_voice_control.c) now captures the applied AMY envelope scale and remaining segment fraction on the owner under the render lock. It keeps the next note's breakpoint values separate from the current anchor. Durations use sample counts, with at least one block for a moving boundary. No envelope or oscillator allocation during an edit.

The [build-local AMY patch](../tools/amy_live_edit_a3bd14b.patch) uses the pinned engine's envelope interpolation, phase accumulator and additive LUT renderers. It renders two complementary amplitude ramps into the existing buffer only for a changed sounding shape. Only one phase advance survives. The normal filter runs on the sum. Rapid requests within a block retain the original source and latest destination. There is no extra voice, oscillator, sample buffer or allocator. Triangle and pulse refresh their band-limited table during tuning. Silent coarse/non-sine changes can apply immediately. Sine detune keeps its prior ramp.

At 44.1 kHz, 256 samples give a 5.805 ms period. One block limits the extra waveform pass to the transition and avoids a hard sample splice. Four blocks (23.22 ms) smooth hold-level steps while remaining quicker than the 18-block pitch and coefficient ramps (104.49 ms, 100 ms rounded up). These choices need listening approval. The existing pre-render hook steps coefficient ramps before either core consumes them. The voice's render path evaluates its own envelope and one-shot fade. No new waits, queues, threads, I/O or logging in rendering. The AMY gitlink stays at a3bd14b6c6594ac01ee075e30e07c511bb89c471. [Preparation](../tools/prepare_amy_core.py) applies the same patch to both builds.

## Evidence

[Quick](../tools/Invoke-ModulaValidation.ps1) passed 6/6 in 26.49 s during development. Subsequent focused Debug checks added overlap, waveform crest, contention and mid-glide save cases. Full run `0ba0f314-c4b6-450c-8c9c-3e448a6eaabb` passed 22/22, zero failures or skips, in 358.555 s (accepted baseline 269.385 s). Windows Debug/Release builds took 6.465/49.530 s, MIDI CLI 12.598 s, linked NOJU Debug/Release 13.619/13.588 s, shutdown 27.083 s, coverage 63.083 s, gain 21.078 s and R11 default/direct 48.134/48.251 s. Preset, result contract, miniaudio, ESP host audio, I2S, legacy DMA, MIDI ingress/TX and license checks also passed. Build and suite times include workstation and cache effects.

- [Core harness](../tools/test_amy_core.c) checks both tones separately, one held MIDI 60, six simultaneous notes, two staggered onsets, pedal, release and retrigger. Both tones measured 261.63 → 523.27 Hz. The base tolerance is ±2 Hz, octave ratio ±0.01 and alternating ±50-cent ratios ±0.006, allowing discrete crossing positions. A reversal must leave the applied coefficient unchanged at submission then move in the new direction by less than 0.12 octave on the first block.
- Six directed waveform changes per tone kept the original onset, velocity and phase at submission. The largest left-channel boundary difference was 22 PCM16 units (guard <1,024 for this fixture). Squared peak/RMS ratios 2.007, 3.017, 1.404 distinguished sine, triangle and pulse (triangle at least 0.2 above sine and pulse at least 0.2 below). This is a regression guard for a deterministic note, not proof of click-free audio at every pitch.
- AMY scale immediately before/after segment edits differed by less than 0.0001. Tests check attack growth, settled decay, hold mute and return, audible retimed release, subsequent silence and fresh onset. Simultaneous attack and hold on two keys exercise independent anchors. The first development allocation assertion included MIDI dispatch. Separating it exposed six short-lived allocations in six Note Off submissions outside editing/rendering. A temporary Release malloc wrapper counted six on **both** revisions. The test checks return to the same tracked heap and zero allocations in the 96 edit/render iterations.
- All 24 IDs are exercised on both enabled filters and alternating pulse/triangle, 48 batches held and 48 sustained. Each batch uses 12 pan deltas, drains in one render and leaves no silent block. Existing saturation now checks non-queue edits while pan rejects. Lock contention retains previous targets. Saving during a pitch glide persists the final accepted pitch. The earlier malformed-batch and restart tests remain required.
- [Linked LVGL](../tools/test_noju_controls.c) Debug and Release explicitly passed the new sustained pitch, dependent waveform/width and ADSR readback marker, with busy preset rejection, 64 concurrent ten-control batches and final convergence. [Coverage](../tools/Measure-WindowsCoverage.ps1) requires the new core marker. Campaign lines 2,380/3,561 → 2,435/3,614, functions 231/301, branches 1,626/3,192. This filtered scope excludes vendor sources and does not measure target execution.
- A temporary tap on the common offline Debug suite matched **8,517,632 bytes** from 210ff199 exactly. The comparison omits the oscillator/ADSR scenario that previously required busy rejection and updates the mode expectation. It excludes the new edit sequences. Gain replay matched the accepted CSV byte for byte across 556 cases with no soft clipping, hard clipping or rail hits.

## Resources and timing

| Matched configuration | 210ff199 | b84844a7 |
|---|---:|---:|
| Windows Release EXE bytes | 11,885,875 | 11,893,231 |
| PE text / rdata bytes | 727,200 / 4,423,552 | 728,464 / 4,423,488 |
| PE data / BSS bytes | 52,656 / 3,072 | 52,656 / 3,072 |
| AMY tracked core / steady heap bytes | 90,284 / 117,876 | 90,284 / 117,876 |
| MIDI-only / mixed peak delta nodes | 108 / 120 | 108 / 120 |
| Release combined render µs | 29.64 / 295.0 | 29.50 / 337.0 |
| Release ten-control submit µs | 9.83 / 32.2 | 9.75 / 152.9 |
| Release UI acknowledgement mean / max ms | 35.86 / 51.36 | 34.52 / 51.43 |
| Linked Release MIDI render mean / max µs | 34.3 / 164.6 | 47.8 / 343.6 |
| Linked Release worst start gap ms | 6.707 | 6.921 |
| Synthetic RX / TX peak entries of 256 | 68 / 162 | 256 / 128 |
| Synthetic RX / TX drops of 2,240 each | 0 / 9 | 42 / 8 |
| R11 default audio off BIN bytes | 1,169,616 | 1,170,096 |
| Default flash text / rodata | 468,020 / 619,960 | 468,500 / 619,960 |
| Default DRAM data / BSS / IRAM text | 11,356 / 12,944 / 68,859 | 11,356 / 12,944 / 68,859 |
| R11 Direct PSRAM LOCAL BIN bytes | 1,179,552 | 1,180,032 |
| Direct flash text / rodata | 474,968 / 622,152 | 475,448 / 622,152 |
| Direct DRAM data / BSS / IRAM text | 11,432 / 17,312 / 69,571 | 11,432 / 17,312 / 69,571 |

Paired render and submission rows are medians of run means / worst maximum over 20 alternating Release pairs using the same 192-block combined harness. Across ten Release runs of the new 96-block six-voice workload, render measured 45.23 / 167.7 µs and control 24.46 / 80.8 µs by the same method. Worst observed render took 2.9% of 5,805 µs. The additional workload includes a PCM peak scan. It has no equivalent on main because the edits were rejected there. Host timing is scheduler-sensitive.

[Baseline Full](https://github.com/fredmerk/tulipcc/pull/16#issuecomment-8126858262) and candidate linked Release MIDI workloads each delivered 336 RX and 16 TX without loss or render overrun. The new Release run recorded 1,057 blocks and no gaps over 1.5 periods. Debug recorded one 8.961 ms gap. The standalone [WinMM benchmark](../tools/test_win_midi.c) alternates drainable and deliberate overload bursts. Its [launcher](../tools/test_win_midi_cli.py) links neither NOJU nor AMY. RX saturation triggered 256 recovery discards and finished with zero outstanding. TX can also reject on contention. A targeted repeat passed with RX/TX peaks 118/146, drops 0/3, zero recovery discards and nothing outstanding. The benchmark, transport and queue code are unchanged. Burst loss varies with scheduling. This is not a lossless overload guarantee.

Windows synthinfo grew from 488 to 504 bytes inside the same 512-byte aligned allocation region. R11 Direct object debug information shows 444 → 456 bytes. AMY rounds this component to 32-byte boundaries (448 → 480), so budget an extra 32 bytes per allocated oscillator, estimated +1,152 bytes for 36 assignments alone. This excludes other engine oscillators and allocator overhead. Neither target adds allocation calls. Both ESP-IDF 5.4.1 builds grew by 480 bytes of flash text with unchanged static writable sections. Existing configuration warnings include XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND. Windows Release grew by 7,356 file bytes including symbols, with 1,264 additional text bytes.

## Listening and operator review

Four original, unnormalized stereo PCM16 WAVs from the offline Release instrument are kept outside Git in `.idf/noju-live-edit-001/NOJU-LIVE-EDIT-001.zip` on the validation workstation. Each file has 215,040 frames at 44,100 Hz (4.88 s). Within each pair the initial sound, gain, note events and control requests match. The baseline executes the old rejection policy. Adjust playback volume cautiously and keep it fixed between takes.

1. Compare `shape-before.wav` and `shape-after.wav`. Init, one held MIDI note 60 at velocity 100. Triangle at 0.52 s, +50 cents at 1.07 s, +7 semitones at 1.54 s, pulse at 2.06 s, pitch center at 2.61 s and sine at 3.05 s. Release at 3.54 s. Baseline accepted one of six requests. Candidate accepted six. Check the glides and shape boundaries for unwanted steps.
2. Compare `adsr-before.wav` and `adsr-after.wav`. Pad with 1,200/800/1,200 ms attack/decay/release on both tones. Six notes under pedal. Shorten attack at 0.23 s and decay at 0.90 s. Release keys at 1.51 s, change sustain at 1.83 and 2.26 s, lift pedal at 2.84 s and shorten the tail at 3.11 s. Baseline rejected all ten requests. Candidate accepted ten. Listen for smooth movement and a clean end. Both pairs are byte-identical up to the first edit and end with at least 4,096 silent frames.
3. On the tested Windows Release build, use a physical keyboard and pedal. Hold overlapping low and high notes, reverse pitch and waveform rapidly on A and B, verify pulse-width enablement and filter bypass, then edit each ADSR phase. Listen for repeated attacks, silence, clicks, stale pitch and stuck notes. Release pedal and retrigger. Confirm fresh notes use the latest values. Check edited indication, Save, idle Reset and restart using an expendable slot.

No physical R11 run, human listening pass, touch or hardware timing claim. Qualify worst-case two-core rendering, stack, internal RAM/PSRAM, queue loss, scheduling, touch response and audible behavior on R11 before release. No flash, activation, gain, preset transitions, Program Change or storage scheduling changes.

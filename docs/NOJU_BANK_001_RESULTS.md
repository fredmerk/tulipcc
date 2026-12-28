# NOJU-BANK-001 | Factory bank listening candidate

[Issue #24](https://github.com/fredmerk/tulipcc/issues/24) · Modula 0.0.0-dev · awaiting owner musical review before integration.

## Listen locally

Open `C:\WORSPACE\tulipcc\tulip\windows\build-standard\native\noju-bank-001\` in Explorer or VS Code. Play the 16 top-level WAVs at one comfortable setting. Compare bass 001/004/005, leads 006/007 against 000, keys 008/009, short and decaying sounds 002/010/011, then chords and swells 003/012–015. Listen for low-end weight, separation between pairs and the long hold and release at the end. The stress subdirectory contains test signals at different settings and is excluded from this listening set.

| WAV | Design intent | Peak dBFS | Whole clip RMS dBFS | Mean L/R in PCM units |
|---|---|---:|---:|---:|
| 000 Init.wav | Single sine reference | -22.61 | -38.43 | -0.78 / -0.78 |
| 001 Bass.wav | Triangle over sine sub | -22.33 | -39.50 | -1.07 / -1.07 |
| 002 Pluck.wav | Short pulse and octave | -26.06 | -54.58 | -0.56 / -0.41 |
| 003 Pad.wav | Wide detuned triangles | -24.49 | -41.04 | -1.64 / -1.64 |
| 004 Low Tide.wav | Round sine sub with a dark upper triangle | -19.35 | -36.30 | -1.27 / -1.27 |
| 005 Copper.wav | Fast filtered pulse with triangle sub | -23.97 | -41.69 | -1.49 / -1.49 |
| 006 Drift Lead.wav | Gentle onset with 438/441 Hz beating | -22.68 | -39.68 | -1.30 / -1.30 |
| 007 Hollow Lead.wav | Hollow pulse reinforced at the third harmonic | -21.78 | -40.21 | -1.31 / -1.31 |
| 008 Soft Keys.wav | Soft fundamental with a fading octave | -22.00 | -43.43 | -1.40 / -1.44 |
| 009 Glass Keys.wav | Fast bright triangle with a high sine partial | -25.56 | -48.49 | -1.33 / -1.38 |
| 010 Wood Pluck.wav | Short low-pass attack with a woody near-third harmonic | -24.92 | -52.11 | -0.55 / -0.55 |
| 011 Bell Dust.wav | Inharmonic sine pair fading to zero | -22.16 | -44.80 | -1.12 / -1.17 |
| 012 Velvet.wav | Close tuning for gently moving chords | -23.42 | -39.93 | -1.49 / -1.49 |
| 013 Air Choir.wav | Long swell with a slightly sharp octave | -20.97 | -39.08 | -1.92 / -1.93 |
| 014 Amber String.wav | Bowed onset with beating pulse and triangle | -23.06 | -39.87 | -1.53 / -1.52 |
| 015 Night Bloom.wav | Slow low-register fifth with a dark upper tone | -20.42 | -37.90 | -2.08 / -2.16 |

The RMS includes rests and tails. Short plucks intentionally have low integrated levels. No normalization, compression, post-processing, effects or gain compensation. All 16 files have different hashes, signal in each event window and zero soft, hard and rail hits. Each ends in at least 51,767 consecutive silent frames (1.17 s, shortest silence on Night Bloom). The final 500 ms are automatically checked. Full precision, DC means and WAV SHA-256 are in `audition.csv`. Two candidate renders gave the same CSV SHA-256 `b09c7de54ec8017bf0e91bbf277fb72d93ee4d40bed0e88884786eaf52bbc1e2` on this Windows checkout. All four original WAV hashes and metrics match the pre-extension render at accepted main.

## Source and reproduction

The twelve new patches and test phrase are original Modula contributions under MIT, created directly from the public NOJU parameters for this issue. No factory dumps, AMY factory content, third-party audio, commercial patch transcriptions or external generator. The four existing patches are unchanged. [noju_bank](../tulip/shared/modula/noju_module.c#L57-L106) gives exact names, attack/decay/sustain/release, then waveform, base Hz, level, pan and low-pass cutoff for A and B. Zero cutoff indicates bypass. Existing construction supplies all other defaults including latent values. Only catalog data, [IDs](../tulip/shared/modula/noju_presets.h) and the Program Change bound changed in production. A compile-time check ties the last ID to the table length. No engine, gain, storage, UI, task or dependency change.

From the repository root with the documented Windows tools, build Release once and run the desired measurement.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
python -B tools/noju_gain_001/measure.py --listen
python -B tools/noju_gain_001/measure.py
```

The [listening fixture](../tools/noju_gain_001/measure.c#L127-L146) routes MIDI through the real Windows NOJU/AMY linked harness. Master and velocity 100, bus 0, instrument level 1, no edits or pedal. After 32 settling blocks each WAV contains 2,600 blocks of 256 frames at 44,100 Hz, stereo signed PCM16 (665,600 frames, 15.093 s). [The writer](../tools/noju_gain_001/measure.py) checks byte-for-byte PCM readback. Times below are zero-based block offsets and durations. Multiply by 256/44100 for seconds.

| Passage | Start blocks | Lengths | MIDI notes in order |
|---|---|---|---|
| Registers | 16, 164, 312 | 94 each | 36, 55, 72 |
| Hold | 472 | 380 | 57 |
| Motif | 962, 1026, 1066, 1150, 1202 | 48, 28, 62, 38, 90 | 50, 57, 65, 60, 64 |
| Chord | 1392 | 226 | 45 + 55 + 64 |
| Six voices | 1760 | 410 | 38 + 45 + 53 + 60 + 64 + 69 |
| Release and rest | 2170 | 430 | All off |

## Validation

Accepted base `b4ab661677ec727a36eb7fd71409f6352e59a2f5`. Tested revision `f7d3db5087704d604ba5efc1d003671bf7d67a77` on `task/24-noju-bank-001`. Dirty flag true from unrelated untracked `.vscode/settings.json`, preserved. Windows x86-64 GCC 15.2.0, TULIP4_R11 ESP-IDF 5.4.1 Xtensa GCC 14.2.0, AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.

- During development the first Quick exposed an unsettled test reference after Reset. Capturing after 18 blocks restored comparison against the settled targets. A focused UI run exposed the new first substring match for W (Low Tide). The updated test still checks Warm Keys. Both focused tests passed on rerun. Final development Quick `438b8b60-c497-4731-ba69-f4a69945a6a5` passed 6/6 in 23.60 s, zero failures or skips. Result-contract fixtures also passed.
- The real-engine and LVGL suites cover 128 entries, first boot, read-only factory 000–063, slot + 1 for 000–015 and EMPTY 016–063. User 064–127 retains direct numbering, empty initial state, Save/restart and v1/v2 checks. Numeric and substring search, wrap, wrong channel, unsupported bank and Program Change, all 24 controls, dirty state, strict Reset and PANIC are exercised.
- All 256 ordered recalls use a six-note chord held by sustain with live edits. Tests compare both tones to settled targets, all 36 assignments, unchanged note clocks, audible output, no allocation during transition, pedal release, preserved Note Off and silence. Rapid recall and fresh-note checks remain enabled.
- One final Full via `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full`. Local directory `.idf/validation/e51352e6-de25-40b7-879f-cf946a8eed76/` contains summary.json and logs. **22 passed, 0 failed, 0 skipped in 454.34 s** including linked Windows Debug/Release, shutdown, gain, coverage, ESP audio/I²S/MIDI and legacy DMA host checks, license inventory and both offline builds. Windows coverage within measured scope reached 3,044/4,694 lines (64.8%), 277/380 functions (72.9%) and 2,085/4,282 branches (48.7%).

### Gain and stress

[NOJU-GAIN-001](NOJU_GAIN_001_RESULTS.md) replayed with unchanged gain, soft threshold 29,491 and sample verification. All 556 historical JSON rows equal the saved original results field for field, including stored WAV hashes. The new cohort adds 12 × 176 cases plus its own worst-case master 50 and 0 replays. Normal C4 and six-note chord at velocity 100/127, levels and Q extremes, clusters, octaves and harmonic stack with sine/pulse and cutoff sweeps use the original two-second hold and 1.5-second release window rounded up to blocks. The worst case in each cohort also repeated at master 100 with equal peak and held RMS.

| Case at master 100 and velocity 127 | Pre-curve PCM | Margin dB | Peak dBFS | Held RMS dBFS |
|---|---:|---:|---:|---:|
| Highest factory setting, Night Bloom six-note chord | 3,729 | 17.96 | -18.88 | -29.91 |
| Original stress maximum, Pad | 19,991 | 3.38 | -4.29 | -21.02 |
| New stress maximum, Drift Lead | 19,996 | 3.37 | -4.29 | -21.01 |

Both stress maxima used the harmonic stack with forced pulse, maximum levels, hard left pan and 740 Hz filter override on enabled filters. The listening WAVs use the actual factory patches. Across all 2,670 rows, zero soft, hard, rail or pre-curve verification discrepancies. Raw data in the listening directory under `stress/metrics.csv` and `stress/metrics.json` (JSON SHA-256 `2109c4473ff9438d5aaeec829769a70726621453a0fe2193a1aa729e6b35809c`). No audio tracked, bundled or uploaded.

### Resources and deadlines

Comparison with accepted [R11-RUNTIME-001](R11_RUNTIME_001_RESULTS.md), including Windows Full logs `50aea528-e575-4da3-ac6d-598cb72c6c93`. Windows and R11 binaries include build identity. Figures in bytes.

| Windows x86-64 | Accepted | Candidate | Delta |
|---|---:|---:|---:|
| Release PE | 12,056,189 | 12,058,237 | +2,048 |
| .text | 747,712 | 747,712 | 0 |
| .rdata | 4,423,808 | 4,424,704 | +896 |
| .data + .bss | 71,264 | 71,264 | 0 |
| Tracked AMY core / steady heap | 90,284 / 117,876 | 90,284 / 117,876 | 0 / 0 |

| Windows probe | Accepted | Candidate |
|---|---:|---:|
| Release render mean / peak µs | 32.5 / 219.5 | 30.5 / 213.2 |
| Release renders over 5,805 µs / start gaps over 1.5 periods | 0 / 0 | 0 / 0 |
| Release longest start gap µs | 7,251.0 | 7,390.3 |
| Coverage combined edits render mean / peak µs | 111.75 / 227.30 | 72.10 / 303.50 |
| Coverage live pairs / largest block boundary step in PCM | 16 / 128 | 256 / 348 |
| Coverage recall owner / render maxima µs | 140.30 / 544.90 | 189.00 / 455.30 |

The transition step stayed under the existing 1,024 limit. Tracked allocations during combined edits stayed at zero. The release probe measures execution separately from scheduling gaps. The longest gap exceeded one period. These are individual host runs, subject to scheduling and instrumentation, with a larger transition matrix. They establish neither a speedup nor R11 timing.

| Offline R11 | BIN accepted → candidate | ELF text / data / BSS | ELF deltas |
|---|---:|---:|---:|
| BACKGROUND_ONLY, audio off | 1,176,912 → 1,177,776 | 545314 / 632352 / 1773377 | 0 / +864 / 0 |
| DIRECT_PSRAM, LOCAL qualification audio | 1,188,080 → 1,188,944 | 554086 / 634748 / 1778057 | 0 / +864 / 0 |

The extra 864 bytes per image cover 720 bytes of constant patch structs (Xtensa symbol `noju_bank` grew from 300 to 1,020 bytes), name strings and layout. No new runtime buffers. Effective sdkconfig SHA-256 `196665ba6b6b20062fb1e049d4a609f04a6671ca307c4af77dbca4cd7e4b5396` for both profiles. Partition and respective bootloader hashes still match the [offline inventory](R11_NATIVE_001_RESULTS.md#offline-inventory).

- Default BIN SHA-256 `3bdcdaf52eeb17f67b0bc59aba8c46127481b6db4d903bfc985b2d266b28bade`
- Qualification BIN SHA-256 `09f889af977db99a0777edd8a8355d6757b4d397924c657e7e18bf95a81425a0`

## Open review

Owner listening and relative balance remain open. The offline results do not qualify physical R11 output, levels, heap, stack or deadlines. Preserve B3C → B4 → B5 and #13 installation/recovery gates. No hardware access, flash, activation, installation, distribution, package refresh or integration.

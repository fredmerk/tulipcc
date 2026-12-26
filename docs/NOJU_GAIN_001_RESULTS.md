# NOJU-GAIN-001 offline gain assessment

Human review accepted NOJU-GAIN-001 within the offline scope and confirmed
retention of the current gain staging and all four original presets. The
strongest factory-preset case peaked at
−19.61 dBFS. The strongest supported stress case peaked at −4.29 dBFS, with
3.38 dB of margin before AMY's output soft-clipping curve. Across 556 cases
there were zero soft-clipped, hard-clipped or PCM-rail samples. The factory
results reflect isolated engine levels and do not establish a listening
level at an audio device.

## Factory presets

Master was 100%. Each cell gives **peak / held RMS** in dBFS. Peak is the
largest absolute sample on either channel over the held note and release.
RMS combines both channels over the 88,320-frame hold (2.003 s), including
any silence within it. Release lasts 66,304 frames (1.503 s). For example,
the six-note Pluck at velocity 127 measured −37.54 dBFS RMS over the first
203 ms and −47.48 dBFS over the full hold.

| Preset | C4, v100 | Six notes, v100 | C4, v127 | Six notes, v127 |
| --- | ---: | ---: | ---: | ---: |
| Init | −35.39 / −40.44 | −21.70 / −32.66 | −33.32 / −38.36 | −19.61 / −30.58 |
| Bass | −32.50 / −41.54 | −25.46 / −36.61 | −30.41 / −39.45 | −23.39 / −34.52 |
| Pluck | −36.09 / −58.40 | −22.60 / −49.56 | −34.00 / −56.31 | −20.51 / −47.48 |
| Pad | −34.60 / −43.39 | −25.10 / −35.63 | −32.52 / −41.31 | −23.02 / −33.55 |

The simultaneous six-note voicing used MIDI notes 48, 55, 60, 64, 67 and 72.
At velocity 127, it raised peak by 7.03–13.71 dB and held RMS by
4.93–8.84 dB relative to C4 alone, depending on preset. Switching velocity
100 to 127 raised factory peaks by 2.07–2.09 dB.

## Maximum tone levels and resonance

Both tones were set to their supported maximum of 40% using the parameter
API in the offline instance. This includes raising Init's factory-muted
Tone B. Values below are peak / held RMS in dBFS at velocity 127 and master
100%. The high-Q columns use the factory cutoff and set each enabled filter
to Q 1.20. A bypassed filter stays bypassed.

| Preset | C4, levels 40% | Six notes, levels 40% | C4, levels 40% and max Q | Six notes, levels 40% and max Q |
| --- | ---: | ---: | ---: | ---: |
| Init | −24.78 / −29.84 | −11.09 / −22.06 | −24.78 / −29.84 | −11.09 / −22.06 |
| Bass | −26.18 / −35.02 | −18.88 / −30.02 | −25.84 / −34.82 | −18.58 / −29.63 |
| Pluck | −26.24 / −50.18 | −13.65 / −40.76 | −26.24 / −50.03 | −12.87 / −40.60 |
| Pad | −26.63 / −35.29 | −16.78 / −27.53 | −26.28 / −35.17 | −16.52 / −27.34 |

The expanded sweep used six voicings spanning low, middle and high
clusters, octaves and harmonically related notes. It varied enabled
filter cutoffs from 100 Hz to 8 kHz. Additional stress cases used both
sine or both pulse tones, hard-left pan, 1 ms attack, 10 ms decay and
100% sustain. Each case used a fresh offline core, and the harness
verified voice assignment, velocity 127 as AMY's internal 1.0, and settled
tone levels and resonance before measurement.

The strongest case was Pad with two 40% pulse tones, Q 1.20 and cutoff
740 Hz on both filters. MIDI notes 48, 60, 67, 72, 76 and 79 produced
a left-channel peak of 19,991 PCM counts. Held RMS was −18.01 dBFS on
the left and −21.02 dBFS over both channels. The peak was 4.29 dB below
full scale and 3.38 dB below the first nonlinear input. Repeating that
case at master 50% reduced peak by 6.02 dB to −10.31 dBFS. At 0% the
output was digitally silent.

## Gain path and scope

1. NOJU sets the two oscillator amplitude coefficients per voice. AMY
   combines the tone coefficient with MIDI velocity and envelope, filters
   each oscillator when enabled, and mixes with equal-power stereo pan.
   The per-instrument AMY level was 1.0. The largest observed oscillator
   buffer magnitude was 0.582, and the largest pre-master bus magnitude
   was 6.125 in AMY's signed fixed-point sample units. A bus value above
   1.0 is valid at that stage.
2. The Windows master sends `percent / 100` to AMY bus 0. AMY applies its
   internal 0.1 multiplier with a one-block ramp on changes. The measured
   settled bus factors were 0.099976, 0.049988 and 0 at 100%, 50% and mute.
   The final converter enters its soft curve at 29,491 pre-curve counts
   and hard-clamps from 34,405. The harness read the bus without altering
   it and reproduced all 171,941,888 output channel samples bit-for-bit
   using AMY's multiplication, curve and conversion.
3. The Windows miniaudio callback passes engine PCM through a ring buffer
   to its signed 16-bit output. Windows session and endpoint gain,
   device/DAC gain, speakers and perceived loudness are outside this
   offline measurement.

These deterministic cases establish margin for the tested settings.
Filter feedback intermediates, arbitrary phase histories and physical
playback levels were outside the measurement. The results do not justify
a global gain boost or a limiter change. Physical audio qualification
remains open on Windows and R11. The occasional Windows crackles remain
open, and their cause is undetermined. [Crackle observation](TECHNICAL_DEBT.md#windows-noju-audio-crackles)
· [R11 qualification gates](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)

## Artifacts and reproduction

Modula `0.0.0-dev`, Windows x86-64 Release, GCC 15.2.0,
`a0210ba10713e7ca621832940b2e856bf1377977`, dirty due to the pre-existing
untracked workspace settings. AMY is pinned at
`a3bd14b6c6594ac01ee075e30e07c511bb89c471`. The Release product executable
SHA-256 is `a511de437375475b11b161c9631f57e992487bde8308394c6ffa96884b91a653`.

From the repository root, build Windows Release with the documented
wrapper and run the assessment driver.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
python tools/noju_gain_001/measure.py
```

The driver reuses the existing checked-core test harness, Windows MIDI
route, NOJU control API and Release objects. It writes CSV, JSON and
selected WAVs to the ignored directory
`tulip/windows/build-standard/native/noju-gain-001/replay/`. The WAVs
retain the engine's 44.1 kHz stereo signed 16-bit PCM. The archived CSV
contains every accepted case, including channel peaks, RMS, limiter counts
and WAV checksums. [Assessment driver](../tools/noju_gain_001/measure.py)
· [Accepted metrics](validation/noju-gain-001/metrics.csv)

The archived driver reproduced all 556 cases exactly in both CSV and JSON,
with matching SHA-256 hashes for all 15 selected WAVs.

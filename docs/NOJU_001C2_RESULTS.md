# NOJU-001C2 live tone levels and low-pass controls

Base revision `9b4efbbcb483160f6b6a54d83880ae5ec44585a3`. C2 is accepted
for development after human listening and Windows Release playback. NOJU retains six
voices and 36 oscillator assignments on Windows x86-64 and TULIP4_R11.

## Parameter contract

| Stable IDs (A / B) | Units and range | Built-in defaults |
|---|---|---|
| 3 / 4 level | 0–40 percent of AMY oscillator gain | Init 30/0, Bass 28/21, Pluck 23/10, Pad 21/19 |
| 5 / 6 cutoff | 100–8,000 Hz on an enabled low-pass | Init bypass/bypass, Bass 980/bypass, Pluck 3,400/bypass, Pad 1,900/2,300 |
| 7 / 8 resonance | Q × 100, integer 50–120 | 70 for each tone |

Pan IDs 1 and 2 retain C1 behavior and the existing six-delta pan edit.
Readback reports the last accepted target. The serialized owner tries the
existing render lock, validates all six mappings, and retargets from the
applied coefficient. Rejected updates leave the accepted target unchanged.
A bypassed tone reads cutoff zero and rejects both filter controls. Retargeting
to the already pending endpoint leaves its convergence schedule intact.

A single native render-boundary hook advances up to six NOJU smoothing slots.
The default is 100 ms, rounded up to 18 blocks (104.5 ms at 44.1 kHz with
256 samples per block).
The build-local AMY staging adds the callback to the host/Windows block path
and native R11 background I2S path after due MIDI events, under the render lock.
R11 completes the update before waking the second render core. AMY has no
knowledge of NOJU parameters. The NOJU callback verifies oscillator ownership
and applies at most 36 writes to existing AMY oscillators per block. It neither
borrows queue nodes nor allocates. Cutoff interpolates in AMY's log-frequency
units, Q stays in range, and level eases through hard mute. Muting preserves
velocity and envelope coefficients. No filter type, note, or envelope event
is sent by a live edit.

Idle preset recall supersedes pending motion and restores the preset values.
Recall during held notes or sustain remains busy. Deactivation removes the
hook and clears all slots before releasing voices under the same lock.
Reactivation loads Init. A failed render-lock acquisition retains the current
owner and state under the existing lifecycle policy.

## Listening investigation and diagnostic failure

The original level demo hard-panned the two Init tones. The isolated centered
tone produced sample-identical left and right channels. The previous cutoff
demo used sixteen steps six milliseconds apart, followed by an audible hold
before each new target. The first 100–145 Hz leg changed on 16 of 30 blocks.
The render-boundary design removes that scheduled gap under continuous input.

The original `evaluate.exe` failed in the reference case `0 50 1`, with no
live edits. GDB reproduced the assertion and captured
`msvcrt!abort → msvcrt!_assert → main` at `evaluate.c:289`. The diagnostic
required `SYNTH_INAUDIBLE` after AMY had already retired the voice to
`SYNTH_OFF`. This was a harness assertion. The unchanged executable, debugger
state, stderr and verified manifest are in
`.idf/noju-001c2/retarget/fatal-exit-evidence`. The new measurements check
onset and release clocks, permit AMY's normal retirement, and assert terminal
`SYNTH_OFF` after rendering the release.

### Human listening decision

The operator accepted diagnostic example 3, with the cutoff sweep delayed
until 2.35 seconds after Note On, and preferred the 100 ms smoothing variant.
At a fixed 100 Hz cutoff, changing the diagnostic attack from 7 ms to 300 ms
lowered the first 20 ms RMS from 157 to 18 PCM counts. Delaying the sweep
removed the perceived harsh attack. The delayed render matched the fixed
cutoff reference through the first coefficient change, then rose gradually.
Reducing resonance lowered both onset and sustained level while the onset
shape persisted. The comparison did not isolate filter initialization at Note On.

All three follow-up renders held the final 4,800 Hz cutoff for two additional
seconds before Note Off. The original 85 ms release reached −20 dB relative
to the held note at 60 ms. The temporary 1 s and 2 s releases reached the
same level at 630 and 1,280 ms. Cutoff stayed constant in all three, and the
upper harmonics decayed with the fundamental. AMY retired the oscillator
near each release endpoint, after the signal had fallen about 37–43 dB
below the held note. The operator accepted the original 85 ms Bass release.
All preset parameters remain as authored, and 100 ms is the sole sound-control
default changed after listening. The delayed sweep was a listening score.
Local WAVs, waveform/spectrogram plots and traces are in
`.idf/noju-001c2/cutoff-diagnostic` and `.idf/noju-001c2/release-diagnostic`.

## Offline validation

The production path and two diagnostic builds ran the same three-second
controller workloads with six-note chords and sustain. For **each** duration
the 50 Hz single-control run accepted 150/150 requests. Both 100 Hz aggregate
runs (three or six controls) accepted 299/299. The shared queue peaked at
108 ordinary MIDI deltas in every workload, equal to the no-edits reference.
Both tones of all six voices matched the reference Note On timing, pitch,
velocity, pedal-held Note Off behavior and pedal-up release clocks. Every
final accepted target converged exactly and the harness observed no live
heap allocations.

| Configured duration | Measured maximum convergence | Largest cutoff step in stress runs | Six-control hook mean / observed max |
|---|---:|---:|---:|
| 20 ms | 4 blocks / 23.2 ms | 1.131 octaves | 0.62 / 157.3 µs |
| 50 ms | 9 blocks / 52.2 ms | 0.503 octaves | 0.88 / 9.1 µs |
| **100 ms (selected)** | **18 blocks / 104.5 ms** | **0.251 octaves** | **0.98 / 19.7 µs** |

These are Windows Debug wall-clock samples at 44.1 kHz and 256 samples per
block. The 20 ms peak was an isolated timing sample. The stress step
includes initial jumps from the preset cutoff. It does not establish an
audibility threshold.

The final Windows Debug build, without a duration override, kept every voice
below the target at block 17 and reached the exact target at block 18. It
passed all three controller workloads again (150/150, 299/299, and 299/299),
with zero parameter deltas and note/sustain traces matching the no-edit
reference. The six-control hook averaged 0.75 µs with a 4.5 µs observed
maximum in that run. Logs are in `.idf/noju-001c2/final-default`.

The focused AMY/NOJU suite also checked same-parameter retarget from an
intermediate coefficient, atomic rejection on render-lock contention,
acceptance under queue-lock contention and after filling 2,046 queue nodes,
muting and unmuting during a held note, idle and sustain-blocked recall during
a ramp, and deactivation/restart during active motion. The final six-voice
stress render peaked at 4,446 PCM counts. The R11 concurrent backend harness
checks that the callback follows delta execution, runs before either core
renders and remains under the render lock during the worker's render.

### Build and memory results

Windows Debug and Release and both native R11 firmware configurations
(default audio off and audio-enabled offline qualification) built successfully.
Windows MIDI, SDL lifecycle, and AMY/core and NOJU regressions passed.
Windows smoke passed five cases in the offline session. The operator passed
both remaining cases on the final Windows Release build,
`test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`.
The R11 host lifecycle suite passed in one
run. After the worker-lock assertion was strengthened, the block-order case
passed and the separate `main-restart-failure` scenario hit the existing
mock owner-state assertion (line 214 of `test_native_main.inc`). The same
executable passed that scenario in isolation. That scenario uses a synthetic
instrument with the pre-render hook unset. The cause remains unconfirmed.
The staged-input and linked-image checks confirmed
that all 128 excluded factory commands remain absent.

The six slots occupy 72 bytes and cached oscillator/voice indices occupy
24 bytes before alignment. The staging adds one function pointer to AMY's
configuration. Smoothing uses zero queue nodes, removing the earlier demand
of 96 nodes per in-progress parameter. The following linked artifact
comparisons against C1 include the C2 parameter API and render hook.

| Configuration | Artifact size | Change from C1 | Linked writable section change |
|---|---:|---:|---:|
| Windows Debug EXE | 11,030,975 B | +8,421 B | +128 B data/BSS |
| Windows Release EXE | 11,611,817 B | +9,273 B | +128 B data/BSS |
| R11 default BIN | 1,167,152 B | +432 B | +104 B DRAM BSS |
| R11 audio qualification BIN | 1,175,680 B | +416 B | +112 B DRAM BSS |

R11 hardware timing and audio headroom remain open. Measure the worst-case
block with all slots active, maximum polyphony and display/PSRAM load.
Production audio, MIDI activation, and all existing hardware gates remain
unchanged.

## Listening files

The ignored `.idf/noju-001c2/smoothing` directory holds the raw stereo PCM16
WAVs, local harness, traces and logs from the duration comparison. All WAVs use the real NOJU instrument
at 44.1 kHz without level normalization or external processing.

- `CenteredLevel-50ms.wav` isolates the centered Init tone through mute
  and recovery. Left and right samples match throughout.
- `ContinuousCutoff-20ms.wav`, `ContinuousCutoff-50ms.wav`, and
  `ContinuousCutoff-100ms.wav` sweep the same held Bass chord from 100 to
  4,800 Hz and back. Listen for stepping near the bottom and lag on reversals.
- `Resonance-50ms.wav` sweeps Q from 0.50 to 1.20 and back with cutoff
  fixed at 335 Hz. Listen for abrupt changes or clicks.

All files ended in digital silence. The highest sample peak across the five
WAVs was 871 PCM counts. Run the local comparison with
`python .idf/noju-001c2/smoothing/measure.py` after the Windows Debug build and
`python tools/test_amy_core.py`.

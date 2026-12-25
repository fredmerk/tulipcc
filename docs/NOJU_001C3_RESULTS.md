# NOJU-001C3 oscillator and envelope controls

Base revision `921f298a74429c3a0596ed82d630b376745c75e2`. C3 is accepted
for development after human listening and Windows Release playback.
NOJU retains six voices,
36 oscillator assignments, the existing AMY core, four preset payloads,
and gain structure. The preset table matches the C2 version byte for byte.

## Parameter contract

| Stable IDs (A / B) | Values and units | Application |
| --- | --- | --- |
| 9 / 10 detune | 0–100 cents, centered at 50 (−50 to +50 cents) | Live on sine with the existing 100 ms ramp. Idle-only on triangle/pulse. |
| 11 / 12 pulse width | 10–90 percent, default 50 | Live on pulse with the existing ramp. Other waveforms report the retained target and reject edits as inapplicable. |
| 13 / 14 pitch | 0–24 semitones, centered at 12 (−12 to +12 semitones) | Idle-only, applied immediately. |
| 15 / 16 waveform | 0 sine, 1 triangle, 2 pulse | Idle-only, applied immediately. |
| 17 / 18 attack | 1–5,000 ms | Idle-only. |
| 19 / 20 decay | 1–5,000 ms | Idle-only. |
| 21 / 22 sustain | 0–100 percent of the envelope scale | Idle-only. |
| 23 / 24 release | 1–5,000 ms | Idle-only. |

Pitch and detune sum in AMY's log-frequency domain relative to the selected
preset tone. Their centers preserve the exact prior tuning, including Pad's
439/442 Hz references and Pluck's 880 Hz second tone. The offset encoding
keeps the existing unsigned parameter readback API stable. Envelope and
waveform defaults are read from the preset. Idle edits are per-tone, so one
tone can retain the original envelope while the other is edited.

## AMY behavior and ownership

Sine uses one lookup table and advances its phase with the current pitch.
Triangle and pulse cache a frequency-dependent table for an ordinary voice
at note start. Live pitch changes on those waveforms could keep a table
chosen for another fundamental, so they remain idle-only. Waveform changes
can invalidate a cached table, and the waveform kinds are not crossfaded.
The available waveforms are the three already used by the presets. Pulse
width uses AMY's existing phase interpolation for the delayed pulse edge.

The control owner validates all six mappings and tries the existing render
lock. Idle edits also try the queue lock and require an empty event queue,
no held or sustained notes, and no audible release on either tone. They
affect the next Note On. An edit during a note or its tail returns busy
without changing the sounding envelope or parameter readback. A waveform
change also waits for an already accepted detune or pulse-width edit on the
same tone to finish. Envelope edits update only the validated, existing
attack/decay/sustain/release breakpoints in the gain envelope. No edit
rebuilds a patch, reallocates an envelope, or inserts note events.

The live controls retarget from the current coefficient and use the
existing pre-render synchronization. A discrete pitch edit on a silent
tone applies both tuning offsets immediately and clears its prior detune
ramp. Preset recall and stop retain the C2 cancellation and resource
ownership rules. Extreme note/transpose combinations still encounter
AMY's existing synthesis bandwidth limits. C3 adds no oscillator
anti-aliasing or amplitude correction.

## Offline validation

The focused host suite verified each control, both tone mappings, limits,
independent envelope storage, busy/inapplicable rejection, sustained
six-note edits, sustain release, preset recall and restart. During 48
detune/pulse-width edit pairs, the setter averaged 4.64 µs per pair on
Windows Debug, used no queue entries or AMY allocations, and preserved
all six onset clocks. The sustained polyphony stress peaked at 3,127 PCM
counts. A separate eight-active-control, six-voice render timing run
measured a 2.073 µs mean and 9.000 µs observed maximum over 400 blocks
on Windows Debug. These figures describe host execution only.

Windows Debug and Release, R11 default audio-off, and R11 audio-enabled
offline qualification built successfully. Windows MIDI regression passed.
Windows smoke passed five cases in the offline session. The operator passed
`test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`
on the C3 Windows Release build. The standalone NOJU object compiled without Modula
platform defines. Compiler dependencies and undefined symbols stayed
within the Modula module, staged AMY and standard C boundary.
The linked-image check confirmed that all 128 excluded factory commands
remain absent on both targets.

The new controls add four 12-byte ramp slots and 32 bytes of target
readback, for 80 bytes of module state before alignment. They do not add
voices or oscillator storage. Linked sizes are compared with the final
C2 build.

| Target | Artifact size | Change | Writable section change |
| --- | ---: | ---: | ---: |
| Windows Debug EXE | 11,036,314 B | +5,339 B | +96 B data/BSS |
| Windows Release EXE | 11,617,908 B | +6,091 B | +96 B data/BSS |
| R11 default BIN | 1,167,536 B | +384 B | +80 B DRAM BSS |
| R11 audio qualification BIN | 1,176,032 B | +352 B | +80 B DRAM BSS |

R11 worst-case audio timing remains open with six active voices, continuous
movement and concurrent display/PSRAM load. Existing intermittent R11 host
lifecycle failures remain tracked in [technical debt](TECHNICAL_DEBT.md#r11-host-lifecycle-startup-assertion).
Hardware activation and production audio gates remain in force.

## Listening

The operator accepted all four WAVs and requested preservation of the
existing sound and presets.

The ignored `.idf/noju-001c3/listening` directory contains the real
NOJU/AMY harness and raw 44.1 kHz stereo PCM WAVs. All four were rendered
without normalization or external effects and ended in digital silence.

- `Waveforms.wav` compares sine, triangle and pulse at the same pitch and gain.
- `Pitch-and-Detune.wav` starts with −12, 0 and +12 semitones, then demonstrates
  the beating of two held tones during a live sine detune. The rendered pitch
  measurements were 130.82, 261.63 and 523.25 Hz.
- `Pulse-Width.wav` steps a held pulse through 50, 25, 10, 75 and 50 percent.
- `ADSR.wav` has four reference/edited pairs in attack, decay, sustain and release
  order. Each change is applied between notes.

No render clipped. The largest sample peak across the clips was 928 PCM counts.
Rerun the local diagnostic with `python .idf/noju-001c3/listening/render.py`
after the Windows Debug build and focused AMY/core test.

# NOJU-001C4 parameter contract and validation

Base `f8117f7b426c7e2a02acbc0a789b28a262a3d07f`, confirmed against
`origin/main`. Task branch `modula/noju-001c4`. Modula version
`0.0.0-dev`, dirty at build time, with pre-existing untracked
`.vscode/settings.json`. Targets are native Windows x86-64 and TULIP4_R11
(ESP32-S3). Windows used GCC/gcov 15.2.0 and Python 3.11.9. R11 used the
workspace ESP-IDF 5.4.1. AMY remains pinned to
`a3bd14b6c6594ac01ee075e30e07c511bb89c471`.

C4 is accepted for development. The operator confirmed that both Windows
Release playback tests passed, `test_midi_with_native_lvgl` and
`test_mouse_controls_and_close_during_note`.

## Parameter contract

Every pair below is Tone A / Tone B. Preset IDs are **1 Init**, **2 Bass**,
**3 Pluck** and **4 Pad**. Init is loaded on activation. Preset ID 0
indicates inactive NOJU. Waveform values are **0 sine**, **1 triangle** and
**2 pulse**. Ranges are inclusive.

| Parameter | Stable IDs A / B | Set range and unit | Edit rule | Init A / B | Bass A / B | Pluck A / B | Pad A / B |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Pan | 1 / 2 | 0–100%, center 50 | Live, timed queue | 50 / 50 | 50 / 50 | 42 / 58 | 19 / 81 |
| Level | 3 / 4 | 0–40% of AMY gain coefficient | Live, ramped | 30 / 0 | 28 / 21 | 23 / 10 | 21 / 19 |
| Low-pass cutoff | 5 / 6 | 100–8,000 Hz | Live if filter is enabled, ramped | 0 / 0 | 980 / 0 | 3400 / 0 | 1900 / 2300 |
| Low-pass resonance | 7 / 8 | 50–120, Q × 100 | Live if filter is enabled, ramped | 70 / 70 | 70 / 70 | 70 / 70 | 70 / 70 |
| Detune | 9 / 10 | 0–100 encoded cents, subtract 50 | Live on sine, ramped. Idle on triangle or pulse. | 50 / 50 | 50 / 50 | 50 / 50 | 50 / 50 |
| Pulse width | 11 / 12 | 10–90% duty | Live on pulse, ramped | 50 / 50 | 50 / 50 | 50 / 50 | 50 / 50 |
| Pitch | 13 / 14 | 0–24 encoded semitones, subtract 12 | Idle | 12 / 12 | 12 / 12 | 12 / 12 | 12 / 12 |
| Waveform | 15 / 16 | 0–2, waveform enum | Idle, after that tone's detune and width ramps settle | 0 / 0 | 1 / 0 | 2 / 1 | 1 / 1 |
| Attack | 17 / 18 | 1–5,000 ms | Idle | 12 / 12 | 7 / 7 | 3 / 3 | 480 / 480 |
| Decay | 19 / 20 | 1–5,000 ms | Idle | 90 / 90 | 140 / 140 | 155 / 155 | 730 / 730 |
| Sustain | 21 / 22 | 0–100% of envelope scale | Idle | 78 / 78 | 66 / 66 | 0 / 0 | 73 / 73 |
| Release | 23 / 24 | 1–5,000 ms | Idle | 110 / 110 | 85 / 85 | 75 / 75 | 820 / 820 |

Pitch and detune add to each preset's oscillator reference (A / B in Hz)
of 440 / 440, 440 / 220, 440 / 880 and 439 / 442 respectively. A cutoff
readback of zero represents hard bypass and is outside the setter range.
Cutoff and resonance edits on that tone return `BYPASSED`; its retained
resonance remains readable. Pulse width remains readable on all waveforms
and its setter returns `INAPPLICABLE` outside pulse.

Idle requires an empty AMY event queue and silence after held notes,
sustain and release tails. Lock contention can return `BUSY` even when
silent. An idle pitch edit installs the current pitch and detune targets
immediately and cancels that tone's detune ramp. The other idle edits
affect subsequent notes. Live ramps retarget from the applied coefficient
over 100 ms rounded up to whole render blocks. One accepted pan write
enqueues six timed deltas atomically. Pan returns `QUEUE_FULL` if those
entries are unavailable.

The getter returns the last accepted target, including during smoothing.
Edited state compares all targets with the selected preset's defaults and
clears as soon as every target matches, even with a ramp in flight.
Successful recall, including recall of the current preset, restores all
defaults and cancels ramps. A busy recall or rejected edit leaves targets
and edited state intact. Deactivation removes readback, clears the
selected preset and cancels ramps. If recall fails after destructive patch
application begins, its rollback can also leave NOJU inactive, so a caller
should refresh status after a failure.

## Combined Windows workload

The checked-core harness links the native Windows Debug build. For the
combined case it recalls Pad while idle, sets Tone A to sine and Tone B
to pulse, then routes a six-note chord and sustain through the Windows
MIDI bridge. This makes both filters, sine detune and pulse width available
together. It queues both pan edits alongside Note Ons and then retargets
ten live controls in 48 batches, four render blocks apart, while all six
notes are sustained after key release.

The regression checks all 24 defaults and out-of-range pairs on all four
presets. It verifies edited state when reversing a cutoff edit mid-ramp,
target readback before the final ramp settles, and all ten converged
coefficients on all six voices. Note numbers, velocities, oscillator
mappings and onset clocks survive the edits. All twelve sounding tone
oscillators receive a Note Off when sustain is released, and the output
returns to digital silence. Recall is busy during sustain and release.
An idle recall during active ramps restores preset coefficients. Restart
and teardown during active ramps restore Init or clear readback and remove
the pre-render hook, respectively. The allocator and lock harness confirms
all tracked resources are released.

| Windows Debug measurement | Observed |
| --- | --- |
| Full render, 192 blocks per phase, 44.1 kHz and 256 samples per block (5.805 ms period) | 96.90 µs mean before edits. 101.00 µs mean and 185.70 µs observed maximum during repeated edits. |
| Control owner, ten writes per batch including lock overhead | 32.36 µs mean and 84.60 µs observed maximum over 48 batches. |
| AMY tracked heap | 90,284 B after core initialization, 117,876 B with the six-voice workload established, zero allocation attempts during the measured edit phase. |
| NOJU static mutable state | 196 B of C objects before linker padding, including 120 B of ramps, 48 B of targets and 28 B of preset and voice bookkeeping. |
| AMY timed event queue, capacity 2,048 deltas | 108 Note On deltas, peak 120 with both pans queued. Two pans add 12 deltas per batch and eight ramped edits add zero. The queue drains at the next render block in this workload. |

Render measurements are host wall-clock samples and include synthesis.
The filter and gain targets change during the measured workload, so the
difference between the means does not isolate smoothing cost. The combined
harness enters at the Windows MIDI bridge. The separate mock WinMM
baseline measured RX/TX high-water values of 1/1 under normal traffic,
with no drops. The synthetic burst reached 59/239 in the 256-message
rings, with 0 RX and 11 TX drops in that run.
The WinMM figures describe a separate queue exercise.

## LVGL readiness

The [NOJU design reference](design/NOJU_UI.md) assigns display and
interaction to native LVGL and mutations to the existing serialized
control owner. The NOJU APIs already provide target get/set by ID,
preset name and current preset, recall and edited state. The IDs and
encodings above are sufficient for a fixed NOJU control layout. The API
has no metadata enumeration, change notifications, coherent snapshot
across individually queried fields, or non-mutating idle/readiness query.

A future platform control adapter needs to read the complete parameter,
preset and edited status in one owner operation, then publish that
snapshot to LVGL. On Windows the owner uses the AMY control lock shared
with MIDI; on R11 the main task owns instrument control. Widget callbacks
can submit IDs and values to the owner and reconcile the display from
the result. A drag can coalesce pending values per ID to bound queue
work and preserve the final gesture value. Once the owner refreshes the
snapshot, visible values reflect accepted targets. Waveform and cutoff
readback are sufficient to disable pulse-only and bypassed controls.
The owner must still handle `BUSY`, `QUEUE_FULL` and failed recall,
including when notes or display activity race an edit. MIDI port/channel
status belongs to platform control and follows route availability.

Keep the metadata for presentation and ordinary widget invalidation at
the UI/control boundary. Existing NOJU source includes shared module,
NOJU and AMY headers and standard C. LVGL, operating-system MIDI routes,
and controller assignments stay outside the module and presets. No
production parameter or synthesis code changed in C4.

## Windows coverage

The latest successful accepted run had all seven Windows smoke cases
and all focused cases passing. Its saved report records lines **59.5%
(1237/2080)**, functions **70.0% (119/170)** and branches **46.9%
(844/1799)**. These figures are the baseline.

The old report scanned the whole object directory after clearing
`.gcda` files. A simulated incremental rename left `juno_module.o`
and `juno_module.gcno` beside the current NOJU objects. gcovr added 338
uncovered lines, 26 functions and 358 branches from the obsolete notes
and exited 128 when it could not read `juno_module.c` for the HTML report.
The script now derives the native report inputs and the unmeasured-unit
list from the current link response. It uses each active object's
`.gcda` when present and falls back to its `.gcno`, preserving the
existing treatment of linked code with zero hits.

The corrected run completed with the obsolete notes still present.
It excluded the obsolete unit and reproduced the baseline denominators
of 2,080 lines, 170 functions and 1,799 branches. The focused tests
passed and Windows smoke explicitly skipped the two device-playback cases.
The archived accepted report and C4 logs are under the ignored
`tulip/esp32s3/build/noju-001c4/` directory.

## Build and regression results

| Check | Result |
| --- | --- |
| Windows Debug and Release native builds | Passed with the documented `Build-Desktop.ps1` wrapper. |
| Windows checked AMY/NOJU, module lifecycle and canaries, and WinMM | Passed. The checked core includes the combined workload and preset, pan, tone/filter, oscillator/envelope and lock-contention regressions. |
| Windows Release smoke | Five cases passed in the offline session, including expected audio-start failure and shutdown. Both playback cases passed in the operator session after the offline session could not open playback device −1. |
| Standalone NOJU compile | Passed with `-Wall -Wextra -Werror` and no Modula platform defines. Dependency output and undefined symbols stayed within shared Modula, staged AMY and standard C. |
| R11 default firmware | Passed, 1,167,536 B. Audio and qualification OFF with background-only scanout. |
| R11 qualification firmware | Passed, 1,176,032 B. Audio and qualification enabled in the offline Direct PSRAM build with the LOCAL validation workload. |
| R11 Windows host harnesses | Audio lifecycle passed. MIDI ingress passed 12 scenarios and both wake tests. MIDI TX passed 11 scenarios. |

The R11 wrapper needed workspace cache write access after the sandbox
denied ccache temporary files. Both documented builds then completed
with the pinned SDK and configuration.

The reported Xtensa compiler incidents remain open tooling issues with
no established cause. The saved C4 logs separately show ccache temporary
file access errors and successful firmware builds on retry. Those results
do not establish a cause or resolution for the reported compiler incidents.

## Remaining R11 qualification

- Run the combined workload on TULIP4_R11 with six sustained voices,
  repeated edits and concurrent LCD, touch and PSRAM traffic. Measure
  per-block worst-case render time and deadline misses, I2S underruns and
  physical output continuity. Measure internal/DMA heap, PSRAM and stack
  low-water marks across recall, restart and teardown.
- Exercise the approved native input routes alongside parameter edits.
  Capture RX and AMY queue high-water and drops, verify Note On/Off and
  sustain release across recalls and restart, and include overload and
  disconnect handling. Confirm audible Init and recall of all four presets.
- Close the existing owner fault, cooperative stop and resource-retention
  gates, and verify touch-to-display response during the audio workload.
  Flashing and production activation require separate approval.
  [R11 hardware qualification and activation](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)

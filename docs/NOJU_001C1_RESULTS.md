# NOJU-001C1 · Live pan and parameter readback

Base revision 1ff3a93e8d005ad2cc40d7337e5b73a98fc26b26. The task uses the
existing static NOJU module and pinned AMY. C1 is accepted for development.
[Parameter API](../tulip/shared/modula/noju_parameters.h)

## Contract

| Stable ID | Value | Tone |
|---|---|---|
| `NOJU_PARAM_TONE_A_PAN = 1` | Integer 0–100% | A |
| `NOJU_PARAM_TONE_B_PAN = 2` | Integer 0–100% | B |

Zero is hard left, 50 is center and 100 is hard right. Getters expose the
last accepted target. The renderer applies the queued value at a render
boundary. Edited means either target differs from the current preset.
Successful recall restores both values and clears edited status. Restart
loads Init. Parameter access requires an active instrument.

The existing serialized control owner validates the value and all six
voice mappings and tries the render lock, then the AMY queue lock. Both
attempts have a zero timeout. With both locks held, the setter checks for
six free delta nodes, fills them with the same timestamp, and publishes
one linked batch. It inserts the batch behind earlier and same-time
events and before future events. Busy, insufficient capacity and
invalid mappings leave the queue and readback intact. Only the selected
tone's pan coefficient changes. The renderer's existing stereo gain ramp
handles the transition without resetting notes or envelopes.

There are no live-edit heap allocations. The setter consumes six existing
AMY queue nodes, and the renderer returns them when the batch is applied.
Queue insertion scans the preceding time-ordered entries, so backlog
increases lock hold time. There is no new ingress path, parameter type,
controller mapping, UI, thread or storage format.

Final review confirmed that the owner validates all six oscillator targets
under the render lock and only touches the free list and live queue under
the queue lock. It checks for six nodes before changing either list, fills
the batch with one timestamp, then splices the batch and updates the queue
count before releasing the lock. Readback changes only after that splice.
Insertion uses AMY's wrap-relative ordering and follows earlier and
same-time events. The renderer takes the same queue lock when consuming
events, so it cannot observe a partial batch. The existing tests cover
both lock-contention paths, ordering, and rejection with only two free
nodes left. Target execution-time measurements remain open.

## Validation

- The Windows Debug AMY/NOJU harness verified hard-left, center and
  hard-right output, independent tone movement, unchanged onsets and
  voice assignments through a six-note chord held with sustain, and
  restoration after recall and restart.
- The harness verified queue ordering, all six fields in one batch,
  deterministic render and queue lock contention, invalid value and
  mapping rejection, and exact overflow behavior. Saturation accepted
  341 edits, used 2,046 of 2,048 entries and rejected the next edit
  with two entries left. Queue readback and edited status remained
  unchanged on rejection. Heap allocation attempts stayed unchanged
  during enqueue and render consumption.
- Native Windows Debug and Release, default R11 and audio-enabled
  R11 qualification builds passed. The AMY core and preset regressions,
  Windows SDL lifecycle, WinMM, and R11 host owner lifecycle passed.
  Windows smoke passed five cases. The two device-backed playback cases
  were skipped because the development session had no usable audio
  endpoint. The operator subsequently passed both Release playback cases,
  `test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`.
  All 128 inherited factory commands remained absent from the
  built Windows executables, R11 ELFs and R11 app images.

## NOJU dependency boundary

`NOJU_VOICE_COUNT` in [the NOJU preset header](../tulip/shared/modula/noju_presets.h)
owns the six-voice budget. The instrument, the connector's existing startup
fallback and the host harness use that constant. The harness still checks
the fixed allocation of 36 oscillators. The instrument includes the NOJU
and Modula APIs, AMY, and standard C headers. The operator accepted the
dependency correction.

Standalone NOJU object compilation passed on MinGW and Xtensa GCC without
Modula platform defines. The probes used the prepared AMY headers and the
toolchain's required headers. R11 also used the ESP-IDF platform configuration.
The Windows GCC and R11 Ninja dependency records confirm that the connector
header is absent. AMY's public header still introduces Win32 headers on
Windows and ESP-IDF heap, UART and FreeRTOS headers on R11. AMY's MIDI and
transfer declarations also remain visible. These are accepted transitive
AMY dependencies. The undefined symbols resolve to AMY, including the
build-local hooks, or the C and compiler runtimes.

The module relies on the pinned AMY voice-to-oscillator mappings, render
and queue locks, delta free list and queue layout. The build-local idle
query and queue try-lock support that contract. Direct target driver,
graphics, storage and connector symbols were absent from the NOJU objects.

Windows Debug and Release, default and audio-enabled R11 builds, and
the real AMY/NOJU host suite passed after this correction. All four NOJU
object disassemblies and relocations matched their pre-correction versions.
Both offline listening WAVs were byte-identical. Windows smoke passed five
cases with two playback-device skips. The R11 host lifecycle suite passed
on retry after an initial startup assertion in its synthetic-instrument
runtime-fault case. Build and comparison evidence is under the ignored
`.idf/noju-001c1/connector-audit` directory.

## R11 host startup assertion follow-up

The original full-suite failure was the startup assertion at line 892
of the [host harness](../tools/test_esp32_amy/test_backend.c#L892), before
the runtime fault was injected. Its subsequent full-suite rerun passed.
The affected subtest passed 30 of 30 fresh-process isolated runs. A
separate 30-run check of the preceding owner-cycle test followed by the
affected subtest passed 29 times. Run 19 failed at the preceding test's
startup assertion, at line 870, before it reached the affected subtest.

The host harness registers a synthetic instrument and uses Windows
threads, sleeps and event waits to model the target deadlines. It links
neither NOJU nor AMY's queue implementation. The harness sources are
unchanged from main, and the only staged AMY source difference from
pre-C1 is `amy.c`, which this harness does not compile. This establishes
an intermittent failure in the existing host startup path. The original
assertion did not capture the startup error code, so it does not
identify which deadline or operation failed. The exact line-892 failure
did not reproduce in isolation. An additional diagnostic run of the two
cases together passed 14 times before its local 10-second process limit
expired without a startup error code. The cause remains open and target
timing remains unverified. The repeat logs are under the ignored
`.idf/noju-001c1/preintegration` directory.

## Timing and memory

In the Windows Debug offline harness, 200 edits with rendering between
submissions averaged 2.2 µs and peaked at 2.7 µs in the final run. The
saturation run peaked at 9.5 µs. An earlier host run observed a 106.3 µs
backlog maximum. These are wall-clock observations, including the owner
lock, and are not a worst-case bound.

Each batch temporarily uses 144 bytes of the existing Windows delta pool
or 120 bytes on R11. The two accepted pan values require two bytes of
state. No additional oscillators are allocated.

| Configuration | Artifact growth from B2 | Writable static growth |
|---|---:|---:|
| Windows Debug | EXE +5,712 B | +32 B |
| Windows Release | EXE +5,447 B | 0 B |
| R11 default | BIN +80 B, ELF +4,988 B | +8 B |
| R11 audio validation | BIN +96 B, ELF +4,988 B | 0 B |

Read-only data sections retained their previous sizes. The R11 objects
compile all three parameter API functions. The firmware links the
preset-initialized values and discards the unused API entry points because
there is no production caller yet. Hardware validation must measure
R11 enqueue and render-lock hold time with a caller in place, including
worst supported queue depth, LCD and PSRAM contention, six sustained
voices, fast edits, and I2S deadline margin. Keep the existing audio,
MIDI and hardware activation gates in force.

## Listening examples

The local, ignored `.idf/noju-001c1/listening` directory contains two
stereo 44.1 kHz, 16-bit WAVs and the reproducible offline driver. Both WAVs
use the real NOJU module and AMY renderer at the engine's original level.

- **LivePan-Init.wav** (4.74 s). One held note starts centered and moves
  left, center and right without retriggering.
- **IndependentPan-Bass.wav** (5.74 s). A held chord starts with tone A
  left and tone B right, then moves both left, swaps the tones, and moves
  both right. Listen for the lower tone moving separately from the upper
  tone and for a clean final release.

Both listening examples were accepted. Their regenerated WAVs after the
connector correction matched the originals byte for byte. In the final
250 ms of the held Init segments, left/right RMS in PCM counts was
416.7/0.0, 310.2/310.2 and 0.0/416.6 for left, center and right. For the
Bass chord, the both-left and both-right segments measured 455.3/0.0 and
0.0/456.0. Both files were digitally silent in the final 250 ms of release.

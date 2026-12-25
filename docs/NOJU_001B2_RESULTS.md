# NOJU-001B2 · Original preset bank

Development branch based on 423c95ac7abb505da07888d857899315be1abd5a.
AMY remains pinned to a3bd14b6c6594ac01ee075e30e07c511bb89c471.

## Bank and provenance

The Modula contributors independently authored the following names and sound
parameters for Modula and license them under
[MIT](https://spdx.org/licenses/MIT.html). The bank uses synthesized tones
without sample data or inherited factory tone settings.
[Source](https://github.com/fredmerk/tulipcc/blob/1ff3a93e8d005ad2cc40d7337e5b73a98fc26b26/tulip/shared/modula/juno_module.c) ·
[NOJU-001B1 provenance and release gates](NOJU_001B1_RESULTS.md)

| ID | Name | Sound |
|---|---|---|
| 1 | Init | Neutral sine with a short attack and moderate release. Startup and restart default. |
| 2 | Bass | Filtered triangle with a lower sine, centered and tightly released. |
| 3 | Pluck | Bright pulse with a quiet higher triangle and a fast attack that decays to silence. |
| 4 | Pad | Two slightly detuned, spread triangles with slow attack and release. |

## Ownership and recall

The static Juno module owns the catalog and last acknowledged preset ID.
The ID is independent of AMY's temporary in-memory patch slots. A validated
sound record is converted to AMY wire parameters, staged in a temporary
slot and replayed through AMY's existing delta mechanism. Future sound
records can use the same application path. There is no user-bank handling
or controller assignment in the catalog.

Startup uses the same patch application path as recall after reserving six
blocks of six oscillators. Each block has two possible sound sources and
four explicitly muted reserved oscillators. AMY's Note On fans out to the
whole block, so leaving the reserved oscillators at their initial state
would let them sound as default sines. Startup backs all 36 assignments
before readiness. On recall, existing oscillator mappings and backing
storage are reused. The preset code takes no ownership of a driver or
platform resource.

Recall is an owner-only operation. On Windows the caller uses the existing
AMY control lock. On R11 the caller is the serialized native audio control
owner. There is no new UI, MIDI or hardware recall entry point. R11 still
links the bank and startup path, while the unused recall entry point can be
removed by linker garbage collection until a native control caller uses it.

The existing 100 ms render-lock acquisition limit bounds contention.
The owner validates the ID, checks all six mappings, and requires an empty
AMY render-event queue, no held voices, pedal up and no oscillator in an
audible release. The empty-queue rule is deliberately conservative and also
defers recall behind work addressed to another instrument. Read-only
checks and scratch-slot failures leave the live patch intact. The runtime
queue capacity check uses AMY's existing free delta pool. Success is
published after every voice is remapped or verified, every patch delta has
settled and the oscillator storage is confirmed. If application fails after
mutation, the instrument is released and the owner can use its existing
deactivate and restart path. Partial registration failure releases orphaned
oscillator assignments before the loader returns.

Future selection must retain the owner and idle checks. This stage adds
no timed recall or sequencing policy. Existing hardware qualification,
production-audio, external MIDI and factory-bank exclusion gates remain
in force. Release-package verification remains open.

## Validation

- The Windows Debug AMY/Juno harness rendered all four sounds using the
  real module and compared output signatures. It reproduced the Init
  signature after Init–Pad–Init, retained the same six oscillator blocks
  across recalls, and returned to Init on module restart.
- Invalid IDs, held notes, a held Pluck after its sound decayed, sustain,
  a release tail and a delayed delta all rejected recall. The rejected
  pending event stayed queued. Scratch-slot exhaustion left Init playable.
  Injected instrument and oscillator allocation failures and insufficient
  oscillator capacity rolled back. The render-lock contention test
  preserved the active preset and exercised the bounded retry path.
- Windows Debug and Release, R11 default audio-off, and R11
  audio-enabled qualification builds passed. The WinMM, SDL lifecycle,
  R11 owner lifecycle, and R11 MIDI ingress and TX regressions passed.
  The R11 owner fault tests use a synthetic instrument. Windows smoke
  passed five cases and skipped the two playback-device cases because the
  development session had no usable endpoint. The operator subsequently
  passed both Windows Release playback cases,
  `test_midi_with_native_lvgl` and
  `test_mouse_controls_and_close_during_note`. Physical R11 qualification
  remains open.
- The factory-bank header comparison passed for all four configurations.
  The 128 excluded commands were absent from the linked Windows EXEs, R11
  ELFs and R11 app images. The MIDI Program Change and Bank Select
  restriction remains in force.

## Human acceptance and listening

NOJU-001B2 is accepted for development. The operator listened to Init,
Bass, Pluck and Pad and accepted all four as rendered. No preset tuning
was requested. Global gain staging remains a future evaluation item.

The native offline harness rendered the same sustained note, original
melody and three chords for each preset at MIDI velocity 88. Each clip
is 19.1623 seconds of stereo 44.1 kHz, 16-bit PCM at the engine's original
level, with no normalization or external processing. RMS includes silence.

| Preset | Peak dBFS | RMS dBFS | Clipped samples | DC offset L / R, PCM counts | Longest observed release |
|---|---:|---:|---:|---:|---:|
| Init | −27.76 | −41.66 | 0 | −0.56826 / −0.56826 | 109.23 ms |
| Bass | −27.50 | −42.68 | 0 | −0.80418 / −0.80418 | 81.20 ms |
| Pluck | −30.01 | −56.68 | 0 | −0.32202 / −0.25801 | Silent by note-off |
| Pad | −29.67 | −44.36 | 0 | −1.20821 / −1.20463 | 773.88 ms |

The final 500 ms of all three release windows in each clip was digitally
silent. The WAVs and exact measurements are kept in the ignored local
`.idf/noju-001b2/listening` directory. Final code review found no merge
blocker. It reused the existing build, binary-exclusion and regression
evidence.

## Timing and memory

On the Windows Debug offline harness, 100 recalls averaged 145.7 µs with
a maximum of 294.2 µs in the recorded run. The measurement includes the
owner lock, staging, reset, replay and validation. The harness observed
no AMY heap allocations in those recalls. This is a host measurement
without render-lock contention or a hardware playback device. R11
render-lock hold time and audio deadline margins remain unmeasured.

| Configuration | Artifact growth from B1 | Read-only data growth | Writable static growth |
|---|---:|---:|---:|
| Windows Debug | EXE +12,458 B | +480 B | 0 B |
| Windows Release | EXE +13,330 B | +416 B | +32 B |
| R11 default | BIN +1,696 B, ELF +11,240 B | +416 B | 0 B |
| R11 audio validation | BIN +1,680 B, ELF +11,236 B | +416 B | +8 B |

The oscillator assignment limit remains 36. At startup, explicitly muting
the reserved oscillators brings forward 24 backing allocations previously
made when notes first addressed those slots. From the compiled structure
sizes, AMY's 32-byte layout and default breakpoint storage, those blocks
account for about 17,664 bytes on Windows and 16,128 bytes on R11,
excluding allocator overhead. Recall reuses the backing storage. Pad,
Bass and Pluck use up to two sounding oscillators per voice, so their
render cost must be included in later hardware qualification.

Local build, scan and test evidence is under the ignored .idf/noju-001b2
directory.

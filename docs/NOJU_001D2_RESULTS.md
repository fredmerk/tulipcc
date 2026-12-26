# NOJU-001D2 live controls

Modula `0.0.0-dev`, Windows x86-64, GCC 15.2.0. The dirty local
`modula/noju-001d2` branch starts at accepted D1
`c9964ec5ffd209321bf314992e2a26cdf2358aa8`. Local and remote `main`
were verified at that revision after the D1 fast-forward.

## Control behavior

All 24 controls use the stable [NOJU parameter contract](NOJU_001C4_RESULTS.md).
LVGL coalesces input by parameter on a 16 ms timer and allows one
outstanding batch. The existing Windows audio-control thread wakes via
one event, processes the batch using the existing AMY control lock, and
publishes a single acknowledged snapshot. The mailbox lock only covers
copies. The audio renderer and MIDI worker take no new locks, and no
thread was added.

The view restores the acknowledged knob position during input, then
updates changed widgets from the owner snapshot. It updates each
envelope from its acknowledged ADSR values and skips the line redraw if
the plotted points did not move. Pitch and detune retain signed display
units. Bypassed cutoff reads **Bypass**. Busy idle-only edits and
inapplicable controls leave readback intact and show the reason in the
footer. Live render-lock contention or a full pan queue gets up to two
retries on the UI cadence, behind any newer input for that parameter.

The existing header field now recalls the four built-in presets. Selecting
a preset discards tone edits staged against the old sound. The visible
selection, edited status and all parameters come from owner readback.
Waveform writes precede dependent controls and pan runs last because it
enqueues AMY events. The master control and reset use the same handoff.
The D1 palette, geometry, widgets and RGB332 display path are retained.

## Windows validation

- Debug and Release native builds passed. Each passed five smoke cases
  with the two playback-dependent cases explicitly skipped. An initial sandbox run could not open the device. Both Release
  cases passed outside the sandbox on December 26, 2026 in 6.805 s
  (MIDI with native LVGL and mouse controls with close during a note).
  SHA-256 matched the Release object-directory executable.
- The [focused control test](../tools/test_noju_controls.py) passed in both
  configurations. It covered all IDs and encodings, acknowledged-only
  presentation, bypass and waveform rejection, idle-only rejection under
  sustain, a live edit retried after render-lock contention, preset
  recall and rejection, ADSR curve synchronization, and master/reset
  input. Use `python tools/test_noju_controls.py debug` or `release`
  from the root after building that configuration.
- The checked AMY/NOJU suite, WinMM queue and wake-priority regression,
  and all 15 display/shutdown scenarios passed. The NOJU instrument and
  AMY sources are unchanged. An acknowledged detune edit flushed 5,360
  pixels through the existing partial-render callback, under 1% of the
  viewport.

The focused test used an offline render worker paced near the native
5.805 ms block period, a separate control owner, and the real LVGL input
and readback path. It applied 64 ten-control batches to a six-note
sustain chord, including intermediate pointer positions and repeated
level requests. All final targets converged, and note onset and release
state remained intact until sustain was lifted.

| Host measurement | Debug | Release |
| --- | ---: | ---: |
| Gesture batch to all acknowledged values, mean / observed max | 36.72 / 52.46 ms | 34.58 / 52.06 ms |
| Whole probe process CPU during the workload, percent of one core | 3.3% | 2.1% |
| AMY render execution, mean / observed max | 113.49 / 414.90 µs | 75.31 / 384.00 µs |
| Blocks exceeding 5.805 ms of render execution | 0 / 376 | 0 / 353 |

These timings include the probe's GUI cadence and Windows scheduling.
They do not establish physical WASAPI or R11 deadlines.

| Size or memory | Accepted D1 | D2 | Increase |
| --- | ---: | ---: | ---: |
| Debug executable | 11,108,743 B | 11,137,274 B | 28,531 B |
| Release executable | 11,696,896 B | 11,724,417 B | 27,521 B |
| Debug linked data and BSS | 47,488 B | 48,528 B | 1,040 B |
| Release linked data and BSS | 43,184 B | 44,224 B | 1,040 B |
| Live LVGL heap after first acknowledged frame, both builds | 44,274 B | 46,610 B | 2,336 B |
| Peak LVGL heap through first acknowledged frame, both builds | 45,598 B | 47,934 B | 2,336 B |

Tracked LVGL allocations returned to zero on teardown. The capture and
logs are in `tulip/windows/build-standard/native/noju-001d2/`.

## Final review and acceptance

The operator confirmed physical MIDI keyboard playback, fluid and
responsive graphical controls, and musical and ergonomic acceptance.
No sound or visual tuning was requested. Review covered owner ordering,
mailbox lifetime, shutdown priority, acknowledgement and retry handling.

An intermediate Debug probe aborted with exit 3 at the all-OK batch
assertion (then line 300). A separate exit 3 had no retained assertion
text and cannot be attributed precisely. In a diagnostic copy, changing
the loop start to pan reproduced the failure mechanism. Pan queued
deltas before idle checks, returning BUSY for IDs 9-10, 13-14 and
17-24 with pulse waves. The accepted owner already handles waveform
first and pan last. The final unmodified probe passed 20 fresh processes
per configuration, alternating Debug and Release. No assertion was
disabled. There is no outstanding reproducible D2 merge blocker.

R11 physical
timing, memory and input checks, production activation, and all existing
[hardware qualification gates](NOJU_001C4_RESULTS.md#remaining-r11-qualification)
remain open.

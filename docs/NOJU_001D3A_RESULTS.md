# NOJU-001D3A preset selection and UI state feedback

Accepted for development after human validation. Physical MIDI keyboard
playback passed. The operator accepted preset selection and overall ergonomics
and observed occasional minor audio crackles of undetermined origin.
[Windows NOJU audio crackles](TECHNICAL_DEBT.md#windows-noju-audio-crackles)

## Preset state

The selector uses the existing Windows control owner to recall Init, Bass,
Pluck and Pad. The active preset, edited indicator, all 24 parameters and
both ADSR curves follow owner readback. An idle-only recall rejected during
held notes or sustain leaves the prior acknowledged state visible and
explains the rejection. The edited indicator remains visible alongside
the rejection message.

### Bypassed filter limitation

A tone with cutoff readback of zero shows **Bypass** and disables its cutoff
and resonance controls, even while the instrument is idle. The parameter API
also returns `NOJU_PARAM_BYPASSED` for edits to either control. In D3A, those
controls become available when an idle recall loads a preset with the filter
enabled for that tone.

## Windows validation

Modula `0.0.0-dev`, Windows x86-64, GCC 15.2.0, dirty task branch based on
`7e6491014f67865cb063ccf377c4a222e83e8ab1`.

- Debug and Release builds passed all seven Windows smoke cases, including
  both playback cases. The checked AMY/NOJU suite, WinMM regression and all
  15 display and shutdown cases passed.
- The focused preset and control test passed in both configurations. Real
  LVGL pointer input recalled all four presets and reselected an edited
  preset. The test verified all 24 controls against owner readback, both
  ADSR curves, unavailable controls and rejection under held notes and
  sustain.
- The largest measured recall acknowledgement flushed 469,306 of 614,400
  viewport pixels through the partial redraw path. Across 738 blocks in
  the Debug and Release offline render workloads, zero exceeded the
  5.805 ms block period.

Development acceptance leaves the existing Windows release and R11
qualification gates in place.

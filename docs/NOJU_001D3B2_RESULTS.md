# NOJU-001D3B2 MIDI channel selection

Windows x86-64, Modula `0.0.0-dev`, GCC 15.2.0, dirty task branch based on
`c87371b9ced5400b8601574037c728c4d6f96a83`. The operator accepted
NOJU-001D3B2.

## Routing and acknowledgement

The existing **Ch** field offers channels 1–16 and Omni. Channel 1 is the
startup default. The field shows the selection acknowledged by the control
owner. Rapid selections submit the latest value through the existing
audio-control wake. The Modula MIDI bridge filters or merges input and sends
the accepted messages to the existing built-in instrument. The WinMM
session and the NOJU module keep their current ownership. Program and bank
changes retain their existing restrictions, and system messages retain
their existing dispatch.

Before the control owner acknowledges a changed selection, it uses the
existing live MIDI release path to lift sustain and release the instrument's
held notes. The PCM regression exposed that a literal note-zero event
cleared AMY's voice allocation without releasing the active oscillators.
The Windows bridge now sends a velocity-only release event so the voices
follow the patch envelope. MIDI loss recovery also clears the source
tracking. Later Note Off messages for keys from the prior routing state
are ignored unless the new state has admitted a matching Note On. Both
Note Off encodings are handled.

Omni preserves ownership by source channel for each pitch. Overlapping
same-pitch keys on different channels share a pitch voice, which stays held
until its last source releases it. Channel-local All Notes Off releases
that source's keys. The instrument uses a shared sustain pedal state, which
stays down while any source holds its pedal. These rules fit the existing
six-voice budget. Channel changes make no WinMM port calls.

## Validation

- The focused Debug and Release tests verified the channel 1 default,
  isolation for all channels 1–16, pointer selection of channel 2 and Omni,
  acknowledged dropdown readback, both Note Off encodings, same-pitch Omni
  overlap, independent Omni pedal sources and channel-local All Notes Off.
- The tests changed channels during held notes and sustain and sent a burst
  of selections during paced rendering. They verified the latest selection,
  silence after the release tail, late Note Off isolation and teardown with
  a held note and pedal. The two channel-change probes each rendered 16
  timed blocks. Their maximum render executions were 37.8 µs in Debug and
  27.9 µs in Release, with zero over the 5.805 ms block period. These
  measurements describe offline rendering on the tested Windows host.
- Windows Debug and Release built with the documented wrapper and passed
  all seven smoke cases in each profile. The checked AMY/NOJU suite, WinMM
  regressions and all 15 display and shutdown scenarios passed.

Final review reran the focused tests in both configurations. A fresh start
displayed channel 1, played a channel 1 note and ignored the same note on
channel 2 before any channel selection. Existing physical audio and MIDI
qualification gates remain in place, including R11 activation.

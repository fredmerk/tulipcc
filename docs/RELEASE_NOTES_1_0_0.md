# Modula 1.0.0 | draft release notes

Private preparation only. Both packages identify as **0.0.0-dev** with the exact build revision in manifest.json. No stable version or public download has been issued.

- Play NOJU with the accepted FAST24 (09 B) sound, live Noise from 0 to
  5%, sustain, live controls, preset search, Program Change and PANIC.
- The MIDI menu remembers the selected input and channel. R11 Writes can
  wait for a remembered USB controller and resume after reconnection.
- Back up your data before upgrading. Saving upgrades a preset to v3.
  Keep a compatible older copy for rollback.
- Since internal RC2 (e74cfc10dcc7), Windows bounds the backlog during
  stalled playback and requests a visible error before exit. Free the
  output and restart manually. Avoid sharing the interface with Live.
  The original physical trigger remains unknown.
- The previews exclude unused inherited Juno and DX7 factory commands,
  drum kits and Gamma ROM samples. NOJU retains its original sounds. The R11 preview requires a prepared
  device. Installation and recovery remain under review.

Scope is limited to the configurations in the [musician guide](INSTALL.md).
Two-input switching, MIDI output, general duplex support, uninterrupted
audio during device loss and absolute latency guarantees are excluded.
No repeat of the RC2 timed sessions on these preview files is claimed.

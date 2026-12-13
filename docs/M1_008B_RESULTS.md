# M1-008B Single native instrument module

The native Windows registry contains the existing Juno-6 as its first entry.
It uses AMY preset 0, six voices and MIDI channel 1. The linked drum kit and
UI sine voice remain part of engine startup.

The Windows audio-control thread starts AMY, loads registry entry 0, activates
it, then publishes readiness to the UI and begins consuming MIDI. At shutdown,
the SDL thread finishes delivering frames and pointer events before signaling the
audio thread. The audio thread stops MIDI consumption, deactivates and unloads
the module while AMY is live, and then stops AMY. The main thread joins it before
closing the WinMM session and destroying LVGL and SDL resources. A module
lifecycle error produces a failed process exit and still tears down those
runtime resources.

The immutable descriptor and the instance have separate storage. The module
stores its AMY channel in one byte of slot state. Its callbacks install and
release the channel assignment, and AMY owns the voices and their audio state.
The callbacks use the AMY render lock during the startup and shutdown changes
to the voice table. The existing 1 KiB capacity, 16-byte slot alignment and
canary checks from M1-008A are sufficient. Standard Windows and the firmware
still call the same Juno preset setup from their existing startup path.

## Build identity

The task branch `modula/m1-008b-single-instrument` started at accepted M1-008A
commit `f1c7b341fd1dae5107661a034d1edae641429cf7`. The native Debug executable
reports `windows-x86_64`, VERSION `0.0.0-dev`, that revision and `dirty=true`
with the task changes and pre-existing local edits. The standard Debug build
reports the same identity.

| Windows Debug artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Native | 17,320,985 | `19bf770899fd4d029ff241c4249d18cf510ca595ac93ba08bc5457ab4906408d` |
| Standard | 27,527,755 | `927131e3654e96d5a944ea146729935af2053d4b3fd040a815b00d675c83cc98` |

ESP-IDF 5.4.1 built `TULIP4_R11` for ESP32-S3 and reported
`tulip-windows-baseline-17-gf1c7b341-dirty`. The 3,167,744-byte application image
leaves 567,808 bytes (15%) free and has SHA-256
`f261bd69103caa7a0d02658a39bf97e84568a949068f90f22ff6a3c43b8aaab7`.

## Automated validation

- The documented wrappers built native and standard Windows Debug and ESP32-S3
  `TULIP4_R11`. The three M1-008A module-foundation test runs passed.
- The Windows Debug smoke suite passed all 16 tests. It verified preset 0 and
  six voices on channel 1 before the scripted note sequence, then zero voices
  after unload. It also closed the native window with a note held and verified
  the same cleanup, before the scheduled Note Off.
- WASAPI loopback on Discrete 4 Playback 7/8 verified Juno playback,
  mute and restore. Median 10 ms peaks as a fraction of full scale were 0.05803
  before mute, 0 during mute, 0.02376 after restoring volume and 0.03077 during
  the second note.
- `git diff --check` passed.

Logs are under `.idf/m1-008b/`. Firmware validation was build-only. The full
regression matrix is deferred to M1-008D.

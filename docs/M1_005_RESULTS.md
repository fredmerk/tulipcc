# M1-005 — Native audio and MIDI

The task branch started from accepted M1-004 commit
`4b9e06b75f1fdba0e1687c766ba42c709bb2e2d4`. VERSION remains `0.0.0-dev`.
The AMY and MicroPython commits, firmware dependency lock, and licensing
records retain the M1-004 values.

## Native path

Windows and Tulip ESP32-S3 create the existing six-voice Juno preset on
channel 1, the TR-808 kit on channel 10, and the internal sine synth in C.
The Python boot creates wrappers for these instruments. AMY dispatches
the active channel's MIDI events once. The Tulip bridge still supports
AMY's mappings on channels without active instruments and mirrors
received messages to Python.

On Windows, the M1-004 audio-control thread consumes the existing WinMM
input queue after AMY startup. The driver thread keeps ownership of the
ports and queues. The audio-control thread and VM serialize mutable
AMY control operations. The WASAPI render callback does not take the
new control lock or drain the input queue. Python MIDI observers receive
copies through the existing Tulip queue, with a coalesced MicroPython
scheduler notification. The notification runs in the VM.

After WinMM input overflow, the native consumer discards the queued
history and releases sustain and held notes on active MIDI instruments
before processing fresh input. Shutdown joins the audio-control thread
before closing WinMM and releasing VM resources, as in M1-004.
On ESP32-S3 the AMY UART task and the existing USB host task provide
native input. USB starts after instrument setup. AMY starts its UART
task during engine initialization.

## Native Windows test mode

Use `--midi-list` to find the WinMM port index and `-l` to find the
audio endpoints. The pinned Windows engine can enumerate devices in a
different backend order when opening a stream. This example uses MIDI
input, playback, and capture index 0.

```powershell
tulip.exe --native-midi --midi-in 0 -d 0 -C 0
tulip.exe --native-midi-test -d 0 -C 0
```

The native mode runs audio, MIDI, and SDL without creating the VM.
Close the SDL window or press Ctrl-C in an attached console to stop.
The automated mode plays a Note On and Note Off, plays a second note,
then invokes the same release operation used after input loss.

## Validation

The documented Windows and ESP-IDF build scripts passed against the
M1-004 base SHA above with the M1-005 worktree changes and the existing
MicroPython edits. Windows reports `windows-x86_64` and `dirty=true`.
ESP-IDF 5.4.1 reports `tulip-windows-baseline-13-g4b9e06b7-dirty` for
`TULIP4_R11`. The firmware leaves 567,824 bytes free in the app partition.

| Artifact | Size in bytes | SHA-256 |
| --- | ---: | --- |
| Windows Debug EXE | 27,526,765 | `edb8278d9e42d62c03634e843e26de5f8d86fc0576d6618fe504b3448f66a0bd` |
| Windows Release EXE | 26,506,124 | `d28fcb556f30ad19ddcf5daafea8c8612bbc6e85473ef05befc188176aba3580` |
| ESP32-S3 application image | 3,167,728 | `1a9818712c02cdabe873578edb0257f2c1917a84d35c07b9ee949172f37f71da` |

The standalone WinMM queue regression passed with a dropped Note Off,
discard of the unsafe backlog, and delivery of a subsequent message.
The native PCM test invokes the same recovery operation directly. The
test measures loopback on Discrete 4 Playback 7/8 with DirectSound
playback index 2 and WASAPI loopback index 1. WinMM output smoke tests
verify the KeyStep driver accepted messages. Physical MIDI input
delivery and per-block audio deadlines are unmeasured.

| Measurement | Debug | Release |
| --- | ---: | ---: |
| Simulator smoke tests, including native mode and Python MIDI observers | 11/11 | 11/11 |
| AMY clock advance over 15,000 ms of VM time | 14,976 ms | 14,976 ms |
| Clock intervals without progress, sampled every 250 ms | 0 | 0 |
| First held note, median 10 ms peak as a fraction of full scale | 0.05437 | 0.05437 |
| Median peak after Note Off | 0 | 0 |
| Second held note before recovery, median peak | 0.05296 | 0.05296 |
| Median peak after recovery | 0 | 0 |
| Native window close during a held note | 1.109 s | 1.094 s |

The native playback and window-close runs did not create a VM. Closing
the window interrupted the held-note test before its scheduled Note Off
and exited with status zero. The existing audio-clock test used both
KeyStep ports. Raw logs and loopback samples are in `.idf/m1-005/`.

## Remaining VM dependencies

Frozen boot, the REPL, VFS, LVGL allocation, launcher and instrument apps,
Python observers and arpeggiator policy still depend on MicroPython.
ESP32-S3 AMY file hooks still use the VM. The firmware still starts the
VM after native services. ESP32-S3 playback, USB/UART timing, and reset
behavior require hardware validation. The native overflow recovery
covers the Windows input queue. Recovery of Python arpeggiator state and
external MIDI output remains pending.

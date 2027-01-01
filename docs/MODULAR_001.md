# MODULAR-001 evidence for review

## Physical R11 test

The existing clean Writes -ModuleProbe image came from Modula 1.0.0
development commit e452a9491ea520bbc5718faad2a2677fcfbc72c5.
It was reused at 835296 bytes, SHA-256
14e067e6730baca2407710a255f62daeda338621a1b21de539ff6461ca78e97c.
The owner explicitly authorized the hardware operations and waived backup.
The normal review accepted that authorization. Two read-only ROM
synchronizations timed out and resumed without retrying a write.

The ESP32-S3 rev 0.2 board had 32 MiB flash and 16 MiB PSRAM.
Preflight checked board identity, protection state, loader, partition
table, both applications and selection records. OTA0 held private
1.0.0 (42f313f179d9, VALID sequence 3). OTA1 contained the aborted #55
candidate (025d0a6bf5db, ABORTED sequence 4).

One USB application programming at 115200 baud wrote 204 sectors to OTA1
from 0x3a0000 up to 0x46c000 exclusive, including padding. Complete
readback and checks outside the write range preceded NEW selection.
No erase-all, loader, table, fuse, calibration or security changes.
The system's normal Writes acceptance ran after the probe. Subsequent
readback confirmed both images and the selection records including CRC.
OTA1 was VALID sequence 4 and OTA0 remained VALID sequence 3.
A normal reboot without a probe command reached platform, storage,
display, touch and audio startup. The board was left on ModuleProbe.

The [serial helper](../tools/module_probe.py) transferred these exact
pinned images once. Each ran twice from LittleFS after digest checks.
All sizes are bytes except the number of address fixups.

| Module | MX01 | Code | Initialized | BSS | Fixups | Observed |
|---|---:|---:|---:|---:|---:|---|
| NO-TP | 792 | 672 | 48 | 12 | 12 | AMY voice, note and PCM |
| NO-TX | 832 | 712 | 48 | 12 | 12 | Transposed key 67, PCM |
| NOJU | 6676 | 4376 | 1696 | 152 | 145 | Parameter 3 set to 19 and read back, PCM |

MX PASS covers native execution, constants and mutable data, relocation,
ABI and truncation rejection, stop, unload and repeat. The two passes
used synthetic notes. The test did not measure analog output, tactile
response, switching latency or an endurance workload. The local serial
log SHA-256 is a3a7b642f313ccd0aee1ac66b28e59e8e93be2c13154e20053640eae5a66f1fe.

| Sample | Internal free | Executable free | Largest executable | PSRAM free |
|---|---:|---:|---:|---:|
| Before | 323048 | 291016 | 258048 | 15922816 |
| NO-TP loaded | 321952 | 289920 | 258048 | 15823464 |
| NO-TX loaded | 321920 | 289888 | 258048 | 15823464 |
| NOJU loaded | 316388 | 284356 | 253952 | 15823464 |
| After each core release | 322952 | 290920 | 258048 | 15915740 |
| After buffer release | 322952 | 290920 | 258048 | 15922528 |

Internal and executable capabilities overlap. The final differences
were 96 bytes in each view and 288 bytes of PSRAM. All six core releases
returned identical heap readings. Lowest sampled PSRAM was 15797268
bytes and the main task stack low-water mark was 10200 bytes.
These are probe measurements only.

## Modular product qualification

The [SDK and product workflow](../instruments/README.md) describes the
separate Modular profiles. Their catalog, product packages, extended
host table, UI, storage and transition paths were developed after the
probe programming. Product validation requires separate evidence.

The focused Windows harness uses the product objects, a test main and
real DLLs. It covers sound generation, program and graphical selection,
bank isolation, Save versus Save MIDI, restart, CC2, cancellation and
maintenance exit, removal, duplicate ID refusal, altered data, wrong
target, sound archive exchange and a new template ID built after the
host. Serial replay tests the client protocol without a board.

The first product prototype used generic controls only. The next candidate
includes the original NOJU surface in the package, master volume, named
saves and a generic offline MIDI learner. See the [issue report](https://github.com/fredmerk/tulipcc/issues/26)
for the exact candidate and target-specific qualification results. The package trust boundary assumes a trusted
build and protected storage. Wi-Fi remains deferred under #55.

The first product qualification installed Writes Modular f5a9c052b9c8
on OTA1. The stable image on OTA0 and both VALID records were checked
after Hold STOP. Both installed packages matched the trusted builds.
Two round trips between NOJU and NO-TP returned the same internal and
executable memory readings per instrument. The board restarted on NOJU.

The player learned CC20 through CC25 on USB. The stored NOJU record
contained these assignments and the previously saved TRS channel 1
route. Returning immediately to TRS made the newly learned controller
unavailable. The follow-up host change keeps the Learn input and channel
for the immediate return to the same instrument. It preserves the stored
route unless Save MIDI is used. The regression test uses two simulated
input identities and different channels, applies a fresh CC after exit,
and verifies the saved route on reselection and restart.

## Final menu changes

The second RECORD press now ends capture only. Learn keeps a draft
across pages until SAVE writes only assignments or CANCEL discards
pending edits. The separate MIDI dialog in PLAY uses SAVE for the
complete session. See the [musician workflow](../instruments/README.md).
The R11 product framebuffer starts black. An opaque LVGL cover hides
common controls until the first complete view and during teardown.
No timed startup delay is used. The [issue report](https://github.com/fredmerk/tulipcc/issues/26)
records the installed revision, observed behavior and remaining limits.

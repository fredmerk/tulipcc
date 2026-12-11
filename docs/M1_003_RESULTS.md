# M1-003 — Embedded ULab removal

The task branch started from merged M1-002 commit
`8259ba492f773eb351035e7b136d0f7a3a1010b1`.
VERSION remains `0.0.0-dev`. AMY, MicroPython, and all other Git dependency
pins match M1-002. AMY's host asset generator and additive piano module
both imported successfully with the workspace's NumPy 2.4.6.

The shared desktop rules, Tulip and AMYboard ESP32-S3 rules, both browser
targets and the AMY REPL no longer compile or register ULab. The optional
additive AMY piano demo imported ULab when running on-device. The nine
firmware manifests now use a shared package list that excludes the demo
and its data. Regular AMY patches and the full host AMY package remain
available. All nine manifests were evaluated with MicroPython's manifest
loader, and their selected Python sources contained no ULab imports.

AMYboard's boot-button self-test reads signed PCM from
`amy.get_input_buffer()` and calculates the mean of per-block RMS values
with MicroPython's standard `math` and `struct` modules. It skips unavailable
blocks. With no samples, the quiescent audio check fails its existing
threshold. MIDI and CV tests, optional loopback mode and audible reporting
retain their existing behavior. A host test with simulated hardware
passed coverage of the boot button, 16-bit signed extremes, missing
audio buffers, and the audio, MIDI and CV checks with loopbacks.
MicroPython's Xtensa cross-compiler also compiled the self-test module.

The original MIT license blob and a per-file copyright inventory are
archived. The inventory consistency check passed with 256 assets, 84
recursive Git dependency entries and two direct Git links. ULab was
vendored source. Its removal leaves those Git and asset counts unchanged.
[Original ULab license](../LICENSES/ULab-LICENSE.txt)
[ULab copyright inventory](audit/archive/M1_003_ULAB_NOTICES.md)

## Footprint

The deleted vendor tree contained 228 tracked files totaling 1,851,545
bytes, including 33 C compilation units. Counts and byte totals use the
M1-002 Git tree before archiving the license records.
The AMY demo and its data account for another 100,267 bytes of Python
source excluded from each frozen build. They remain in the pinned checkout.

| Artifact | M1-002 bytes | M1-003 bytes | Change |
| --- | ---: | ---: | ---: |
| Windows Debug EXE | 34,853,397 | 27,491,658 | −7,361,739 |
| Windows Release EXE | 29,842,877 | 26,470,194 | −3,372,683 |
| ESP32-S3 application image | 3,345,728 | 3,167,072 | −178,656 |

## Validation

Reusing pre-M1-003 build outputs can leave a stale ULab registration in
MicroPython's generated module table. The Windows and ESP32-S3 incremental
builds reproduced an undefined reference to `ulab_user_cmodule`. Keep runtime
data outside generated object trees and rebuild from a fresh output
directory when upgrading. [Windows build instructions](WINDOWS.md)

The standalone WinMM regression passed channel messages, queue copying,
wraparound, receive and send overflow, and shutdown under incoming MIDI.

The tested source revision was `842dfb5197d8f14f0972469f4f0e08d9b831990b`.
The Windows build identity reported `windows-x86_64`, VERSION
`0.0.0-dev`, and `dirty=true` for the working checkout.
Raw local logs are under `.idf/m1-003/`.
Both Windows preprocessor and linker input lists, generated module tables
and executable symbol tables were checked for ULab. The M1-002 Release
link listed 33 ULab objects. Neither M1-003 link lists any.

Windows passed all eight simulator tests in 31.766 s for Debug and
24.897 s for Release. These tests cover Juno-6, Voices and Drums startup,
ULab import failure, and KeyStep WinMM output. Each configuration sent
six MIDI messages with zero drops and driver errors. With both KeyStep
ports open, each ten-second Discrete 4 test collected 40 samples and
advanced AMY time by 10,002 ms over 10,000 ms of VM time, with zero
stalled intervals.

Windows executable SHA-256 values

- Debug `449bcd25cce94f59c5b25e7247a921fdbd59b6b79db2097cb8ed44caadc39925`
- Release `ee756119866b0d8f6d48366c5fac49b055b6ef548e8edda53cbead75aa1e64a4`

A separate Debug Juno-6 test injected a local MIDI note and measured a
median 10 ms peak of 0.00509 full scale on Discrete 4 playback 1/2 while
the note was held. The median returned to zero after release, matching
the pre-note baseline.

ESP-IDF 5.4.1 built `TULIP4_R11` with 568,480 bytes (15%) free in the
3,735,552-byte app partition. The application image SHA-256 was
`86e1f599da6f801929100686953385f8b0487191cb6e5e5d1de21c3404c9286e`.
Its compile database dropped from 1,563 to 1,530 entries. The 33 ULab
compilation units are absent, and the ELF has no ULab or ndarray symbols.
The generated module table and frozen sources omit ULab and the
additive piano demo.

The application was built and checked without flashing. AMYboard hardware
boot and loopbacks, a new physical KeyStep input performance, and
full builds of the other target configurations remain outside this
validation. The nine frozen manifests were checked directly.

# M1-002 — Minimal bundled musical environment

The task branch started at merged M1-001 commit
`4f46d082961f2a37c25b5acd8ca9d0fd0f507a39`. VERSION remains
`0.0.0-dev`. The dependency inventory and both direct Git pins are unchanged.

| Role | Retained functionality |
| --- | --- |
| Playable musical apps | Juno-6 for synthesizer and MIDI regression, Voices for instrument selection, and Drums for rhythm playback and editing. |
| Launcher and system tools | Close, Editor, on-screen Keyboard, and Wi-Fi. The hardware launcher also offers Reset. |
| System services | AMY audio, native MIDI, LVGL display, keyboard and touch, filesystem mounting and user storage, boot and board drivers, and networking. The touchscreen calibration script and the CI screenshot fixture remain in the system filesystem. |
| Platform packaging | ESP and browser builds generate editable copies of the three retained musical apps. Both exclude stale generated copies of the retired World app. The browser example menu retains Drums and MIDI piano. |

Removed the Bunny Bounce and Planet Boing games, Wordpad, the World browser
app, the screensaver and unrelated programming and visual demos. The
separate AMYboard editor's musical library and shared assets remain because
that target still uses them. Existing installations may contain old files
in their local system or user directories. The launcher omits the retired
apps and existing installation files remain on disk.

The license check passed with 256 active assets, 84 recursive dependency
entries and two direct Git links. The 183 removed inventory entries retain
their original blob identifiers, provenance and review status.
[Archived asset inventory](audit/archive/M1_002_REMOVED_ASSETS.csv)
[Third-party notices](../THIRD_PARTY_NOTICES.md)

## ULab inventory for M1-003

Outside the vendored ULab tree, direct Python imports remain in the Windows
smoke suite's NumPy check and the boot-triggered AMYboard self-test. Juno-6,
Voices and Drums have no direct ULab imports. Native builds still enable
`MODULE_ULAB_ENABLED` in the shared desktop make rules, the ESP32-S3 and
AMYboard CMake rules, both browser Makefiles and the AMY REPL Makefile.
MicroPython and ULab remain in place.

## Footprint

Sizes use tracked Git blob lengths for source and assets. The system
filesystem row measures its uncompressed tracked input. The asset inventory
also counts artwork outside the system filesystem, and the rows overlap.

| Artifact | M1-001 bytes | M1-002 bytes | Change |
| --- | ---: | ---: | ---: |
| Tulip Python under `tulip/`, excluding vendored ULab | 1,597,446 | 1,553,312 | −44,134 |
| Browser example catalogue | 41,187 | 384 | −40,803 |
| Tracked system filesystem payload | 1,553,829 | 1,705 | −1,552,124 |
| Tracked assets in the license inventory | 145,544,379 | 144,032,029 | −1,512,350 |
| Windows Debug EXE | 34,863,496 | 34,853,397 | −10,099 |
| Windows Release EXE | 29,852,976 | 29,842,877 | −10,099 |
| ESP32-S3 application image | 3,348,400 | 3,345,728 | −2,672 |

## Validation

The Windows and ESP32-S3 builds include implementation commit
`0a3e846f0c82726b896095623505c0ee61a4bd10`. The Windows build identity
reported `windows-x86_64`, VERSION `0.0.0-dev` and `dirty=true` in the
working checkout. Raw local logs are under `.idf/m1-002/`.
The Windows EXE and ESP application image use the frozen launcher and
modules. Their sizes are separate from the system filesystem payload
listed above.

Windows passed all seven simulator tests in 25.319 s for Debug and
24.796 s for Release. The suite
checks the musical launcher and Juno-6 startup, window and keyboard
events, screenshot capture and user-file writes, startup and shutdown,
ULab availability, build identity and absence of the retired compiler
bindings. The KeyStep hardware output test sent six MIDI messages with
zero drops and driver errors in each configuration. Each 10-second
Discrete 4 test with both KeyStep ports open collected 40 samples. The AMY
clock in both configurations advanced 10,002 ms over 10,000 ms of VM time,
with zero stalled intervals.
The standalone WinMM regression passed message encoding, queue copying,
wraparound, receive and send overflow, and shutdown under MIDI input.

Windows executable SHA-256 values

- Debug `e51cfffa22f458dcd9729d46ae89dca4fcd9c818b0b58997a20abea9fc6e45dd`
- Release `a4e735fbeb6865d99d4b766381b13e8e057e06a01f8c003ed18fa087afb50f5f`

With Juno-6 open in Debug, a local MIDI Note On and Note Off produced a
median 10 ms peak of 0.00512 full scale during the held note on Discrete 4
playback 1/2, with zero median peak before and after. The simulator and
WASAPI probe both exited successfully. This session used local note
injection and separately verified WinMM hardware output. A fresh
physical KeyStep input performance was outside this run.

ESP-IDF 5.4.1 built `TULIP4_R11` with 389,824 bytes (10%) free in the
application partition. Application image SHA-256
`0b6e34a477ba4e9f32ab4d6abed2b4eb17aaa2f7f3a0866605a138eb86410dc7`.
ESP filesystem selection passed with a simulated stale World file.
Full LittleFS image creation requires the optional `littlefs-python`
package, which was unavailable in this workspace. Shell, JavaScript and
Python syntax checks passed. Browser compilation, firmware flashing and
on-device touch and storage remain outside this validation.

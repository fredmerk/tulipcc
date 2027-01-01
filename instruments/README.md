# MODULAR-001 development SDK

The SDK builds independent NOJU, NO-TP and NO-TX modules. Ordinary
PLAY still uses the static registry. The Windows tests run against a
separate executable linked from the Release objects. The opt-in R11
diagnostic runs before normal PLAY startup.

## Reproduce on Windows

Use the pinned Windows toolchain and ESP-IDF 5.4.1 already installed for
Modula. The smoke test uses the Release object tree from
[Build-Desktop.ps1](../.vscode/Build-Desktop.ps1) and the R11 Writes compilation database from [Build-Tulip.ps1](../.vscode/Build-Tulip.ps1). Run from the repository root.
Use fresh output directories.

```powershell
python -B tools/test_instrument_sdk.py
python -B tools/build_instrument.py windows-x86_64 instruments/template/instrument.c tulip/esp32s3/build/no-tp-win
python -B tools/build_instrument.py tulip4-r11 instruments/template/instrument.c tulip/esp32s3/build/no-tp-r11
python -B tools/install_instrument.py windows-x86_64 tulip/esp32s3/build/no-tp-win tulip/esp32s3/build/instrument-catalog 32
```

Use a new output directory per build. Copy the template, choose a unique
preset identity and change the package ID and name with --id and --name.
[NO-TX](transpose/instrument.c) enables the transposition example.
[NOJU](noju/instrument.c) builds the same musical code as the static
registry. The Windows test links the host before building DLLs. Its
temporary catalog accepts vacant banks 01 through 32. The installer
checks ABI, target, size and digest before publishing a staged directory.
Only install trusted code. A digest alone cannot establish origin.
Windows can execute DLL code before the entry point is checked.

## Serialized owner and ABI

[The entry point](sdk/module_v1.h) receives the host table, aligned
zeroed state, operation and two values. Probe ABI and size first.
Keep the host and services alive from START through STOP. Keep code
and dependencies on a failed STOP. Run outside the audio callback.
[Services](sdk/services.h) bind the public AMY voice editor, preset
library and C functions. Use GCC and matching headers on both sides.

NOTE takes key and velocity, zero releases. LEVEL uses thousandths
for the example. PARAMETER takes semitones 0 through 12 on NO-TX,
or a NOJU parameter ID and value on NOJU. PROGRAM and SAVE use
zero-based slots. CAPTURE and RESTORE exchange preset bytes through
host scratch. [Save MIDI](sdk/session.c) stores a versioned snapshot
of those bytes, preset reference, CC mapping and the MIDI settings
record. Only explicit save writes it. Validate restored sound with the
module before enabling the route.

The [switch owner](sdk/switch.h) requires a verified catalog and
serialized callbacks. Admit CC0=0 then CC32=0..31 on the same source
and channel followed by Program Change. Standalone PC recalls live.
Local selection supplies bank 1..32 and MX_LOCAL. Producers must
stamp input with the admission epoch and discard stale events.
A two-second gear release arms confirmation. A fresh affirmative
action must call mx_confirm. Quiesce must finish pending writes and
confirm musical input and audio have stopped before release. Tests
exercise these callbacks without device drivers. A retained dependency
blocks further activation.

## Xtensa MX01

The linker places code and literals at zero and constants, initialized
data and BSS at 0x100000. The packer accepts resolved local slot
operations and expansion markers plus aligned R_XTENSA_32 sites.
The little-endian 24-byte header contains MX01, code, initialized and
zero-fill byte counts, entry offset and fixup count. Code and initialized
bytes precede sorted 32-bit offsets into their concatenation. A pointer
below the code size is code-relative. Data uses the 0x100000 base.
The loader validates before allocating. It copies words to internal IRAM
and data to byte-addressable RAM, aligns code separately from the IDF
allocation handle, zeros BSS and executes memw and isync. Only the
pinned CPU0 owner may execute or release images. Code and data each
allow 64 KiB subject to actual contiguous memory.

## Development boot probe

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes -ModuleProbe

The build writes to tulip/esp32s3/build/module-probe. The default IDF
flash recipe is outside the approved OTA scope. The probe waits 1.5
seconds at boot for MX26GO. The [helper](../tools/module_probe.py)
uses an already identified 115200 link and three approved images in TP,
TX, JU order. It answers requests of up to 64 bytes. The host pins all
three hashes for this experiment. Changed images need an updated
allowlist. Unknown or partial files fail closed. After LittleFS readback,
two passes use separate AMY cores, synthetic input and PCM checks.
Failure parks the owner before startup confirmation. Success proceeds
to normal startup and the unchanged Writes confirmation checks.
MX PASS alone cannot confirm OTA.

Physical transport, IRAM execution, memory margins and timing remain
unverified. Product selector, UI, driver fences, persistent catalog,
offline bank transfer and session integration remain open. The probe
allowlist cannot serve as general installation. Wi-Fi remains deferred.

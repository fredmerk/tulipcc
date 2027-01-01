# MODULAR-001 development SDK

This directory contains an offline loader and package milestone for #26.
The Windows test uses the accepted host object files and AMY in a separate
executable. The R11 path builds native files and compiles the loader with
the accepted Writes settings. The normal Modula executables still use the
static registry. Use this workflow for SDK development only.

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

Copy the template and give it a stable ID and display name with
`--id` and `--name`. The smoke test builds its executable first,
then independently builds the template and a copy with
`TEMPLATE_TRANSPOSE` enabled. The copy demonstrates the extra
`MODULA_MODULE_PARAMETER` operation and transposes Note On and Note Off.
The Level action receives a bounded integer in thousandths. Test
changes through the serialized control owner. The smoke test sends
note and velocity values directly and checks AMY PCM.

[The SDK header](sdk/module_v1.h) defines the trial calling convention.
State belongs to the host and is zeroed before start. Modules use only
the passed services. Stop must succeed before unload. Package sizes,
target, ABI and digest are checked before publishing a numbered catalog
directory. The current CLI imports trusted packages into absent banks.
Compatibility and integrity checks do not authenticate native code.
Use this path on binaries you built or trust. A Windows DLL can execute
code during OS loading before the entry point is checked.

## R11 feasibility and remaining work

The pinned ESP32-S3 toolchain emits windowed Xtensa code and can call
through a host service table. The linker script and builder accept an
image containing code and PC-relative references within that image.
They reject embedded absolute relocations and module-owned data
sections. The loader copies aligned words to bounded executable
internal RAM and synchronizes instruction fetch on the calling core.
This compiles with the existing Writes target options. Allocation and
execution on the board, cache behavior across ownership changes and
contiguous memory headroom still need physical evidence.

The current NOJU object contains text and literals, read-only tables,
mutable state and 22 external symbols. It cannot use this code-only
format directly. In particular, compiling with `-fPIC` still produced
absolute relocations to read-only data. The next design must accommodate
bounded code and data, bind preset and AMY services by versioned
interfaces, and preserve the existing control and storage semantics.
A small table of build-time-resolved fixups and explicit host imports
is a candidate. R11 staging and recovery must be demonstrated separately.

Product NOJU migration, generic presets and saved sessions, the bank
picker and MIDI routing, maintenance UI, and PLAY transition exclusion
are open. The smoke test exercises manual sequential switching and
retention on failed stop. It does not exercise those product paths.
Network transport remains independent and deferred under #55.

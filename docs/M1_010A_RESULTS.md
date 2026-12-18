# M1-010A standalone native Windows build

`Build-Desktop.ps1 -NativeLvgl` now selects a standalone C Makefile. It
compiles the Windows platform, shared C display, Modula module registry and
Juno instrument, pinned AMY and LVGL C sources. It omits MicroPython runtime,
port and binding objects, the LVGL MicroPython allocator, and the QSTR and
frozen-code pipeline. Native object paths stay inside their configuration's
object directory. GCC emits header prerequisites and the linker still uses
its response file. The shared build identity and pinned AMY source patch rules
remain in use.

The native wrapper verifies the recorded AMY pin recursively and skips
`mpy-cross`. The standard wrapper still verifies all recursive pins and builds
`mpy-cross`. Both record Git identity including submodule and local changes.
ESP32-S3 build inputs and source code were untouched. The MicroPython submodule,
Python-target support and license/attribution files remain in the repository.

The implementation uses the dependency evidence from [M1-009A](M1_009A_RESULTS.md),
[M1-009B](M1_009B_RESULTS.md), [M1-009C](M1_009C_RESULTS.md),
[M1-009D](M1_009D_RESULTS.md) and the
[MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md).

## Validation

| Check | Result |
| --- | --- |
| Fresh native Windows Debug | Passed with `.vscode/Build-Desktop.ps1 -NativeLvgl`. |
| Fresh native Windows Release | Passed with `-NativeLvgl -Configuration Release`. |
| Compiler prerequisites and linker response | Each native configuration contains 327 unique object inputs and 327 GCC `.P` files. Inspected every prerequisite file and linker input. No MicroPython submodule path, port header, binding object or VM-generated header. |
| Generated files and build log | Both fresh native `genhdr` directories contain only `build_identity.h` and `build_identity.json`. No QSTR, frozen-code or mpy-cross generation in either build. |
| Executable symbols and imports | Both native PEs have no defined `mp_*`, `nlr_*`, `gc_*`, `qstr_*`, `pyexec_*` or `tulip_module` symbols. Imports are KERNEL32, msvcrt, USER32, WINMM and SDL2. |
| Native smoke | All six existing `NativeStorageSmoke` and `NativeLvglSmoke` cases passed per configuration. They cover storage recovery, invalid video/Python options, audio startup failure, scripted Juno MIDI, mouse volume/reset and closing during a held note. |
| Standard Windows Debug | Incremental regression build passed with `.vscode/Build-Desktop.ps1`. It regenerated identity and linked 534 objects, including `mp_init` and `tulip_module`. The standard identity smoke test passed. |
| `git diff --check` | Passed. |

The initial Debug smoke run in the sandbox passed four cases and failed to
open the playback device for the two live audio tests. All six passed with
local device access, as did all six Release cases. Playback index 2 and
capture index 0 were selected. Physical MIDI delivery and audio deadlines
remain unverified. ESP32-S3 was outside this validation matrix.

## Build identity

Windows toolchain was workspace w64devkit 2.4.0 (GCC 15.2.0, Make 4.4.1),
SDL2 2.30.9 and CPython 3.11.9. AMY remains pinned at
`a3bd14b6c6594ac01ee075e30e07c511bb89c471` and MicroPython at
`82e69df33e379bf491bea647e217d6d56c5b8090`. Existing MicroPython edits and local
VS Code settings were preserved. The recursive pins, previous native build
directories and build/test evidence are preserved locally.

Each executable's `--build-info` matched its generated JSON and the expected
configuration, product `Modula`, VERSION `0.0.0-dev`, full revision
`1dafe8a3277c8c47e11ae6a17c43cc15d6c10a55`, `dirty=true` and target
`windows-x86_64`.

| Windows executable | Bytes | SHA-256 |
| --- | ---: | --- |
| Native Debug | 11,128,295 | `3bee956b26618ee757ebf448b4712d498444ed757601a447a3da01883871e4a6` |
| Native Release | 11,711,692 | `b4cdc8c1074c4cc7ec82bf7f0b0fa4dfa2aee6cb85b50d74a3e49d336cd890cd` |
| Standard Debug | 27,860,585 | `24fb75b5d0b74fda055ed9a7618c5793a2d45b272dbb71b8abd42b3b3871d517` |

The prior native Debug and Release build directories were renamed to
`debug-pre-m1-010a` and `release-pre-m1-010a`. Logs, recursive pins, executable
copies, linker responses, symbol and PE import inspection and smoke results
are under `.idf/m1-010a/`. Independent fresh-checkout validation with the
MicroPython submodule uninitialized is reserved for M1-010B.

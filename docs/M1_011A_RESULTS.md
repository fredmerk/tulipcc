# M1-011A Windows legacy cleanup

The sole supported Modula Windows target uses the standalone native C build
validated in M1-010A and M1-010B. The ordinary `Build-Desktop.ps1` and
`Simulate-Tulip.ps1` entry points select it, using the existing
`build-standard/native` output and data directory. The former `-NativeLvgl`
switch is retired. The Makefile incorporates the native source list, GCC
prerequisites, response-file link, build identity and pinned AMY patch rules.

## Removed files

- `tulip/windows/native.mk`, `standalone.mk` (rules consolidated into `Makefile`).
- `tulip/windows/mpconfigport.h`, `mpconfigport.mk`, `native_qstr.py`,
  `variants/manifest.py`, `win_mphal.c`, `win_http.c` and
  `toolchain-build-windows.sh` (Windows VM build, runtime glue and historical
  cross-build script).
- `tools/test_windows_audio.py` (embedded Python render-clock measurement).

The Windows entry point no longer contains the VM, REPL or Python thread
shutdown paths. Windows-only Python MIDI scheduling, AMY wrappers, console
and HTTP bindings, socket fallback and desktop event branches were removed
from shared files. The native MIDI routing, module lifecycle, storage, UI,
audio and error handling remain in use. The shared MicroPython interfaces
required by ESP32-S3 and other retained source paths are preserved.

The existing six native smoke cases remain and the identity case now uses the
native binary. Fourteen standard-target cases were retired, covering the VM,
Python imports and exit handling, Python MIDI observers and bindings, launcher,
removed runtime C API and ULab, Python graphics bounds and screenshots,
Python-driven hardware MIDI output and REPL window closure. The earlier
standard native MIDI check duplicates the retained scripted MIDI case.
The C MIDI queue and module harnesses remain available. Sustained render-clock
measurement through embedded Python was retired with its script. The
applicable regression requirements for future ESP32-S3 validation are
preserved against the existing audit IDs in [TEST_PLAN.md](audit/TEST_PLAN.md#m1-011a-retained-esp32-s3-regression-requirements).

## Dependencies

Windows uses the pinned AMY C sources and generated drum bank, LVGL C sources,
SDL2 2.30.9, workspace w64devkit 2.4.0 (GCC 15.2.0, Make 4.4.1), host CPython
3.11.9 and NumPy 2.4.6 for generation, and Windows system libraries. The
MicroPython submodule and its pins remain for ESP32-S3. No active TinyCC build
input was found in the Windows target. The vendor pycparser benchmark fixture,
TinyCC attribution, license and historical audit evidence remain preserved.
Historical validation reports and disabled release workflow records were
retained. Existing local MicroPython modifications and VS Code settings were
preserved.

## Validation

| Check | Result |
| --- | --- |
| Windows Debug | Passed with `.vscode/Build-Desktop.ps1`. All 327 objects rebuilt after Makefile consolidation. The final desktop-only cleanup rebuilt and relinked successfully. |
| Windows Release | Passed with `.vscode/Build-Desktop.ps1 -Configuration Release`. All 327 objects compiled and linked. |
| Native smoke | Seven cases passed in each configuration (14 executions) with playback index 2 and capture index 0, including identity, storage, startup failures, scripted MIDI, volume/reset and close during a held note. |
| Dependencies | All 327 object inputs and GCC `.P` prerequisites inspected in each configuration. No MicroPython input, header, QSTR, `mpy-cross` or frozen-code generation. `genhdr` contains only the identity header and JSON. |
| PE symbols and imports | Neither executable has defined MicroPython runtime, QSTR, NLR, GC or Python execution symbols. Imports are KERNEL32, msvcrt, USER32, WINMM and SDL2. |
| Build identity | Passed in both configurations. Executable JSON matches generated identity and expected source revision/configuration. |
| ESP32-S3 TULIP4_R11 | Passed with `.vscode/Build-Tulip.ps1` (ESP-IDF 5.4.1). Image fits the smallest app partition with 567,168 bytes (15%) free. |
| `git diff --check` | Passed. |

Both Windows configurations report `Modula`, VERSION `0.0.0-dev`, `windows-x86_64`,
revision `fc0e9efb1d8b96b8887c86f84547861e97b6db79`, and `dirty=true`.

| Configuration | Executable bytes | SHA-256 |
| --- | ---: | --- |
| Debug | 11,128,209 | `12f26602af61c712d473c85a66a224a221b6c2b21ca8889f43475dd28c801416` |
| Release | 11,711,606 | `df66b8e3b1d1ebd8eeb67635e7f281084c561e60ff5e8ee5bf7ec5b2c5986888` |

The firmware reports `tulip-windows-baseline-31-gfc0e9efb-dirty` for
`esp32s3`, image size 3,168,384 bytes, SHA-256
`93adbbc3df8366bae94e213ffe4137ead4686d85a50ab5a92ccbafd8bf014d00`. The AMY and MicroPython pins are
`a3bd14b6c6594ac01ee075e30e07c511bb89c471` and
`82e69df33e379bf491bea647e217d6d56c5b8090`, respectively.

The Windows tests used local device access. Physical MIDI delivery and audio
deadlines remain unverified. Firmware validation was build only. The final Release run reused the existing
Debug and ESP32-S3 validation results because executable sources were unchanged.
Build and smoke logs, dependency inspection, and identity evidence are under
`.idf/m1-011a/`.

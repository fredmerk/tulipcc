# MicroPython retirement E3

The supported build entry points are native Windows x86-64 and native
ESP32-S3 TULIP4_R11. The last revision with the legacy build entry points
is `3ac01b7c8be70cb82bcf61eb79ba081c1899ec4f`. The
[historical build manifest](LEGACY_TULIP_BUILD_MANIFEST.md) records the
legacy pins, tools, licenses and scope of earlier validation. Use that
revision or the manifest's target-specific references in a separate
checkout for historical work.

## Build and CI changes

- The inherited Linux desktop CI was moved to `.github/disabled-workflows`
  before the Linux build paths were removed. The already disabled deployment
  workflows retain their contents. Code audit, license audit and AMY pin
  checking remain active.
- Native R11 is the default in the Windows wrapper and the ESP-IDF CMake
  project. The wrapper still accepts `-Native` for existing native commands.
  CMake rejects the legacy profile and other boards. The native board defaults
  retain their existing order. The default profile uses `BACKGROUND_ONLY`
  with audio, validation and qualification disabled.
- The legacy build definitions and their build, packaging and release entry
  scripts were retired for Linux, macOS, WASM/Tulip Web, AMYboard, AMYboard
  Web, AMY REPL and VCV Rack. The non-R11 board sources, MicroPython gitlink,
  LVGL binding code, vendor trees, historical tools and license records
  remain available. No replacement targets were added.
- The VS Code default build uses native R11, the ESP-IDF build directory is
  `build/native`, and the legacy flash launchers were removed. The firmware
  wrapper rejects `-Flash` before activating ESP-IDF. The B3C, B4 and B5
  qualification and hardware activation gates remain in force.

## Offline validation

Both Windows Debug and Release built and linked via
[Build-Desktop.ps1](../.vscode/Build-Desktop.ps1). Their identities reported
`0.0.0-dev`, `windows-x86_64`, the matching configuration, and
`3ac01b7c8be70cb82bcf61eb79ba081c1899ec4f` with `dirty: true`.

The R11 baseline used the previous `Build-Tulip.ps1 -Native` entry point.
The after build used the default `Build-Tulip.ps1` command with no flags.
Both ran in the same workspace at the same HEAD with ESP-IDF 5.4.1 and
Xtensa GCC 14.2.0. The effective `sdkconfig` was regenerated from defaults
each time. It matched the saved local SDK configuration and the other build
byte for byte. Combined defaults, SDK headers and metadata, the compiler
database, dependency lock, flash arguments, partition table and initial OTA
data also matched. Flash arguments remain `dout`, `80m` and `32MB`.

| R11 artifact or section | Before and after (bytes) |
| --- | ---: |
| `modula.bin` | 1,199,024 |
| `modula.elf` | 11,127,620 |
| Bootloader image | 18,352 |
| `.flash.text` | 463,780 |
| `.flash.rodata` | 653,640 |
| `.iram0.text` | 68,859 |
| `.dram0.data` | 11,324 |
| `.dram0.bss` | 12,688 |

The two application images, complete application and bootloader ELFs,
bootloader images and application maps were byte-identical. `modula.bin`
SHA-256 is
`8424cc9eecfe98834e2b0c968e96f45b4cb0d0de6fb37ff6893272b20d22b6f3`.
Build logs and snapshots are under `.idf/micropython-retirement-e3`.

A fresh raw ESP-IDF configure without native flags also selected `modula`
and reproduced the SDK configuration. Direct CMake checks rejected the
legacy profile and T-Deck before reaching SDK setup. With IDF replaced by
a stub, the wrapper rejected flash, the legacy profile and incomplete
validation and qualification requests. The stub also verified the default
and explicit qualification arguments. `-PrepareOnly` passed with the real
installed SDK. The active workflow YAML and VS Code JSON were checked.

No hardware was accessed or flashed. MicroPython and binding removal and
the next clean-checkout validation remain for Stage E4.

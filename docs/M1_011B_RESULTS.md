# M1-011B Shared instrument module

Validated on 2026-12-19 on branch `modula/m1-011b-shared-instrument` at
`8819e872a40a5cd3ba8a3faa97413f4923f9eab1`, with a dirty worktree.
Modula VERSION is `0.0.0-dev`.

## Integration

- Moved `tulip/windows/juno_module.c` to `tulip/shared/modula/juno_module.c`.
  The source is byte-identical, including the MIT notice, Juno-6 descriptor,
  six-voice and oscillator allocation checks, render locks and lifecycle callbacks.
- Windows builds all three module sources from the shared directory. The
  existing test harness already uses the shared module host and a fixture
  registry, so its source references required no edits.
- The ESP32-S3 main component compiles `module.c`, `module_registry.c` and
  `juno_module.c` as C sources outside the MicroPython QSTR source list.
  The production registry still contains only Juno-6, and the host retains its
  single guarded state slot. Windows continues to load and activate that slot.
- ESP32-S3 retains the existing `run_amy` and `start_midi_instruments` path in
  `amy_connector.c`, including its Juno initialization on channel 1. The new
  sources introduce no module lifecycle calls in the firmware boot path.
  Windows event-driven MIDI RX/TX, storage, display and audio paths are unchanged.

## Validation

| Check | Result |
| --- | --- |
| Windows native Debug | Passed with `.vscode/Build-Desktop.ps1 -Configuration Debug`. All 327 objects compiled and linked, including the three shared module sources. |
| Windows native smoke | All seven cases passed with playback index 2 (USB_AUDIO_6950) and capture index 0 (Discrete 4). Includes identity, startup failures, storage, scripted MIDI, volume/reset and close during a held note. |
| Module foundation | Passed registry, descriptor and lifecycle checks, leading canary and trailing canary checks in three separate executions. |
| Windows MIDI queue harness | Passed RX/TX notification/reset, backlog, contention, fairness, recovery, shutdown, failure and restart checks. |
| ESP32-S3 TULIP4_R11 | Passed with `.vscode/Build-Tulip.ps1`, ESP-IDF 5.4.1. All three shared sources compiled and were archived in `libmain.a`. |
| Firmware linkage | Passed. All nine external references in the Juno object have definitions in the main archive. The final ELF and link map contain no native module symbols or archive members. |
| `git diff --check` | Passed. |

Windows uses the existing workspace w64devkit GCC 15.2.0 and host CPython
3.11.9. ESP32-S3 uses Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`). The module
foundation tests use `-std=gnu99 -O0 -g -Wall -Wextra -Werror`, as documented in
[M1-008A](M1_008A_RESULTS.md). The MIDI queue test uses the existing command in
[WINDOWS.md](WINDOWS.md#identification-and-validation).

The initial sandboxed Windows smoke run passed five cases and failed the two
audio-dependent cases opening the playback device. The full rerun with local
device access passed all seven. The initial firmware build stalled at ccache.
A retry with process-local `CCACHE_DISABLE=1` failed to create compiler temporary
files in `.idf/tmp`. The documented build succeeded with local access to the
workspace tool directories and the ordinary cache settings.

## Firmware compilation and activation

`compile_commands.json` and the build log record compilation of all three
files with the ESP32-S3 compiler. `xtensa-esp32s3-elf-ar t` confirms
`module.c.obj`, `module_registry.c.obj` and `juno_module.c.obj` in `libmain.a`.
Archive symbol inspection confirms the definitions for `tulip_start_juno`,
the AMY event and render-lock functions, `amy_global`, `osc_to_voice`, and
the two instrument query functions used by Juno.

`xtensa-esp32s3-elf-nm --defined-only` on `micropython.elf` found no native
module or Juno lifecycle symbols. The link map likewise contains no entries
for the three module archive members. Compilation and archive integration
are verified. Firmware runtime activation and retention of the native module
in the application image remain deferred. Windows retains the module registry,
Juno descriptor and lifecycle symbols in its executable.

## Build identity and image sizes

| Artifact | Size (bytes) | SHA-256 |
| --- | ---: | --- |
| Windows Debug `tulip.exe` | 11,133,609 | `c1fc373340ca4cac193f51dd3573b89edfc9ba2f18cdd0541a7cf9f74c3bd373` |
| ESP32-S3 `micropython.bin` | 3,168,384 | `aad7a6e4b2855ba9da3a09f8e391d9441188915ee58a170e2bb3e36ade5264fc` |

Windows `--build-info` reports Modula, `0.0.0-dev`, `windows-x86_64`, Debug,
the full revision above and `dirty=true`. ESP-IDF `project_description.json`
reports `tulip-windows-baseline-36-g8819e872-dirty`, target `esp32s3` and
ESP-IDF `v5.4.1`. The existing firmware configuration excludes the app
project name and version strings from the binary descriptor.

The TULIP4_R11 image is `0x305880` bytes. The smallest application partition
is `0x390000` (3,735,552 bytes), leaving `0x8a780` (567,168 bytes, 15%) free.
The image size and free space match the recorded M1-011A result.

AMY remains pinned to `a3bd14b6c6594ac01ee075e30e07c511bb89c471` and
MicroPython to `82e69df33e379bf491bea647e217d6d56c5b8090`. Existing staged
MicroPython modifications, its backup file and local VS Code settings were
preserved. The Windows and ESP32-S3 build scripts used their existing inputs.

Build and smoke logs, the module harness results and ESP32 symbol inspection
are in `tulip/esp32s3/build/m1-011b/`. This is build-only firmware validation.
Hardware execution, physical MIDI delivery and audio deadlines remain unverified.
No flashing, hardware configuration changes, dependency updates, commits or
pushes were performed.

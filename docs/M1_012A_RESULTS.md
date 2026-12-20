# M1-012A — Standalone native ESP32-S3 build and linkage

Status — native build and linkage, legacy build and Windows regressions
passed, pending human review.

## Scope and identity

The active [ROADMAP.md](../ROADMAP.md) records the M1-011 native foundations
and calls for progressive replacement of embedded MicroPython while retaining
the Windows and ESP32-S3 builds. M1-012A integrates those foundations in a
native C ESP-IDF image. M1-012B is responsible for service startup, readiness,
application ownership and hardware validation. The historical [architecture
dependency audit](architecture/MICROPYTHON_REMOVAL_PLAN.md) supplies the build
dependency evidence for this boundary.

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012a-native-esp32-build` |
| Base Git SHA | `29ab3e5d50582bb159302d993d1409dcc0b45fec` |
| Worktree | Dirty, including the existing local settings and MicroPython changes, and the uncommitted milestone changes |
| Board and target | `TULIP4_R11`, `esp32s3` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| AMY | 1.2.220 (`a3bd14b6c6594ac01ee075e30e07c511bb89c471`) |
| LVGL | 9.1.1, tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |
| MicroPython tree (configuration and LittleFS source reuse) | `82e69df33e379bf491bea647e217d6d56c5b8090` |

## Build integration

- `MODULA_NATIVE=ON` selects the `modula` ESP-IDF project and
  [native component source list](../tulip/esp32s3/native.cmake). The existing
  Windows build wrapper accepts `-Native` and uses `build/native/` for generated
  configuration and outputs. This mode bypasses the legacy submodule
  bootstrap, mpy-cross, QSTR/frozen-code and LVGL binding generation. The
  default wrapper invocation continues to build `micropython` in `build/`.
- Both profiles use the same [AMY source list](../tulip/esp32s3/amy_sources.cmake),
  R11 board definitions (`TULIP4_R11`, `MAKERFABS`), SDK defaults, partition
  CSV and ESP-IDF component selection. The M1-011G `native-r11` policy defines
  `TULIP` on the 19 AMY units that preserve hardware allocation and placement,
  and omits this macro on `amy_midi.c` and `parse.c`. The connector and shared
  Juno module retain the Tulip hardware profile, including `GAMMA9001`.
- The native connector reuses `run_amy()` with the existing I2S, UART MIDI,
  render and default instrument settings and the drums partition mapping.
  The VM callbacks for files, execution, reboot, overload and sequencer are
  excluded from the native profile. AMY's own null file-hook defaults remain
  in effect. Native Juno activation belongs to the shared module lifecycle.
- The storage source set uses the pinned standalone `lfs2.c` and
  `lfs2_util.c` with `LFS2_MULTIVERSION`, `LFS2_NO_MALLOC` and `LFS2_NO_DEBUG`
  as in [M1-011C](M1_011C_RESULTS.md). The native AMY storage adapter also
  compiles, with its registration deferred. The LittleFS headers, library
  and existing board SDK configuration are the extent of MicroPython-tree
  reuse by the native build. The original BSD-3-Clause LittleFS notices,
  LVGL MIT notice and other dependency licenses remain in the pinned sources.
- The LVGL source set excludes the VM allocator and uses
  `native_lvgl_conf.h`, `native_lvgl_alloc.c`, the shared display and font
  sources, the R11 panel implementation, GT911 controller/wrapper and
  native UI owner from M1-011F1/F2. The existing native platform service and
  all three shared module sources are part of the same native component.
- `native_main.c` provides the actual `app_main`, the existing display task
  handle and zero-initialized mouse coordinates required by the compositor.
  The entry point prints a linkage-build message and returns. The linker
  explicitly retains the prepared service API entry points and their
  dependencies, including the module lifecycle, while startup calls are
  deferred. Section garbage collection remains enabled. This makes actual
  linkage of the prepared components independently verifiable even with a
  minimal entry point.

### FreeRTOS callback dependency

The first native image link failed on `vPortCleanUpTCB`, the optional legacy
pre-deletion callback enabled by the inherited SDK configuration. At the
recorded MicroPython pin, `ports/esp32/mpthreadport.c` implements that callback
to maintain the VM thread list and GC roots. At the ESP-IDF 5.4.1 pin,
`components/freertos/FreeRTOS-Kernel/portable/xtensa/port.c` calls it only when
`CONFIG_FREERTOS_ENABLE_STATIC_TASK_CLEAN_UP` is enabled.

The new [native SDK override](../tulip/esp32s3/boards/TULIP4_R11/sdkconfig.native)
disables the optional application callback. FreeRTOS's own task and coprocessor
cleanup, TLS deletion callbacks, static allocation, dual-core scheduling and
task affinities retain their existing settings. The generated native header
diff is confined to removal of `CONFIG_FREERTOS_ENABLE_STATIC_TASK_CLEAN_UP`
and its compatibility alias `CONFIG_ENABLE_STATIC_TASK_CLEAN_UP_HOOK`.
The legacy firmware continues to link its original callback.

## Reproduction

From the repository root in native Windows PowerShell, using the existing
workspace-local ESP-IDF 5.4.1 installation and component lock:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
```

The first command produces `tulip/esp32s3/build/native/modula.bin`, the ELF,
map, bootloader and partition data. The second produces the existing
`tulip/esp32s3/build/micropython.bin` and its associated artifacts. The native
profile supports build-only use at this milestone.

The native build directory was initially empty. An exploratory configuration
with a smaller SDK component selection omitted existing Kconfig options,
including the ULP memory reservation. The final configuration retains the
original SDK component selection. After the first linker failure, the generated
native sdkconfig was preserved with the build evidence and regenerated with
the native callback override. The legacy generated configuration is independent.
The legacy regression was repeated after adding the override and reproduced
the same legacy image SHA-256.

## Validation

| Check | Result |
| --- | --- |
| Native TULIP4_R11 build and application link | Passed with `Build-Tulip.ps1 -Native`, including the ESP-IDF image and partition size check. |
| Native component | All 327 objects archived in `libmain.a`, including 21 AMY sources, 285 LVGL engine sources and the native host components. |
| Compile and dependency inspection | 1,269 application build compile commands and Ninja's recorded compiler prerequisites inspected. The only files consumed under `micropython/` are the four standalone LittleFS source/header files. No VM headers, QSTR generation, mpy-cross, frozen code or generated LVGL bindings. |
| Linker inputs, archive, link map and ELF | All 30 explicitly retained service API roots are defined, including AMY startup/stop, storage, platform readiness/confirmation, display, touch, UI and module lifecycle. `lfs2_mount`, `amy_render`, `lv_malloc_core` and `modula_juno_module` are also retained. No MicroPython runtime symbols or inputs. |
| Inactive hooks | The native archive includes the storage adapter. The linked ELF contains no `modula_amy_storage_register`, VM file hooks or `vPortCleanUpTCB`. `transfer_init` disassembles to a return-only function and `app_main` only calls `puts` before returning. |
| AMY hardware profile | All 19 hardware-preserving AMY objects have identical `objdump -dr` disassembly and relocations to their legacy R11 counterparts. The two VM-dependent parser sources compile with the native profile. |
| SDK configuration and partitions | All generated SDK macro values match the legacy build except the deprecated VM cleanup hook and its alias. Generated partition tables are byte-identical. |
| Legacy TULIP4_R11 | Passed with the existing documented build command. The legacy ELF defines `mp_init`, `mp_lv_init_gc` and `vPortCleanUpTCB`. |
| Windows native Debug | Passed with `Build-Desktop.ps1 -Configuration Debug` after the shared connector change. |
| Windows smoke suite | Seven of seven passed with playback index 1 (USB_AUDIO_6950) and capture index 0 (Discrete 4 Recording 3/4). |
| Focused Windows regression | Module registry/lifecycle and both separate guard-canary cases passed. The MIDI queue harness passed RX/TX notifications, backlog, contention, fairness, failure recovery, shutdown and restart, including injected failure cases. |
| `git diff --check` | Passed. |

The final native ELF and the main archive were inspected with the pinned Xtensa
`nm` and `ar`. The build's Ninja dependency list, link input query and link
rule, linker map and ELF symbol lists were also checked. The only four
undefined entries reported by `nm -u` are the SDK link-option roots
`__cxx_fatal_exception`, `esp_system_include_coredump_init`, `start_app` and
`start_app_other_cores`. The legacy ELF has the same four entries. The pinned
SDK component CMake files for C++, core dump and system startup supply the
`-u` options. ESP-IDF completed both application links successfully.

The native image retains the LittleFS library from the pinned tree, including
`lfs2.c.obj` and `lfs2_util.c.obj` in the main archive. The link map contains
no MicroPython runtime objects. The retained LVGL sources are from the existing
tracked LVGL engine and use the native PSRAM allocator.

### Image sizes and configuration evidence

Both builds report ESP-IDF `v5.4.1`, target `esp32s3`, project version
`tulip-windows-baseline-43-g29ab3e5d-dirty`. Modula VERSION and the full Git
revision are recorded above. The existing application descriptor settings
exclude the project-name and project-version strings from the binary.

| Image | Bytes | Free bytes in 3,735,552-byte app partition | Free |
| --- | ---: | ---: | ---: |
| Native `modula.bin` | 1,194,224 (`0x1238f0`) | 2,541,328 (`0x26c710`) | 68.03% |
| Legacy `micropython.bin` | 3,168,400 (`0x305890`) | 567,152 (`0x8a770`) | 15.18% |

| Artifact | SHA-256 |
| --- | --- |
| Native `modula.bin` | `2434b913d40a0ee9622df748f32511a50c11d535fccec9df6cd3f3e623373a1e` |
| Legacy `micropython.bin` | `bb289b21e9723b840548e59aef2e12aa48e324c9ec9ecc60af978481f60be544` |
| Native `config/sdkconfig.h` | `fe41b61a46b3824658a6d313d468905bd14f72b2a3edb7432ac61ba20e8c11d2` |
| Legacy `config/sdkconfig.h` | `83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165` |
| Both partition-table binaries | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| Unchanged `dependencies.lock` | `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc` |

The native ELF's static section sizes include 459,300 bytes flash text,
653,432 bytes flash rodata, 68,747 bytes IRAM text, 11,324 bytes initialized
DRAM data and 12,624 bytes DRAM BSS (Xtensa `size -A`). These are linker
sections before service startup, with runtime allocations and actual RAM
headroom still to be measured. The existing 32 MB flash, two application
slots, storage and drum partition addresses, PSRAM settings and all task
affinity definitions remain preserved.

Build logs and inspection evidence are in `tulip/esp32s3/build/m1-012a/`,
including `native-build.log`, `legacy-build.log`, the recovered failed-link
log, `inspection.json`, the native archive member/symbol lists, compiler
prerequisites, linker input query/rule, native and legacy ELF symbol lists,
section sizes and entry/transfer-init disassembly. The final native image,
ELF, map and compile database are in `build/native/`. The existing Windows
regression log records the seven smoke executions.

## Remaining integration prerequisites

- M1-012B must establish the actual platform, display, touch, AMY/I2S,
  MIDI, storage and application startup checks required by the M1-011E
  readiness gate, then validate ordered shutdown and OTA confirmation. The
  minimal entry point has no native service startup or OTA confirmation calls.
- `usb_host.c` still has VM-dependent keyboard/mouse delivery and a MIDI TX
  completion notification to the legacy VM task. Native USB host integration
  must resolve those interfaces and own the compositor mouse coordinates,
  retain the USB task placement and report actual host/client readiness.
  This is recorded in the [technical debt register](TECHNICAL_DEBT.md).
- The native parser directly processes SysEx/transfer messages in the caller
  context. Establish serialized MIDI ingress and safe message gating,
  including sequencer and external clock routes, before enabling services.
  Native AMY file-hook registration, file-backed PCM, file transfer and dump
  remain deferred until the ownership, failure handling and audio deadline
  prerequisites in M1-011D/G and the technical debt register are met.
- Hardware startup, physical storage mounts, USB and UART MIDI delivery,
  touch, audio and scanout deadlines, PSRAM fragmentation, DMA headroom and
  task stack use require on-device validation. The binary size and static
  linker placement here measure the retained linkage build; future startup
  and application integration may increase them.

The existing local MicroPython modifications to `mpy-cross/Makefile`,
`ports/esp32/mpconfigport.h`, the untracked `mpy-cross/Makefile.bak` and local
`.vscode/settings.json` are preserved. No dependency updates, new third-party
patches, hardware flashing, release, commits or pushes were performed.

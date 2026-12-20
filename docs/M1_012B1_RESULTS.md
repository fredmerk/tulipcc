# M1-012B1 — Native ESP32-S3 platform and storage startup

Status — native and legacy firmware builds, focused startup tests, platform
and storage regressions and linker inspection passed, pending human review.

## Scope and build identity

This stage follows the native linkage work in [M1-012A](M1_012A_RESULTS.md)
and the platform and storage foundations in [M1-011E](M1_011E_RESULTS.md)
and [M1-011C](M1_011C_RESULTS.md). The active [ROADMAP.md](../ROADMAP.md)
now divides startup integration into M1-012B1 through M1-012B5, with hardware
validation in M1-012C.

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b1-platform-storage` |
| Git SHA | `8f537f22746313b5e80e3e93ce514aa691b5c8c8` |
| Worktree | Dirty (milestone changes and pre-existing local settings and MicroPython changes) |
| Board / target | `TULIP4_R11` / `esp32s3` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| Host toolchain | Workspace w64devkit GCC 15.2.0 |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython tree / LittleFS | `82e69df33e379bf491bea647e217d6d56c5b8090` |
| LVGL | 9.1.1, tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |

## Startup sequence and ownership

[`native_main.c`](../tulip/esp32s3/native_main.c) now runs the first native
startup stage in the existing ESP-IDF main task, on core 0 with the configured
16 KiB stack. The stage is serialized and uses the following order.

1. `modula_platform_init()` verifies the SDK-initialized PSRAM
   (`CONFIG_SPIRAM_BOOT_INIT=y`), initializes default NVS, and creates or reuses
   the default ESP event loop. PSRAM remains owned by the SDK. The existing
   SDK event-loop task is used when the loop is created.
2. Mount the `system` volume through `modula_storage_mount()` and report its
   actual result to the existing platform readiness gate. A failed mount
   logs the original LittleFS error and latches `ESP_FAIL` in the gate.
3. On success, mount the user volume (`vfs`) and report its actual result
   in the same manner. Both successful reports leave the gate initialized
   with the two storage checks passed. The other six checks are pending, so
   `modula_platform_ready()` remains false and the stage logs that platform
   and storage are ready, with remaining startup pending.
4. On failure, release any acquired mounts in reverse order and call
   `modula_platform_cleanup_failed_startup()`. Log cleanup failures separately
   from the original startup failure, which remains latched until reboot.
5. Park the main task with `vTaskSuspend(NULL)` on completion or failure.
   If resumed, it parks again. Later startup stages can continue in this same
   owner before parking. No new application task or storage worker is created.

The startup owner exclusively owns NVS initialization and both LittleFS
volumes. The platform service now tracks successful NVS initialization and
whether it created the event loop. The failed-startup cleanup API deletes
an owned event loop, then deinitializes successfully initialized NVS. An
already-existing event loop is preserved. If event-loop deletion fails, NVS
remains initialized and the cleanup error is reported. NVS deinitialization
failure is also reported. Both cleanup failures leave ownership flags intact
for explicit owner-context handling. Successful cleanup releases its flags.
The API requires a latched startup failure and quiescent dependent services.

At this stage there are no open files or storage consumers. A failed user
mount therefore unmounts the already-acquired system volume. A failed system
mount skips the user volume. Any unmount failure is logged and the main task
parks in the failed state, preventing further service activation. Storage
mount failures never lead to automatic formatting, partition erasure, a retry
loop or NVS erase/reinitialize recovery. The unchanged SDK NVS initialization
and deinitialization APIs retain their standard on-disk maintenance behavior.

The LittleFS configuration and implementation remain as validated in M1-011C.
Both mounts use the existing partition labels, offsets and geometry, and the
existing version-preserving 2.0/2.1 mount logic with programming and erasing
disabled during discovery. No file open/read/write/delete or format operation
is invoked by the startup owner.

| Volume | Label | Offset | Bytes |
| --- | --- | ---: | ---: |
| System | `system` | `0x730000` | 3,145,728 |
| User | `vfs` | `0xa30000` | 19,070,976 |

The application entry point invokes neither OTA confirmation nor audio, MIDI,
USB, display, touch or instrument startup. The complete readiness gate remains
closed. The M1-012A linker roots for platform initialization/reporting and
storage mount/unmount have been removed as these functions are now referenced
by the application. The remaining prepared service roots are retained for
future stages. The native AMY storage registration remains absent from the
linked ELF. Its execution-context and file-operation prerequisites stay
deferred in the [technical debt register](TECHNICAL_DEBT.md).

## Host validation

The focused host cases compile the production `native_main.c` and
`native_platform.c` with the existing platform SDK mocks and a narrow storage
mock. The mock `vTaskSuspend(NULL)` observes self-suspension and returns control
to the harness via `longjmp`, allowing the tests to inspect the state at the
park point. Each test runs in its own process, matching boot-lifetime state.

| Startup case | Observed result |
| --- | --- |
| Success, existing default event loop | Both mounts succeed, complete readiness remains false, owner parks. Completing the six remaining checks in the harness establishes readiness. |
| PSRAM unavailable | NVS, event loop and storage initialization are skipped. |
| NVS full or newer format | Original failure is latched, later initialization is skipped, no erase/reinitialize call. |
| Event-loop creation failure | Successful NVS initialization is unwound, storage is skipped. |
| Missing system volume | User mount is skipped, owned platform resources are released. |
| Corrupt user volume | System unmount, then event-loop deletion and NVS deinitialization. |
| Corrupt user volume with existing event loop | System unmount and NVS deinitialization, existing loop preserved. |
| System unmount error | Error logged, startup failure remains latched, owner parks without further storage access. |
| Event cleanup error | Error logged, NVS deinitialization skipped while event-loop ownership remains, owner parks. |
| NVS cleanup error | Cleanup error logged independently of the original event-loop failure, owner parks. |

All 12 scenarios passed. The harness checks exact call order, the failure
latch, mount ownership and zero OTA queries or confirmations. The existing
31 platform scenarios also passed, including the eight missing-readiness-check
cases and all prior OTA state and failure cases. The existing real LittleFS
host regression passed disposable 2.0 and 2.1 images, preservation of file
attributes and disk versions, file I/O, handle limits and failed mount/close
paths. It verified zero writes or erases during failed mount discovery.

## Reproduction

Run from the repository root in native Windows PowerShell with the recorded
workspace tools and pins.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-012b1'
New-Item -ItemType Directory -Force $out | Out-Null
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -DMODULA_TEST_NATIVE_STARTUP -Itulip/esp32s3 `
    -Itools/test_esp32_platform -Itools/test_esp32_storage `
    tools/test_esp32_platform/test_platform.c tulip/esp32s3/native_platform.c `
    tulip/esp32s3/native_main.c -o "$out/test_startup.exe"
if ($LASTEXITCODE -ne 0) { throw 'Startup test compilation failed' }
$cases = @('success','event-exists','psram','nvs-full','nvs-version',
    'event-error','system-missing','user-corrupt','user-corrupt-existing-event',
    'unmount-error','event-cleanup-error','nvs-cleanup-error')
foreach ($case in $cases) {
    & "$out/test_startup.exe" startup $case
    if ($LASTEXITCODE -ne 0) { throw "Startup test failed: $case" }
}
```

The existing regression commands in [M1-011E](M1_011E_RESULTS.md#reproduction-and-validation)
and [M1-011C](M1_011C_RESULTS.md#reproduction) build the platform and LittleFS
harnesses without the `MODULA_TEST_NATIVE_STARTUP` definition. The host tests
and target builds use no physical device access.

## Firmware validation and image size

| Validation | Result |
| --- | --- |
| Native TULIP4_R11 build/link | Passed with `Build-Tulip.ps1 -Native`. ESP-IDF image size check passed. |
| Legacy TULIP4_R11 build/link | Passed with `Build-Tulip.ps1`. The legacy boot and VM path remain linked, including `mp_init`, `mp_lv_init_gc` and `vPortCleanUpTCB`. |
| Native entry point | Xtensa `nm -u` on `native_main.c.obj` lists only the platform init/report/cleanup functions, native storage mount/unmount, standard logging and `vTaskSuspend`. The linked entry point and platform initialization/cleanup disassembly confirm this path. |
| Native dependency inspection | All 1,269 application compile commands, Ninja compiler prerequisites, 327 main archive members, archive symbols, link inputs/rule, map and ELF inspected. MicroPython-tree file dependencies are confined to `lfs2.c`, `lfs2.h`, `lfs2_util.c` and `lfs2_util.h`. No MicroPython runtime symbols, objects or generated bindings. |
| Configuration and pins | Native and legacy SDK headers and partition-table binaries match their M1-012A hashes. Both builds use the existing managed-component lock and recorded pins. All 19 hardware-preserving AMY object disassembly/relocation comparisons against the legacy image match. |
| `git diff --check` | Passed. |

The platform object's existing OTA API references are confined to its
retained confirmation path. `app_main` makes no call to that path or to AMY
startup, storage file operations or any other deferred services. The native
ELF contains neither the VM hook `vPortCleanUpTCB` nor
`modula_amy_storage_register`. The four undefined SDK linker roots
(`__cxx_fatal_exception`, `esp_system_include_coredump_init`, `start_app`,
`start_app_other_cores`) match the legacy ELF and M1-012A. Both application
links completed successfully.

Both project descriptions report `tulip-windows-baseline-44-g8f537f22-dirty`,
ESP-IDF `v5.4.1` and target `esp32s3`. The smallest existing application
partition is 3,735,552 bytes (`0x390000`).

| Image | Image bytes | Free partition bytes | Free |
| --- | ---: | ---: | ---: |
| Native `modula.bin` | 1,195,712 (`0x123ec0`) | 2,539,840 (`0x26c140`) | 67.99% |
| Legacy `micropython.bin` | 3,168,400 (`0x305890`) | 567,152 (`0x8a770`) | 15.18% |

The native application image grows by 1,488 bytes from M1-012A. The image
headroom includes retained future-service code and does not measure runtime
free RAM or storage capacity.

| Artifact | SHA-256 |
| --- | --- |
| Native `modula.bin` | `1f6652823f25c757ce57fcce740fc7b32748ebd40f673fe3dce2576fd4ec4c62` |
| Legacy `micropython.bin` | `84ead95abf7f11092935c1d001ed368d317e029280d764310b0c41b5fe589b74` |
| Native `config/sdkconfig.h` | `fe41b61a46b3824658a6d313d468905bd14f72b2a3edb7432ac61ba20e8c11d2` |
| Legacy `config/sdkconfig.h` | `83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165` |
| Both partition-table binaries | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| `dependencies.lock` | `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc` |

The evidence directory is `tulip/esp32s3/build/m1-012b1/`. It contains both
build logs, `host-tests.log`, the focused test binaries, `inspection.json`,
compiler dependencies, link inputs/rule, archive members and symbol lists,
ELF symbols, entry/platform disassembly and object undefined-reference lists.
The native image and map are in `build/native/`. Production changes are
ESP32-specific, and Windows validation consisted of the focused host tests
above.

## Review boundary

The startup gate retains its full eight-service prerequisite for OTA
confirmation. M1-012B2 integrates LVGL and touch, M1-012B3 AMY/I2S and the
instrument, M1-012B4 native USB and MIDI ownership, and M1-012B5 the complete
readiness and failure handling. M1-012C covers device startup, actual mounts,
failure behavior, memory consumption, physical I/O and hardware timing.
The native AMY file hooks and file-backed operation constraints remain deferred.

The pre-existing MicroPython modifications to `mpy-cross/Makefile` and
`ports/esp32/mpconfigport.h`, `mpy-cross/Makefile.bak`, and local
`.vscode/settings.json` were preserved. There were no third-party changes,
dependency updates, flashing, commits or pushes.

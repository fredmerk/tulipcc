# M1-011E Native ESP32-S3 platform services

Validated on 2026-12-19 on branch `modula/m1-011e-native-platform-services`,
revision `34205288762ce8050d42663570ca1f579c2ff385`, Modula VERSION `0.0.0-dev`,
with a dirty worktree (local settings and new task files). This follows D-13
and M1-011E in the [MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md)
and the [execution model](architecture/EXECUTION_MODEL.md).

## Existing startup and outstanding services

| Existing stage | Current responsibility and native migration boundary |
| --- | --- |
| ESP-IDF boot and `app_main` | SDK initializes PSRAM; `app_main` allocates the VM heap and display buffers. Future native startup needs PSRAM and display allocations, without the VM heap. |
| `boardctrl_startup` and `init_nvs` | Initializes NVS. The legacy path erases and retries for `ESP_ERR_NVS_NO_FREE_PAGES` or `ESP_ERR_NVS_NEW_VERSION_FOUND`. Native platform initialization reports either failure and does not initiate erasure. |
| `start_native_services` | Creates the default event loop, creates the display task and waits for its startup notification; starts AMY, then USB host and touch tasks. These driver entry points remain the basis for native startup. The current display wait is unbounded; USB/touch task creation failures are logged and AMY startup alone does not certify render readiness. |
| `mp_task` | Initializes the VM and its console, LVGL allocation/runtime, sequencer and machine bindings, then frozen boot and user scripts. Native LVGL is M1-011F; future native host startup replaces the VM task in M1-012B. |
| Shared `_boot.py` | Mounts `system`/`vfs`, sets `/sys` and `/user` paths, attempts OTA confirmation, sets up user library paths, Python dispatch and MIDI application defaults. The native storage foundation is M1-011C, shared instrument foundation is M1-011B, and user boot/script/REPL facilities remain Python-specific. |

The existing `_boot.py` catches filesystem mount failures and proceeds to its
OTA confirmation before later application initialization. This is the ordering
concern recorded in existing [SEC-008](audit/SECURITY_AUDIT.md#network-and-update-security-review--2026-12-06).
The separate native platform service establishes a stricter verification gate
without changing that legacy firmware path.

OD-5 is addressed by retaining the existing ESP-IDF console and logging
facilities for the future native startup. Generated R11 configuration selects
UART0 at 115200 baud and secondary USB-Serial-JTAG. No Python REPL, new console
transport, log subsystem or diagnostic infrastructure is introduced.

## Native platform implementation

`tulip/esp32s3/native_platform.c` and `native_platform.h` provide a minimal
boot-lifetime state owned by one serialized native startup context:

- `modula_platform_init()` checks that the SDK initialized PSRAM, initializes
  NVS once and creates/reuses the default ESP-IDF event loop. `ESP_OK` indicates
  successful foundational initialization. A PSRAM or SDK error is returned and
  latched. NVS errors, including a full partition and a newer NVS format, are
  propagated without calling `nvs_flash_erase`. The already-created event-loop
  result (`ESP_ERR_INVALID_STATE`) is accepted as documented by ESP-IDF.
- `modula_platform_report_startup(check, result)` accepts one named check and
  its actual result. A successful report records readiness; repeated success
  for the same check is idempotent. A service failure or invalid check latches
  the error until reboot. A combined check mask cannot substitute for individual
  reports. A report before platform initialization or after boot acceptance
  returns `ESP_ERR_INVALID_STATE`.
- `modula_platform_ready()` is a pure readiness query, true only after all
  required checks succeed and no failure is latched.
- `modula_platform_confirm_boot()` rejects calls before readiness, propagates
  the first latched startup/OTA error, and evaluates OTA state only after the
  complete gate. Success means the running image is accepted or does not need
  a confirmation write. A repeated successful call performs no further OTA
  operations. The startup owner handles failure and must stop activation; no
  automatic erase, restart or rollback is initiated by the platform helper.

Required reports for the future native TULIP4_R11 entry point:

| Check | Required success evidence |
| --- | --- |
| Display | Native display buffers and panel initialized; display service signals actual readiness. |
| Audio | AMY and I2S render services initialized, with a successful startup health check. |
| MIDI | Native MIDI service initialized and able to service its intended interface. |
| USB host | Host library and client initialized successfully; no external device needs to be plugged in. |
| Touch | Touch controller and its I2C service initialized successfully. |
| System storage | Native mount of `system` succeeded. |
| User storage | Native mount of `vfs` succeeded. |
| Application | Native UI initialized and the required instrument active, with its allocation checks passed. |

The future native startup owner must report actual successful initialization
and health checks from the existing service entry points. Task creation alone
is insufficient. The platform implementation does not mount storage, start
AMY, create application tasks or initialize LVGL itself. It remains isolated
from the existing firmware build and is available for the native entry point
once the service readiness guarantees are implemented. The event loop facility
uses the existing ESP-IDF `sys_evt` task when created, as it does in the legacy
startup. No new task type or scheduling policy is introduced.

## OTA confirmation

The workspace pins ESP-IDF 5.4.1 at
`4c2820d377d1375e787bcef612f0c32c1427d183`. Verification used its local
`app_update/include/esp_ota_ops.h`, `app_update/esp_ota_ops.c`,
`bootloader_support/src/bootloader_utility.c`, `esp_event/default_event_loop.c`,
`nvs_flash/include/nvs_flash.h` and `esp_psram/include/esp_psram.h`.
The generated R11 SDK configuration enables `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`
and disables anti-rollback. The existing partition table has two OTA slots
and an `otadata` partition.

The platform service calls `esp_ota_get_running_partition()` and
`esp_ota_get_state_partition()` only after the full readiness gate.

| Running app/state | Result |
| --- | --- |
| Factory or test app (non-OTA) | Accept boot without an OTA state query or confirmation write. |
| `ESP_OTA_IMG_VALID` or `ESP_OTA_IMG_UNDEFINED` | Accept boot without rewriting OTA metadata. |
| `ESP_OTA_IMG_PENDING_VERIFY` | Verify the configured boot partition is the running physical slot (flash chip, address, size, type and subtype). Then call `esp_ota_mark_app_valid_cancel_rollback()` once and propagate the result. |
| `ESP_OTA_IMG_NEW`, `INVALID`, `ABORTED`, unknown state, invalid partition or slot mismatch | Fail explicitly without a confirmation call. |
| SDK lookup or OTA confirmation error | Propagate and latch the error, with no automatic retry. |

ESP-IDF 5.4.1's mark-valid implementation rewrites the active OTA metadata
entry, so checking that `esp_ota_get_boot_partition()` corresponds to the
running slot is important. The startup owner must serialize boot selection
and update operations around confirmation. An OTA-slot query returning
`ESP_ERR_NOT_FOUND` can indicate absent metadata, a missing state record or
a read failure; it is propagated rather than treated as successful confirmation.
Non-OTA factory/test builds are handled explicitly above. The pinned bootloader
can set an initial OTA record to `VALID` when an image is directly installed
with blank OTA metadata. The native gate controls application-level
confirmation of pending OTA updates; it does not alter that bootloader policy.

The call that confirms a pending update may write flash metadata. Native
startup must eventually validate a safe confirmation window after the actual
audio and other readiness checks succeed. No confirmation is performed on
hardware in this task. Flash timing and the AMY file-access constraints are
recorded in [TECHNICAL_DEBT.md](TECHNICAL_DEBT.md).

## Reproduction and validation

From the repository root in native Windows PowerShell with the documented
workspace tools:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/test_esp32_platform/compile_esp32.py

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-011e'
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -Itulip/esp32s3 -Itools/test_esp32_platform `
    tools/test_esp32_platform/test_platform.c tulip/esp32s3/native_platform.c `
    -o "$out/test_platform.exe"
foreach ($i in 0..7) {
    & "$out/test_platform.exe" missing $i
    if ($LASTEXITCODE -ne 0) { throw 'Readiness test failed' }
}
$scenarios = @('psram','nvs-full','nvs-version','nvs-error','event-error',
    'event-exists','service-failure','invalid-check','factory','test-app',
    'valid','undefined','state-missing','state-error','new','invalid','aborted',
    'unknown-state','slot-mismatch','boot-missing','running-missing','wrong-type',
    'mark-failure')
foreach ($scenario in $scenarios) {
    & "$out/test_platform.exe" $scenario
    if ($LASTEXITCODE -ne 0) { throw "Platform test failed: $scenario" }
}
```

The isolated ESP32-S3 compile probe uses the existing ESP-IDF `app_update`
component's actual R11 compiler flags, with the SDK event, PSRAM and NVS include
directories. GCC `-MD` checks all prerequisites and Xtensa `nm -u` checks the
undefined references. The host harness compiles the same platform source with
narrow SDK mocks, running a separate process for each boot scenario. No
physical device or partition is accessed.

| Check | Result |
| --- | --- |
| Startup gate | All eight missing-check cases passed. Calls before initialization and before complete readiness made no OTA queries or writes. Repeated success reports could not substitute for another check. |
| Initialization and failure | Passed PSRAM absence, full/newer NVS, missing NVS, event-loop error, pre-existing event loop, service failure and invalid check. Failure was retained and confirmation blocked. |
| OTA behavior | Passed pending verification via each complete readiness case, factory/test apps, valid/undefined state, missing/error state, new/invalid/aborted/unknown states, boot slot mismatch, missing boot/running partition, non-app partition and confirmation failure. Successful confirmation occurred exactly once. |
| Host harness | 31/31 scenarios passed using GCC 15.2.0. |
| Native ESP32-S3 compilation | Passed with Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`). 110 unique prerequisite paths from the platform source, generated SDK configuration, ESP-IDF and toolchain. No MicroPython headers. |
| Undefined symbols | Seven ESP-IDF references (`esp_psram_is_initialized`, `nvs_flash_init`, `esp_event_loop_create_default`, and the four OTA APIs used above). All seven definitions found in the existing SDK component archives. No MicroPython runtime or `nvs_flash_erase` reference. |
| TULIP4_R11 regression | Passed with `.vscode/Build-Tulip.ps1` and local workspace tool access. The final legacy ELF contains `app_main` and `esp_ota_mark_app_valid_cancel_rollback`, and no `modula_platform_*` symbols. |
| `git diff --check` | Passed. |

The compile probe produced `native_platform.o` (20,840 bytes including debug
information), SHA-256
`7d9f6d31ec3c332e42cfb5522113532f06f865f2fddd0e1cc1f4505f7f86dbdf`.
The generated SDK configuration SHA-256 is
`83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
The existing firmware built with ESP-IDF `v5.4.1`, target `esp32s3`, project
version `tulip-windows-baseline-40-g34205288`. That Git version string excludes
untracked files; the worktree identity above records their presence. The
firmware is 3,168,384 bytes (`0x305880`), leaving 567,168 bytes (15%) free in
the application partition. Firmware SHA-256 is
`c6092dc981c9a8e8d5ff5a41568df81c8317396d484415f42d6d58ecb0930c46`.

Evidence is under `tulip/esp32s3/build/m1-011e/`, including the host scenario
log, firmware build log, native compiler command, prerequisites and symbol
listing. AMY and MicroPython pins remain
`a3bd14b6c6594ac01ee075e30e07c511bb89c471` and
`82e69df33e379bf491bea647e217d6d56c5b8090`. The AMY worktree is clean, and
existing MicroPython modifications and local VS Code settings were preserved.

Validation covers platform control flow under mocks and successful isolated
ESP32-S3 object compilation. Native firmware linkage, actual readiness signals,
NVS initialization on target, OTA boot/rollback behavior and physical hardware
startup remain unverified. The existing MicroPython firmware is the only
firmware linked in this task. Native AMY hooks and file-backed PCM remain
inactive. No flashing, device storage access, partition erasure, dependency
updates, commits or pushes were performed.

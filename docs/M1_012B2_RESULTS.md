# M1-012B2 — Native ESP32-S3 display and touch startup

Status — native and legacy firmware builds, focused startup/owner tests,
existing UI and GT911 regressions and linker inspection passed, pending human
review.

## Scope and identity

This stage connects the existing [M1-011F2 native UI and GT911 lifecycle](M1_011F2_RESULTS.md)
to the platform and storage startup owner from [M1-012B1](M1_012B1_RESULTS.md).
The active [ROADMAP.md](../ROADMAP.md) retains the subsequent AMY, USB/MIDI,
complete startup/failure handling and hardware validation stages.

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b2-display-touch` |
| Git SHA | `161a2138a02cc6f4923708826b018de758dfdb91` |
| Worktree | Dirty (milestone changes and pre-existing local settings and MicroPython changes) |
| Board / target | `TULIP4_R11` / `esp32s3` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| Host toolchain | Workspace w64devkit GCC 15.2.0 |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython tree / LittleFS | `82e69df33e379bf491bea647e217d6d56c5b8090` |
| LVGL | 9.1.1, tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |

## Startup and ownership

[`native_main.c`](../tulip/esp32s3/native_main.c) invokes
[`native_ui_startup()`](../tulip/esp32s3/native_ui_startup.c) after the native
platform and both existing storage mounts have succeeded. The coordinator
uses only the existing display and GT911 tasks and the existing native UI
state, mutex and ordered touch FIFO.

| Task | Affinity | Priority | Stack |
| --- | --- | --- | ---: |
| ESP-IDF main (startup/storage owner) | Core 0 | SDK default | 16 KiB |
| `display_task` | Core 0 | `DISPLAY_TASK_PRIORITY` (`ESP_TASK_PRIO_MIN`) | 4 KiB |
| `tscreen_task` | Core 0 | `TOUCHSCREEN_TASK_PRIORITY` (`ESP_TASK_PRIO_MIN + 1`) | 4 KiB |

1. `display_init()` allocates and initializes the shared framebuffers,
   metadata and LVGL band. Its existing allocation-failure path releases
   partial allocations. Only after allocation and `native_ui_prepare()`
   succeed does the startup owner create `run_esp32s3_display`.
2. The owner waits up to 10 seconds of FreeRTOS ticks for the display-task
   startup notification and checks `native_ui_get_status()`. The display
   task publishes `NATIVE_UI_READY` only after panel initialization, LVGL
   display/input construction and the initial LVGL timer-handler pass.
   The platform gate receives the actual display result. A notification
   unaccompanied by readiness consumes the remaining original deadline.
3. Only after successful display readiness does the owner create the
   existing `run_gt911` task. The touch startup wait is bounded at 15 seconds,
   allowing for the existing reset delays, address fallback and controller
   setup. The owner requires the UI to be READY and `touch_result` to be
   the actual successful controller initialization result, then reports
   `MODULA_STARTUP_TOUCH` to the platform gate.
4. The main task remains alive as the serialized platform/storage/startup
   owner and parks as in B1. Display and GT911 continue on their existing
   task settings. The UI retains the M1-011F2 deadline/notification waits
   and touch FIFO, with no new periodic UI polling. The complete platform
   gate still requires audio, MIDI, USB and application readiness.

Both tasks receive the main task's handle by value. The display owner
continues to protect its own notification target with the existing mutex.
The startup owner consumes the task startup notifications and inspects the
associated readiness state. If a notification arrives late after timeout,
its target remains alive, including when the main task is parked on failure.
The startup path performs no external task deletion or handle reuse.

## Ordered failure handling

- Failed buffer allocation takes the existing display allocation cleanup
  path. If UI preparation or display-task creation fails, no consumer can
  enter the display loop, and the startup owner releases the buffers. Task
  creation failure also publishes the existing `native_ui_start_failed()`
  result. The display error is latched in the platform gate and touch is
  skipped.
- Failed display or touch readiness, timeout, or touch-task creation failure
  latches the actual error in the corresponding readiness check. The startup
  owner calls `native_ui_request_stop()` to close touch publication and wake
  the display owner. The existing display owner destroys LVGL state and the
  LCD panel on its allocating core. It publishes terminal status and
  `display_released` only after the panel shutdown result is known.
- The native GT911 wrapper now calls `native_ui_touch_released()` after its
  final startup notification and release of wrapper-owned controller, panel
  I/O and I2C resources. This is also called on initialization failure after
  cleanup. The flag is published under the existing UI mutex. After that
  acknowledgement the task only deletes itself. The touch FIFO remains closed
  during shutdown, including for a touch task that completes initialization
  after the startup timeout.
- During failed startup only, the main task inspects terminal state and the
  two release acknowledgements with a 10 ms check interval and a 15 second
  overall cleanup deadline. It frees shared display buffers only once the
  UI is terminal, `display_released` is true and (if the touch task was
  created) `touch_released` is true. The native task handle used for display
  creation is cleared when the terminal state is observed. The existing
  native UI owner/mutex still owns notification delivery.
- If shutdown or consumer quiescence cannot be confirmed, the main task
  logs the retained-resource state, leaves the buffers, platform and both
  storage mounts owned and parks. This prevents premature deallocation or
  lower-service teardown while a delayed consumer may still be accessing
  resources. A confirmed UI cleanup instead permits the existing B1
  reverse-order storage and platform unwind. The original startup error
  remains latched.

The new touch acknowledgement is a wrapper cleanup result. The previously
recorded GT911 driver early-error cleanup concern and SDK panic behavior for
unrecoverable driver cleanup errors remain hardware-validation prerequisites.
Runtime failures after successful startup retain the existing UI owner's
fail-stop/close behavior. Full runtime supervision and ordered teardown
remain in M1-012B5. No new general lifecycle framework or driver patches were
introduced.

## Validation

The new focused host harness executes the production startup coordinator
with a deterministic notification/tick model, UI states and mocked task
creation. It checks the exact task stack, affinity and priority arguments,
startup owner handle, actual result reporting, bounded wait, task ordering
and whether framebuffer teardown occurs only after both consumers have
released their resources.

| Focused case | Result |
| --- | --- |
| Success and spurious notification | Passed. Both readiness reports, display before touch, original deadline preserved on a spurious wake. |
| Buffer allocation, UI preparation and display-task creation failure | Passed. No premature consumer creation, partial resources released. |
| Display startup error and timeout | Passed. Touch is skipped and stop/panel-release acknowledgement precedes buffer teardown. |
| Display panel deletion error and shutdown timeout | Passed. Buffers remain allocated and the failure stays latched. |
| Touch-task creation error, initialization error and timeout | Passed. UI publication closed, panel and touch release precede buffer teardown. |
| Touch shutdown timeout | Passed. Panel release alone is insufficient, buffers are retained. |
| UI failure during touch initialization | Passed. Failed UI state supersedes touch readiness and triggers ordered cleanup. |

All 14 focused UI startup cases passed. The actual native UI regression suite
passed all 13 existing cases, including FIFO ordering, concurrent publication,
overflow, stop races, deadline waits and panel release. The touch-error case
also verified that a late touch cleanup acknowledgement remains observable
after the display owner exits. The actual GT911 wrapper passed all three
primary/fallback/failure scenarios, including the new final-release
acknowledgement after notification and resource cleanup. The existing LVGL
allocation assertion test produced the expected SIGABRT.

The 14 startup-owner integration scenarios passed with the actual B1/B2
`app_main` and platform service and a mocked UI stage, including the 12 B1
cases plus UI failure with confirmed cleanup and UI failure requiring resource
retention. The successful mock stage reports display and touch as well as the
two storage checks, and the gate remains closed until the four other checks
are reported by the harness. Both failure cases preserve the original error
and avoid OTA operations.

### Reproduction

From the repository root in native Windows PowerShell with the workspace-local
pinned tools:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-012b2'
New-Item -ItemType Directory -Force $out | Out-Null
gcc -std=c11 -O0 -g -Wall -Wextra -Werror -DESP_PLATFORM `
    -DMODULA_NATIVE_LVGL -DMAKERFABS -DTULIP4_R11 `
    -Itools/test_esp32_ui -Itulip/esp32s3 -Itulip/esp32s3/build/config `
    tools/test_esp32_ui/test_startup.c tulip/esp32s3/native_ui_startup.c `
    -o "$out/test_ui_startup.exe"
if ($LASTEXITCODE -ne 0) { throw 'UI startup compilation failed' }
$cases = @('success','allocation','prepare','display-create','display-error',
    'display-timeout','display-stop-error','display-stop-timeout','touch-create',
    'touch-error','touch-timeout','touch-stop-timeout','ui-failed-during-touch','spurious-wake')
foreach ($case in $cases) {
    & "$out/test_ui_startup.exe" $case
    if ($LASTEXITCODE -ne 0) { throw "UI startup test failed: $case" }
}
```

The existing UI, assertion and GT911 regression commands in
[M1-011F2](M1_011F2_RESULTS.md#reproduction) run against the updated source.
The [M1-012B1 startup-owner harness](M1_012B1_RESULTS.md#reproduction) uses its
new UI-stage mock and also accepts `ui-failure-released` and
`ui-failure-retained` as startup cases.

### Firmware and linkage validation

| Validation | Result |
| --- | --- |
| Native TULIP4_R11 build/link | Passed with `Build-Tulip.ps1 -Native`. ESP-IDF image size check passed. |
| Legacy TULIP4_R11 build/link | Passed with `Build-Tulip.ps1`. The existing VM path remains linked. |
| Native startup dependencies | Object undefined-reference lists and linked entry disassembly confirm that `app_main` calls the platform/storage and UI startup interfaces. The UI coordinator calls the existing display/GT911 task entries, UI state and stop APIs, platform readiness reports and FreeRTOS task/notification primitives. No deferred service startup or OTA confirmation calls. |
| Native compilation and linkage | 1,270 compile commands and Ninja compiler prerequisites inspected, along with 328 main archive members, archive symbols, link inputs, map and ELF. Files consumed under the MicroPython tree are limited to the existing standalone LittleFS implementation and its headers. No MicroPython runtime symbols or linked VM objects. |
| Configuration | Native and legacy generated SDK headers, partition tables and dependency lock match M1-012B1. All 19 hardware-preserving AMY object disassembly comparisons still match the legacy build. |
| `git diff --check` | Passed. |

The four undefined SDK linker roots in the native ELF match those in the
legacy ELF and M1-012B1 (`__cxx_fatal_exception`,
`esp_system_include_coredump_init`, `start_app`, `start_app_other_cores`).
Both application links completed successfully. Native UI/GT911 symbols are
retained through their real startup references. The remaining prepared
future-service linker roots are retained from the existing build profile.
The native ELF has no `vPortCleanUpTCB` or `modula_amy_storage_register`.

Both builds report ESP-IDF `v5.4.1`, target `esp32s3`, project version
`tulip-windows-baseline-45-g161a2138-dirty`. The existing application partition
size is 3,735,552 bytes (`0x390000`).

| Image | Bytes | Free partition bytes | Free |
| --- | ---: | ---: | ---: |
| Native `modula.bin` | 1,196,352 (`0x124140`) | 2,539,200 (`0x26bec0`) | 67.97% |
| Legacy `micropython.bin` | 3,168,400 (`0x305890`) | 567,152 (`0x8a770`) | 15.18% |

The native image increases by 640 bytes from M1-012B1. The partition headroom
is an image-size measurement. Actual framebuffer/LVGL allocation, internal
DMA RAM availability and task stack usage require the hardware validation.

| Artifact | SHA-256 |
| --- | --- |
| Native `modula.bin` | `1678e8e7f3589b13519ce75af95a7873438cbe69a6901db6d825c04d131c97fe` |
| Legacy `micropython.bin` | `f8a590b3287a136554b641e569b7227482e29c8817a239791924c6d9e4090274` |
| Native `config/sdkconfig.h` | `fe41b61a46b3824658a6d313d468905bd14f72b2a3edb7432ac61ba20e8c11d2` |
| Legacy `config/sdkconfig.h` | `83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165` |
| Both partition-table binaries | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| `dependencies.lock` | `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc` |

Evidence is in `tulip/esp32s3/build/m1-012b2/`: both SDK build logs,
`host-tests.log`, `owner-tests.log`, test binaries, `inspection.json`, compiler
dependency and archive/ELF symbol lists, linker input query/rule, and linked
entry/coordinator disassembly and object undefined-reference lists. The
native firmware, map and compile database are in `build/native/`.

## Review boundary

The native startup now reaches actual display/touch initialization paths on
the existing tasks. Audio, MIDI, USB, instruments and OTA confirmation remain
inactive. Platform, LittleFS, SDK settings, pin definitions, panel timing,
touch calibration, notification/FIFO behavior and task placement are retained.
Native AMY file registration remains deferred. Hardware execution, real panel
and controller readiness, timing, DMA/internal RAM reserve, stack usage and
physical shutdown remain unverified until the approved M1-012C hardware tests.

Local MicroPython changes and the local VS Code settings remain preserved.
No flashing, dependency changes, commits or pushes were performed.

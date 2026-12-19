# M1-011F2 — Native ESP32-S3 LVGL execution and touch integration

## Identity and scope

Status: native object compilation, focused host tests and legacy firmware
regression passed, pending human review.

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-011f2-native-lvgl-runtime` |
| Base Git SHA | `fd493d373ba0859601f0de6548fdb9b25177d09d` |
| Target | ESP32-S3, TULIP4_R11 |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| LVGL | 9.1.1, unchanged tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython | `82e69df33e379bf491bea647e217d6d56c5b8090` |

The starting worktree contained the untracked `.vscode/settings.json` and
the existing MicroPython local changes to `mpy-cross/Makefile`,
`ports/esp32/mpconfigport.h` and untracked `mpy-cross/Makefile.bak`.
The final worktree also contains this task's uncommitted changes. The local
modifications, dependency pins and third-party sources and license notices
are preserved.

## Execution owner and wakeups

[`native_ui.c`](../tulip/esp32s3/native_ui.c) and
[`native_ui.h`](../tulip/esp32s3/native_ui.h) implement one boot-lifetime
UI owner. The native branch of `run_esp32s3_display()` runs the owner
on the existing display task (core 0, `DISPLAY_TASK_PRIORITY`,
4 KiB stack). No additional firmware tasks are created. LVGL initialization,
input reading, timer handling, event callbacks, rendering and deinitialization
are performed on that task. The existing GT911 task stays on core 0 at its
existing priority and stack size. USB, audio, MIDI and legacy task placement
are unchanged.

The native owner reuses `display_create_lvgl()`, the RGB332 flush callback
and the M1-011F1 PSRAM allocation profile. Its tick callback is the existing
32-bit monotonic `get_ticks_ms()`, including the established wraparound
semantics. Each iteration calls `lv_timer_handler()` and waits on
`ulTaskNotifyTake(pdTRUE, ticks)`, using the delay returned by LVGL. Finite
positive delays round up to a FreeRTOS tick, a zero delay yields up to one
tick, and `LV_NO_TIMER_READY` maps to an indefinite notification wait.
The pinned R11 tick rate is 1000 Hz. Notifications interrupt that wait and
remain pending if they arrive before it begins or during a handler pass.
The native VSYNC callback retains shared scanout state updates, without
notifying the UI owner. The legacy VSYNC notification and scheduler remain
in use for the MicroPython firmware.

The normal LVGL engine still has its existing refresh, animation and input
timers. Consequently idle execution depends on the engine's actual next
deadline. The indefinite wait test exercises the sentinel case, when no
timer is ready. This does not establish that the active R11 GUI will have
zero periodic timer wakeups.

## Touch publication

The project GT911 wrapper retains the existing reset delays, calibrated
coordinates, physical edge clamping, 10 ms polling delay, and 150 ms
lost-release timeout. The native branch publishes the first calibrated
contact for the LVGL pointer. It keeps the last position locally for a release
and leaves the legacy touch globals and MicroPython callbacks with the legacy
profile. No peripheral callback or ISR enters LVGL.

The publication interface holds a FreeRTOS static mutex for the small
32-sample FIFO, service state and owner notification. The same lock protects
the owner handle until shutdown, preventing notifications to a task which has
already exited. Duplicate held samples at identical coordinates and repeated
release states are suppressed. Press, changed position, release, and the next
press are separate ordered records. At a wake with pending input, the owner
marks the LVGL input read timer ready. Its timer-mode callback uses
`continue_reading` to drain the FIFO, with a maximum of 32 records per
handler pass. The latest consumed state persists for normal held/long-press
processing through the input timer.

The queue has a finite capacity by design. If it fills, publication returns
`ESP_ERR_NO_MEM`, latches a UI failure and wakes the owner to shut down.
This avoids continuing with an apparently healthy but corrupted press/release
sequence. At the existing nominal 10 ms scan interval, 32 changing samples
represent approximately 320 ms of unconsumed input. The actual available
headroom depends on scheduling and render duration. It must be verified on
hardware. The native UI API is for task context outside audio rendering.

The native GT911 initialization reports the actual controller result and
notifies the startup caller once. On failure it cleans up the wrapper-owned
I2C panel I/O and driver installation before retrying, with the same
500 ms fallback delay. The alternate I/O address is set to 0x14 as well as
the GT911 configuration. The existing MicroPython branch is retained.
The native touch task exits when UI publication is closed, and deletes its
controller, panel I/O and installed I2C driver. A failure of those cleanup
operations enters the existing SDK error-check panic path. The pinned local GT911 driver
sources are unchanged. Its ordinary failure path deletes the controller
but can return its former pointer, which the wrapper clears. The driver's
early GPIO-error return paths can bypass its own cleanup; this remains
a driver/hardware validation concern.

## Initialization, readiness and shutdown

The future native startup owner uses this sequence with the M1-011E
platform gate:

1. Initialize the required platform services, validate PSRAM and call the
   existing `display_init()` to allocate shared buffers. Report a failure
   directly if either allocation or platform startup fails.
2. Call `native_ui_prepare()`, then create `run_esp32s3_display` using
   the existing display task name, affinity, priority and stack. If creation
   fails, `native_ui_start_failed()` records the terminal error. Pass the
   startup task handle and keep it alive until the startup notification.
3. The display task initializes the existing panel, starts LVGL, creates the
   display and pointer, and completes the initial timer handler pass.
   Only then does its state become `NATIVE_UI_READY` and the task notify
   startup. Driver initialization failure follows cleanup and produces
   `NATIVE_UI_FAILED`. A cancellation before readiness produces
   `NATIVE_UI_STOPPED` on successful cleanup.
4. The startup caller checks the actual status after a bounded startup wait.
   It reports the display check successful only for READY. Create GT911 with
   the existing task settings, passing the startup handle for its
   initialization notification. Its own task-creation or initialization
   failure must fail the M1-011E touch check. Readiness requires both READY
   and an `ESP_OK` touch result. Native application readiness remains a
   separate check for the eventual UI/instrument. This foundation creates
   the default LVGL screen and pointer. Application widgets and instrument
   operations must also execute on the UI owner.
5. To shut down, request stop from task context. It closes publication and
   wakes the owner even during an indefinite wait. Status remains STOPPING
   through cleanup. The owner discards pending input, calls `lv_deinit()`
   (which deletes the input devices and displays), then deletes the LCD
   panel on its allocating core. The pinned ESP-IDF RGB panel destructor
   disables the peripheral clock, disconnects/deletes GDMA and releases the
   interrupt and bounce buffers. Only after successful deletion is
   `display_released` true and the status terminal. A deletion error
   leaves this flag false. An asynchronous stop request alone is insufficient
   to release the shared display storage.
6. The startup/shutdown owner retains the existing display buffers until
   the terminal flag and all other display consumers (including USB) have
   quiesced. It may then call `display_teardown()`. Native GT911 publication
   accesses only its local coordinates and the native queue, whose static
   lifetime survives the owner's exit. No concurrent native/legacy panel
   restart or direct LVGL call is supported.

The existing `main.c` and native platform gate are unchanged. The future
native entry point will perform the sequence above and report the required
checks to M1-011E. No OTA calls occur from the UI task.

The native-only LVGL profile replaces the inherited infinite assertion loop
with `abort();` and keeps null and malloc assertions enabled. ESP-IDF's
recorded panic policy prints and reboots. The pinned LVGL sources include
allocation paths that can leave a partially constructed list, display,
theme or input object; suppressing assertions and returning from these
paths would make cleanup unsafe. Ordinary errors before LVGL construction
(for example task creation, panel initialization) are reported and cleaned
up. Internal assertions, including allocator exhaustion in those engine
paths, are fail-stop. No successful readiness is published after such a
startup assertion. A host process test compiled the actual native profile
and pinned LVGL assertion header and verified that a failed malloc assertion
raises SIGABRT. The actual ESP panic and OTA behavior remain untested on
hardware.

## Reproduction

From the repository root in native Windows PowerShell, using the documented
workspace tools:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/probe_lvgl_esp32.py

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-011f2'
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -Itools/test_esp32_ui -Itulip/esp32s3 `
    tools/test_esp32_ui/test_ui.c tulip/esp32s3/native_ui.c -o "$out/test_ui.exe"
if ($LASTEXITCODE -ne 0) { throw 'UI test compilation failed' }
$cases = @('deadline','zero-deadline','ordering','concurrent','race-stop',
    'overflow','panel-error','display-error','input-error','stop-error',
    'early-stop','task-create-error','touch-error')
foreach ($case in $cases) {
    & "$out/test_ui.exe" $case
    if ($LASTEXITCODE -ne 0) { throw "UI test failed: $case" }
}
$profile = (Resolve-Path tulip/esp32s3/native_lvgl_conf.h).Path.Replace('\','/')
gcc -std=c11 -O0 -g -Wall -Wextra -Werror -DESP_PLATFORM -DMODULA_NATIVE_LVGL `
    "-DLV_CONF_PATH=$profile" -Itulip/esp32s3/build/config `
    -I.idf/esp-idf-v5.4.1/components/esp_common/include `
    -Ilv_binding_micropython_tulip/lvgl/src `
    tools/test_esp32_ui/test_assert.c -o "$out/test_assert.exe"
if ($LASTEXITCODE -ne 0) { throw 'Assertion test compilation failed' }
& "$out/test_assert.exe"
if ($LASTEXITCODE -ne 73) { throw 'Expected SIGABRT' }
```

The focused tests use actual Windows host threads and condition variables
for task notification and mutex behavior with narrow LVGL/panel mocks.
Each scenario runs in a separate process, matching the boot-lifetime owner.
The assertion test uses the actual pinned assertion header/profile with a
log-function stand-in and a signal handler that exits with code 73 on
SIGABRT. The native compile probe extends M1-011F1 to include the runtime,
GT911 wrapper and both pinned touch driver implementation files. Compiler
flags/profile, GCC prerequisites, object sizes and Xtensa undefined symbols
are stored under `tulip/esp32s3/build/m1-011f2/native/`.

## Validation

| Check | Result |
| --- | --- |
| Owner and lifecycle | Passed duplicate owner rejection, normal and pre-start stop, stopped-state publication rejection, panel/display/input creation failures, display-task creation failure, touch initialization failure report, failed LCD deletion and release flag. The mocks assert all LVGL calls occur on the owner. |
| Notifications | Passed 25 ms deadline timeout, zero-delay one-tick wait, indefinite idle wait and early input notification, notification pending before the wait, and stop wakeup. |
| Touch | Passed rapid ordered press/movement/release and second tap, duplicate suppression, two concurrent writers preserving per-writer FIFO order, publication racing shutdown and bounded queue overflow. |
| Host UI harness | 13/13 cases passed. Explicit allocation assertion test passed (SIGABRT). These tests exercise the runtime logic with real host synchronization; driver timing and the actual target scheduler were not executed. |
| ESP32-S3 compile | Passed 285 LVGL engine sources, one native allocator and ten display/runtime sources. The same configuration is used for all 296 objects. GCC prerequisite checks and Xtensa undefined-symbol checks passed without MicroPython dependencies. |
| Legacy TULIP4_R11 | Passed with the existing documented local build script. Legacy initialization and scheduling are selected by the unchanged legacy build configuration. |
| Windows Debug/seven smoke tests | Conditional validation unnecessary. The common LVGL configuration, shared production sources and Windows build rules are unchanged. The focused host tests ran on Windows. |
| `git diff --check` | Passed. |

The probe generated 296 compiler prerequisite files with 979 unique paths.
The native runtime references only the existing shared display and clock
functions, LVGL, the native panel functions and FreeRTOS mutex/notification
APIs. The GT911 wrapper references the existing touch, I2C, GPIO and time
functions, FreeRTOS and the native UI publication functions. Neither object
has a MicroPython runtime or scheduler reference. The native
`lv_display.o` has an undefined `abort` reference, consistent with the
recorded profile macros retaining both null and allocation assertions.
Xtensa `size` reports 1,919 bytes text/rodata and 332 bytes BSS for
`native_ui.o`, including the 192-byte FIFO and 92-byte static mutex.
The probe has no separate UI stack allocation. These are relocatable object
sizes; final placement, retention and stack/heap use require native linkage
and runtime measurements. The legacy ELF retains `mp_lv_init_gc`,
`mp_lv_roots`, `tulip_frame_isr` and `send_touch_to_micropython`, and
contains no `native_ui_*` definitions.

The legacy image was built with project version
`tulip-windows-baseline-42-gfd493d37-dirty`. Firmware SHA-256
`e418bfc11371b349b26ae701c70f43146a8f278742decf156967ed29da7e2853`.
Generated SDK configuration SHA-256
`83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
The image is 3,168,400 bytes (0x305890), leaving 567,152 bytes
(0x8a770, 15%) in the 3,735,552-byte application partition.
The build and host logs are in `tulip/esp32s3/build/m1-011f2/`.

## Remaining activation prerequisites

The isolated native compilation does not link or run a native firmware.
Existing shared framebuffer and draw-buffer sizes, LCD timing, DMA settings
and PSRAM allocation policy are retained. Native LVGL peak heap consumption,
fragmentation, internal DMA headroom and the 4 KiB display-task stack with
real widget rendering must be measured. The new owner is on the existing
display core alongside audio and GT911; measure handler duration, input
backlog/latency, LCD scanout and audio deadlines under representative stress
before activation. Validate native startup, touch timeout/release, I2C
fallback, repeated failure/cleanup and shutdown on hardware, including the
SDK callback quiescence and any other users of the compositor. The pinned
GT911 driver early-return cleanup and native LVGL fail-stop behavior require
review and runtime validation. No speculative task, allocator or display
optimizations were introduced.

The [technical debt register](TECHNICAL_DEBT.md), [M1-011F1
memory evidence](M1_011F1_RESULTS.md), [M1-011E startup
gate](M1_011E_RESULTS.md) and [execution model](architecture/EXECUTION_MODEL.md)
record the relevant activation constraints.

No device was flashed and no hardware startup, physical touch, actual
allocation consumption or audio/display timing claim is made.

## Focused final review — GT911 polling

The native initialization path already enables polling. In
`run_gt911()`, `touchscreen_ok` is initialized to 1 before either
initialization attempt. The native branch returns after two failed attempts,
and successful initialization reaches the polling loop with the flag still
set. No production source change was required.

The additional [GT911 wrapper regression](../tools/test_esp32_ui/test_gt911.c)
executes the actual `run_gt911()` source with mocked controller, I2C,
task and native UI APIs. It checks the controller read and coordinate calls,
calibrated press/release publication, initialization status and resource
cleanup. Its mock UI stops after two polling delays regardless of the read
count, so disabling the polling guard fails the success cases.

| Focused scenario | Result |
| --- | --- |
| Primary GT911 initialization | Passed, two controller reads and two ordered press/release publications |
| Primary failure, alternate address success | Passed, two controller reads and two ordered publications |
| Both initialization attempts fail | Passed, no controller reads or publications |
| Existing native UI ordering and touch-error cases | Passed |
| Native and legacy GT911 ESP32-S3 object compilation | Passed; both reference the controller read/coordinate APIs. Native references the native publication API, legacy references the MicroPython publication API. |

Run the additional host test from the repository root after the R11 SDK
configuration has been generated:

```powershell
$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-011f2'
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -DMODULA_NATIVE_LVGL -DMAKERFABS -DTULIP4_R11 `
    -Itools/test_esp32_ui -Itulip/esp32s3 -Itulip/esp32s3/build/config `
    tools/test_esp32_ui/test_gt911.c tulip/esp32s3/gt911_touchscreen.c `
    -o "$out/test_gt911.exe"
if ($LASTEXITCODE -ne 0) { throw 'GT911 test compilation failed' }
foreach ($case in @('primary','fallback','failure')) {
    & "$out/test_gt911.exe" $case
    if ($LASTEXITCODE -ne 0) { throw "GT911 test failed: $case" }
}
```

For the focused target compilation, only the GT911 translation unit was
recompiled using the recorded native probe and legacy R11 compiler command
lines. The commands, prerequisites and symbols are in
`tulip/esp32s3/build/m1-011f2/final-review/`. Full firmware and Windows
smoke builds were outside this final review. Controller communication on
physical hardware remains unvalidated.

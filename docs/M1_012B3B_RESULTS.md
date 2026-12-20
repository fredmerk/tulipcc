# M1-012B3B — Checked ESP32 AMY I2S startup and cooperative shutdown

**Status — AMY backend lifecycle implemented, host validated and compiled for
both TULIP4_R11 profiles. Pending human review.** Native audio activation
remains deferred to B3C. The pinned ESP-IDF internal allocation failure paths
described below remain a prerequisite for fully checked target startup.

## Identity and scope

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3b-amy-i2s-lifecycle` |
| Git SHA | `21386490d9703f7cd3c521b1787ce684842e5706` |
| Worktree | Dirty with this milestone, pre-existing MicroPython changes and local VS Code settings |
| Target | Native and legacy `TULIP4_R11` / `esp32s3`, Windows Debug and ESP host mocks |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| Windows compiler | Workspace w64devkit GCC 15.2.0 |
| AMY | 1.2.220 (`a3bd14b6c6594ac01ee075e30e07c511bb89c471`) |
| MicroPython / LittleFS | `82e69df33e379bf491bea647e217d6d56c5b8090` |

The [B3 review](M1_012B3_RESULTS.md), [B3A checked core](M1_012B3A_RESULTS.md),
[execution model](architecture/EXECUTION_MODEL.md) and
[technical debt register](TECHNICAL_DEBT.md) establish the two-core render
ownership and resource-lifetime prerequisites. B3B covers the existing
ESP I2S backend and its fill and secondary render tasks.

## Patch preparation

The new [versioned patch](../tools/amy_esp_i2s_a3bd14b.patch) has canonical
SHA-256 `9113da782af0b4cabb94e8b1dd5d90d2ca9ca670018eb458d3998cf95da0effd`.
The existing [preparation script](../tools/prepare_amy_core.py) checks the AMY
HEAD and all 57 original source/header Git blobs. It checks and applies the
B3A diff followed by the B3B diff to a temporary local source tree. Unified
diff bytes are normalized to LF before applying to canonical source bytes.
This corrects patch application after a normal Windows CRLF checkout of the
committed B3A patch.

The B3A canonical patch SHA-256 remains
`cdfdf33bcdb5c0b382bf97646f0e3ca7c9ad4bbb00d2a1edcc1b3d2169c0c573`.
Two independent preparations and the actual native, legacy, Windows Debug
and host mock source trees matched byte-for-byte. Relative to prepared B3A,
exactly three AMY files change.

| File | Patch scope |
| --- | --- |
| `i2s.c` | Checked ESP channel acquisition and release, first-block readiness, render admission and completion, finite I/O waits, cooperative task acknowledgement and bounded owner stop |
| `api.c` | Checked audio-only ESP owner API, guarded core release, legacy startup and shutdown error propagation, NULL handling for failed ESP update |
| `amy.h` | ESP lifecycle entry points, result codes and contract declarations |

Both ESP-IDF build profiles and the Windows Makefile depend on the new
patch. Native linker retention includes the three new audio owner entry
points. The two AMY patches operate on build-local copies, preserving the
submodule tree, dependency pin, license files and source attribution.

## Backend contract

The single serialized startup owner will use the following APIs in B3C.

| API | Result and ownership |
| --- | --- |
| `amy_esp_audio_start(config)` | Acquires B3A checked core and the I2S backend. Requires background I2S, MIDI NONE and inactive file/MIDI hooks. Returns AMY_OK only after a rendered block has been fully submitted. |
| `amy_esp_audio_status()` | AMY_OK while the first-submission-ready backend remains active. Returns the first detected backend error, or NOT_READY before readiness and after successful stop. |
| `amy_esp_audio_stop()` | Requests cooperative stop, confirms both audio task lifetimes, releases backend resources, then releases the checked core. Returns failure with retained ownership if quiescence or driver cleanup cannot be confirmed. Retry stop when the fault is recoverable. |
| `amy_start_with_core_check(config)`, `amy_stop_checked()` | Legacy ESP owner path with checked core/backend results. The original void `amy_start()`, `amy_stop()` and platform entry points remain available. |

The legacy ESP connector reports the startup result to its caller.
The legacy successful startup still performs its configured MIDI and
default-sound sequence after backend acquisition. Legacy MIDI teardown
retains the existing driver contract and needs independent producer
quiescence work in B4. The audio-only owner does not start MIDI, register
transfer/file hooks, create instruments or run the startup bleep.
The native B2 application still initializes platform, storage, display and
touch, then parks.

### Acquisition and readiness

The owner checks `i2s_new_channel()`, standard-mode initialization and
channel enable for each acquired TX/RX handle. IDF can publish a TX handle
before a subsequent RX registration failure, so the returned non-NULL
handles are tracked even on failure. Successful enables have separate
ownership flags. The existing render completion semaphore and each pinned
task creation are checked before the producer can dispatch work.

The fill task performs delta execution, both halves of rendering and the
mix under the original render lock. The secondary worker remains inside
that ownership interval. The fill task releases the lock before I2S
submission. It marks readiness after the complete block write returns
success, including verification of the actual byte count. A short read,
short write, driver error or expired render join records the first error
and requests stop. The owner receives startup errors and can query a
runtime failure. Full submission demonstrates driver acceptance, with
physical playback still requiring hardware validation.

The existing R11 profile is preserved.

| Configuration | Retained value |
| --- | --- |
| Sample rate and block | 44,100 Hz, 256 frames |
| I2S | Master, 32-bit stereo Philips slots, six 256-frame DMA descriptors |
| Pins | LRCLK 2, BCLK 8, DOUT 5, DIN/MCLK unused on R11 |
| Secondary render task | Core 0, priority 24, 12 KiB stack |
| Fill task | Core 1, priority 24, 16 KiB stack |
| RAM capabilities | Existing TULIP allocation caps, aligned blocks and static 2,048-byte I2S conversion buffer |

No extra production task, semaphore per block or per-block allocation is
introduced. Normal audio pacing uses the DMA wait, the existing worker
notification and its dedicated binary completion semaphore. Only the
control owner checks status during startup and shutdown.

### Cooperative shutdown

An atomic admission state orders the stop request against a new render
dispatch or I2S operation. Work admitted before stop may complete.
Subsequent dispatches are rejected. The fill task checks stop across
read, render and write boundaries, and acknowledges only after its last
engine, driver and notification access. Non-I2S legacy caller-paced waits
are woken explicitly on stop.

The existing secondary worker stays available until the fill dispatcher is
parked, so an outstanding notification and render completion can finish.
The owner then requests worker exit. Each task publishes its final
acknowledgement and suspends itself. The owner requires both the
acknowledgement and `eTaskGetState() == eSuspended`, keeping each handle
valid for outstanding notifications. The pinned IDF task-state
implementation checks whether a task is currently running before reporting
its suspended state. Only after both tasks meet this condition does the
owner delete the suspended task objects and the completion semaphore.
It then disables and deletes the driver channels, clears backend ownership
and permits checked core teardown.

| Deadline | Policy |
| --- | --- |
| I2S read/write | 100 ms driver timeout in the SDK's millisecond units |
| Secondary render join | 100 ms before backend failure and stop request |
| First-block readiness | 500 ms after fill task creation, followed by bounded cleanup on failure |
| Cooperative stop | Shared 1,000 ms deadline for fill, admitted work and secondary-worker quiescence |

If a dispatched worker misses its completion deadline, the fill task keeps
the render lock and outstanding ownership until the real completion
arrives. Fault-path waits are bounded individually. The separate owner
deadline can expire and report failure while the work remains retained.
The next stop can finish cleanup if the worker, driver or acknowledgement
recovers. A stop originating from an audio task is rejected.
The control owner must be scheduled for these deadlines to apply.

The pinned driver disable routine internally uses indefinite synchronization.
The checked path calls it only after successful enable and returned
read/write operations, with no remaining audio consumers. IDF normally
returns the access semaphore before the I/O API returns. Failed disable
or delete retains that channel and the core. Unexpected internal SDK
failures require target evidence, as detailed below.

Legacy synchronous I2S and caller-paced non-I2S success paths are retained
and exercised by the host tests. A synchronous caller owns its update
context and only reports I2S readiness after a render/write. The bounded
independent stop-owner guarantee applies to the background I2S profile.
Legacy parser/MIDI producers still require serialized ownership before
core teardown and restart.

## Pinned SDK failure boundary

Source review found two internal failures in the installed, pinned
ESP-IDF v5.4.1 driver used by R11.

- `components/esp_driver_i2s/i2s_common.c`, lines 456–528.
  `i2s_alloc_dma_desc()` checks the descriptor-array allocation, then
  allocates `handle->dma.bufs` at line 495 and indexes it at line 506
  without checking the array for NULL. Its error cleanup also indexes
  that array at line 463. Exhausting this particular allocation can fault
  inside the SDK before the AMY call returns an error.
- `components/esp_driver_i2s/i2s_std.c`, lines 207–270.
  Standard-mode initialization takes the channel mutex. With
  `CONFIG_PM_ENABLE=1` on R11, the direct return-on-error at line 255
  bypasses the common unlock path at line 265 if
  `esp_pm_lock_create()` fails. The PM implementation allocates its
  lock structure and can return ESP_ERR_NO_MEM. The public I2S API cannot
  distinguish this failure from earlier configuration allocation failures.

AMY therefore retains a channel on ambiguous configuration ESP_ERR_NO_MEM
with power management enabled, reports AMY_ESP_ERR_DRIVER_STATE from cleanup
and retains the core. This prevents deletion of a potentially owned driver
mutex or an indefinite wait on it. The isolated mock validates this
conservative retention result. The driver state requires external recovery
and reviewed remediation before retry. An internal SDK NULL dereference
cannot be recovered by checking an API result in AMY.

Fully checked allocation-failure startup on the target requires review of
these SDK defects, a targeted correction or equivalent proven recovery, and
target fault-injection evidence. The SDK source and configuration have
been preserved for this milestone.

## Host and mock validation

[test_esp32_amy.py](../tools/test_esp32_amy.py) prepares the same patch
chain and compiles the actual patched ESP branches of `api.c` and
`i2s.c` against the [concurrent Windows RTOS and I2S mocks](../tools/test_esp32_amy/test_backend.c).
The test uses real concurrent host threads, notification and semaphore
objects, a mocked driver and core allocation leaves, and the real
B3A/B3B lifecycle functions from `api.c`. Mock assertions verify that
handles remain valid, the two render halves complete before mixing, and
driver, semaphore and core release occur only after consumers stop.

| Focused test | Result |
| --- | --- |
| Channel acquisition | TX and partial RX allocation failures, TX/RX configuration failures, TX/RX enable failures all reported and cleaned up |
| Semaphore and task acquisition | Binary semaphore, secondary render task and fill task failure all reported and cleaned up |
| First block I/O | Read/write error and short read/write reported and cleaned up. All 13 acquisition and first-block failures followed by a successful restart |
| True readiness | Status stays NOT_READY while the first rendered I2S write is pending, then becomes ready |
| Normal in-flight stop | Secondary render and I2S write each completed before release, with no new render dispatch |
| Timeout retention | Stalled render and write, missing render completion and missing worker exit notification retained the consumer resources, followed by successful stop retry |
| Task acknowledgement | Delayed suspension after either final acknowledgement prevented premature task deletion. Both fill and worker retry cases passed |
| Startup timeout | Driver remained in flight past startup and stop deadlines. Core/channels/tasks retained until the driver returned and stop was retried |
| Runtime I/O failure | Short write revoked readiness and retained the core until owner stop |
| Driver release failures | Disable and deletion errors retained the affected channel and core, then released on a successful retry |
| Owner and legacy compatibility | Self-stop/core release rejected from render task, invalid native ownership/MIDI/file configurations rejected, repeated startup/stop and synchronous I2S and non-I2S success modes passed |
| SDK configuration OOM | Isolated process verified ambiguous PM allocation failure retains channel and core |

The mock executes the ESP backend source and checks firmware configuration
values at each driver/task acquisition. Windows RTOS mocks approximate
the scheduling and handle transitions. The real IDF driver, cross-core
scheduler and capability-specific allocator remain target execution checks.
The final run passed 254 explicit consumer-quiescence assertions in
addition to the isolated retained SDK configuration OOM case.

The production Windows Debug build also ran the actual B3A
[core and Juno test](../tools/test_amy_core.py). All 142 allocation failure
cases and four mutex failure cases passed with successful retry. Juno
activated six voices with 36 oscillator assignments and completely cleaned
up the restricted 30-oscillator attempt. All seven Windows smoke tests
passed using playback index 1 (USB_AUDIO_6950) and capture index 0 (Discrete
4 Recording 3/4).

## Target compilation and linkage

Both documented TULIP4_R11 firmware builds passed. Native compiler
dependencies, linker rule, archive, map and ELF inspection identify the
two reused LittleFS C sources and their headers as the only MicroPython
tree inputs. All 19 shared hardware-profile AMY object disassemblies match
between the native and legacy builds. The native entry point retains its
B2 startup sequence and the checked backend symbols are linked for B3C.

| TULIP4_R11 image | Bytes | Free bytes in 3,735,552-byte app partition | Headroom |
| --- | ---: | ---: | ---: |
| Native | 1,199,696 | 2,535,856 | 67.88% |
| Legacy | 3,171,056 | 564,496 | 15.11% |

The native ELF contains 11,324 bytes of `.dram0.data`, 12,688 bytes of
`.dram0.bss`, 69,511 bytes of `.iram0.text`, 463,860 bytes of
`.flash.text` and 653,576 bytes of `.flash.rodata`. These static
sizes do not establish dynamic heap availability or real-time performance.
The SDK configuration and partition hashes match B3A.
Both project descriptions report
`tulip-windows-baseline-48-g21386490-dirty`.
The component lock SHA-256 remains
`5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.
The partition table SHA-256 remains
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.

## Reproduction and review

Run from the repository root with the documented workspace toolchains.

```powershell
python tools/test_esp32_amy.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python tools/test_amy_core.py
$env:M0_PLAYBACK_DEVICE = '1'
$env:M0_CAPTURE_DEVICE = '0'
python tools/test_windows.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
git diff --check
```

Choose the playback and capture indices according to the enumerated devices
on the validation host. Evidence is retained under
`tulip/esp32s3/build/m1-012b3b/`, including `backend-tests.log`, both target
build logs, Windows build/core/smoke logs, patch reproducibility manifest
and linker/ELF inspection records. AMY HEAD and its source worktree were
verified unchanged. The pre-existing MicroPython modifications and VS Code
settings retain their recorded byte hashes. `git diff --check` passed.

Hardware execution, including actual task scheduling and mutex/I2S resource
failure injection, remains pending. B3C requires reviewed SDK allocation
failure handling, checked target backend startup, confirmed task quiescence
and the existing module lifecycle. B4 retains external MIDI ownership work.
File operations and OTA confirmation remain deferred. All changes are local
for human review.

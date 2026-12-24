# M1-012B3C-1c — Standalone R11 audio validation preparation

**Historical result — standalone image built and inspected offline.**
The B3B2 evidence has since been [independently reconciled](M1_012B3B2_RESULTS.md#independent-raw-evidence-reconciliation--m1-012b3c-2a)
in B3C-2a. The [standalone run](M1_012B3C2B_RESULTS.md) and [integrated
consolidation](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review)
record subsequent execution and the gates still open. The production native
audio default is OFF.

## Identity and scope

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3c-native-audio-integration` |
| B3C-1b committed baseline | `58de67abfbec40989f4e5a727948e305fbda3a49` |
| Worktree | Dirty with the standalone test project, this documentation and pre-existing untracked `.vscode/settings.json` |
| Target | `TULIP4_R11` / `esp32s3` |
| Workspace | `C:\WORSPACE\tulipcc` |
| ESP-IDF / toolchain | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`), Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`), CPython 3.11.9 |
| AMY / MicroPython pins | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` / `82e69df33e379bf491bea647e217d6d56c5b8090` |

The new [standalone project](../tools/test_esp32_amy_target/CMakeLists.txt)
reuses the B3B2 R11 SDK profile, verified I2S component override, existing
AMY source preparation and the native engine's Tulip per-source build
definitions. It links the real checked backend, native owner service and
shared Juno module. The entry point has no display, filesystem, external
MIDI, USB host or OTA startup. There are no production source, dependency
pin or product build changes. Test-only linker wrappers adapt selected
fault cases from the existing B3A/B3B/B3C-1a host suite and B3B2 target
test. The full validated regression matrix was not repeated.

The final profile uses the production performance optimization and R11
flash/PSRAM/clock configuration, with assertions enabled and panic print
and halt selected for the test. In particular a failed test should leave
a visible panic, rather than automatically re-running the image. The
hardware procedure still treats any reset, watchdog or panic as failure.

## Target test and pass criteria

[test_audio.c](../tools/test_esp32_amy_target/main/test_audio.c) runs once
from the main task. Every selected injection must be consumed exactly once.
All assertions must pass in one boot, and the final exact `PASS` marker
must appear. The expected injected SDK errors are listed below. No test
callbacks print, allocate dynamic instrumentation memory or perform file I/O.
The fault notifier sets a task notification bit and records a cause and
timestamp. The render stall uses a statically allocated semaphore with a
2.5 s maximum wait and blocks only the injected worker. Normal measurement
adds two timer reads around each I2S write and each half-render and updates
fixed-size 32-bit counters. The owner prints results. During the note test
only, the writer checks for a nonzero sample until it observes one.

| Case | Required result |
| --- | --- |
| Public SDK standard-mode initialization, DMA pointer tables 1 and 2 | Inject allocation OOM at each of the two table allocations, return `ESP_ERR_NO_MEM`, clear both tables and buffer size, keep registered channel state and release its mutex within 100 ms. Delete channel and initialize/delete a new channel successfully. |
| Public SDK initialization, PM lock | Return `ESP_ERR_NO_MEM`, leave the PM lock absent and channel registered, allow bounded mutex acquisition, then delete and initialize/delete a new channel. |
| First successful audio block | A test-local 25 ms hold before the first real driver write must observe `AMY_ESP_ERR_NOT_READY`; successful startup within 2 s requires a complete 2,048-byte I2S submission, `AMY_OK` status, both tasks and the running TX channel. Check actual channel clock, slot, GPIO and DMA configuration. |
| Checked core allocation faults | Fail allocation 1 and 3 among the owner PSRAM `heap_caps_malloc` calls. Return `AMY_CORE_ERR_ALLOC` with neither backend nor core owned. Start and stop successfully after each. |
| Backend acquisition faults | Fail TX acquisition (`ESP_ERR_NO_MEM`), channel enable (`ESP_ERR_INVALID_STATE`) and fill-task creation (`AMY_ESP_ERR_TASK`). Release all acquired resources and restart. The fill-task creation failure must retire the existing suspended render worker. |
| First submission short write | Return `AMY_ESP_ERR_IO`, send exactly one audio-task notification and release both suspended tasks and the core. Subsequent startup and stop must succeed. |
| Cooperative stop | Stop returns `AMY_OK` in under 1.2 s. The owner must observe `eSuspended` at both audio-task deletions, handles and platform ownership are cleared, core pin reports not ready and repeated stop succeeds. |
| Runtime short write | Run at least 16 successful submissions during the 200 ms observation window. A short write revokes readiness and wakes the owner within the 1 s notification wait with `AMY_ESP_ERR_IO`; one notification, no further submissions after the fault, retained core until stop, then confirmed release and preserved fault cause. |
| Juno runtime stall, retained shutdown and recovery | Activate the real six-voice instrument, submit nonzero data from a low-velocity note, stall the secondary renderer and receive the render timeout. Native recovery must return `AMY_ESP_ERR_TIMEOUT` in 1.0–1.8 s, retain the same two task handles and TX channel and refuse core deinit or another start. No task may be deleted while the gate is held. Release the gate, recover to an active Juno and a new submitted block, retain the original runtime cause and stop both replacement tasks. |
| Heap cleanup | After direct and module warm-up, wait 100 ms for task cleanup. After the startup fault group, runtime fault and Juno recovery, heap integrity must pass. Neither internal 8-bit, internal DMA nor PSRAM free space may be more than 1,024 bytes below the warm baseline (cumulative comparison). Record the actual values. |
| Terminal AMY ambiguous driver OOM | Final case injects PM lock OOM during native startup. AMY must return `AMY_ESP_ERR_DRIVER_STATE`, retain the core and TX channel, have no audio tasks, reject another start and return terminal from recovery. Heap integrity must pass. This case intentionally leaves resources owned with the channel never enabled. Park the owner and return to ROM download mode for restoration. |

The test reports `READY` startup time, `STOP` elapsed time, successful
submission count, maximum write time, maximum interval between submissions,
maximum half-render time on each core, runtime fault and notification wake
time, and the retained native release duration, all in microseconds. `HEAP`
lines contain free, largest free block and minimum free bytes for internal
8-bit, internal DMA-capable and PSRAM heaps. Internal and DMA capabilities
overlap, so these values must not be added together. Minimum free is since
boot. Per-core render times exclude the intentional gate wait. Recovery and
startup delays can affect maxima; the 200 ms normal observation is a smoke
test, and these measurements do not qualify the production render deadline.
Numerical target values are recorded in [B3C-2b](M1_012B3C2B_RESULTS.md#measured-timing-and-heap).

### Limits of this test

The test proves driver submission through a real `i2s_channel_write` result
when run on target. It checks the driver's DMA auto-clear configuration and
holds a faulted channel enabled during the Juno render stall, providing a
window to observe silence on the I2S pins. An external capture is required
to confirm waveform, sample rate, timing and silence after queued blocks
drain. Interrupt-time clear cost requires separate target timing evidence.
The standalone test has no representative UI, display scanout or storage
load, and its assertions and instrumentation alter execution time. The
heap threshold is a deliberately small smoke-test tolerance selected for
this isolated image, and any unexplained loss requires investigation.
Actual integrated image validation, overload behavior and all required
B3C-2 timing and memory evidence remain open. B3B2 raw evidence review is
recorded in B3C-2a and incorporated in the later conditional development acceptance.

## Offline build and inspection

The build uses a new ignored directory, `tulip/esp32s3/build/m1-012b3c1c/`.
The initial debug-profile image was built successfully after adding the
connector's existing IDF driver dependency. The review candidate is the
separate performance-profile image `r11-perf/amy_r11_audio_test.bin`.

For future reproduction, from the repository root in a native Windows
PowerShell process launched with `-NoProfile -ExecutionPolicy Bypass`.
The activation script changes the current directory to `tulip/esp32s3`,
so the paths below are resolved from the repository root beforehand. The
existing reviewed `.bin` and `.elf` are available and require no rebuild
for the next hardware session.

```powershell
$Repo = (Resolve-Path .).Path
$testRoot = (Resolve-Path (Join-Path $Repo 'tools/test_esp32_amy_target')).Path.Replace('\','/')
$profile = (Resolve-Path (Join-Path $Repo 'tools/test_idf_i2s_target/sdkconfig.r11-validation')).Path.Replace('\','/')
$buildRoot = Join-Path $Repo 'tulip/esp32s3/build/m1-012b3c1c/r11-perf'
. (Join-Path $Repo '.vscode/Enter-TulipIdf.ps1')
$defaults = "$profile;$testRoot/sdkconfig.defaults"
& $tulipPython (Join-Path $env:IDF_PATH 'tools/idf.py') -C $testRoot `
    -B $buildRoot -D "SDKCONFIG_DEFAULTS=$defaults" build
if ($LASTEXITCODE -ne 0) { throw 'Standalone audio build failed' }
```

### Review candidate and inspection results

| Property | Result |
| --- | --- |
| App bytes | 963,216 (`0xeb290`) |
| App SHA-256 | `89286d9f2e4a35e95348e1f39196b6d19ef6580d076d8dc30f1d431143fde140` |
| ELF SHA-256 | `76fdc5640a02db4324043d253cfc2043d46734272d9b1dad686ffe8f0ae1db79` |
| Generated `sdkconfig.h` SHA-256 | `3d0b2c0ac59697126a601a1a7767cb2fbc270ffdac00785cb1bf237fad9fac93` |
| Project / embedded version | `amy_r11_audio_test` / `tulip-windows-baseline-55-g58de` |
| Chip / revisions | ESP32-S3 (ID 9), chip 0.0–0.99, eFuse block 0.0–1.99 |
| Image header / runtime profile | 32 MiB DOUT 80 MHz header, OPI/DTR 120 MHz flash and octal 120 MHz PSRAM with instruction/rodata fetch, 240 MHz CPU, 1 kHz RTOS tick |
| SDK / secure version / MMU | v5.4.1 / 0 / 64 KiB |
| Checksum / validation hash | Valid, pinned esptool 4.14.0 |
| Standalone app partition | 1 MiB, image fits with 85,360 bytes free |
| Product app partition | 3,735,552 bytes, image fits with 2,772,336 bytes free |
| Erase-sector-aligned write footprint | `0xec000` (966,656 bytes) including original sector tail |
| Candidate app-only ranges | OTA 0 `[0x10000, 0xfc000)`; OTA 1 `[0x3a0000, 0x48c000)` |

The build used the production `-O2` profile for the engine, both patched
I2S implementation files and the real Juno module. Compile inputs point
to the build-local prepared AMY and I2S trees. The final ELF disassembly
confirms the core-allocation wrapper at all three initial `global_init`
calls, the two table allocator calls in `i2s_alloc_dma_desc`, PM injection
in `i2s_channel_init_std_mode`, channel acquisition and enable in
`esp32_setup_i2s`, task creation in `amy_esp_platform_start`, deletion in
`amy_esp_platform_stop`, render gate in `esp_render_task` and write injection
in `amy_i2s_write`. All nine wrappers are linked. The real Juno descriptor,
native service and checked AMY entry points are present in the ELF.
All 57 prepared AMY files and 55 prepared I2S component files compared
byte-for-byte with the existing native build-local copies.
The existing Windows CMake IDF-path escape warnings remain, with no C
warnings or errors in the final build. Relative to production, assertions
and idle-task watchdog checks are enabled and panic handling is print and
halt. Other compared CPU, flash, PSRAM, cache, I2S, PM, RTOS and console
definitions match. Wi-Fi/LwIP PSRAM allocation has no use here.

The existing B3B2 planner accepted the exact candidate image and known
product bootloader/table with synthetic matching 32 MiB backups for both
OTA slots. For each slot, it validated image checksum/digest and mapped
segment alignment, preserved the sector tail, accepted the expected
written state and outside range, rejected a modified system-filesystem
byte, and accepted exact restored bytes. This exercised only the new
candidate's offline compatibility and restoration path.

Evidence in the milestone directory includes `r11-perf-build.log`,
`image-info.txt`, `symbols.txt`, `disassembly.txt`,
`call-site-inspection.txt`, `verify-candidate-plan.py` and
`offline-candidate-plan.log`, plus `source-identities.txt` with the test
source hashes and prepared-source comparison. The original B3B2 test and hardware evidence
directories are preserved. Both known product bootloaders and the product
partition binaries still match their planner identities. The native
production `modula.bin` hash remains
`5cf25de0e912167af999ebc25d7c26681c99b4cfb3be6df623893a53cfed285b`,
and the native CMake cache has `MODULA_NATIVE_AUDIO:BOOL=OFF`. The dependency
lock remains `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.
The standalone partition table hash is the same as B3B2's
`7f00b6c042a89b15b0cac534f82ed988caf29278ff5700b0c511eb1b5bb7c820`.
The pinned SDK installation and both submodule pins remain unchanged.

Offline checks passed. The target test cases and printed heap/timing
values remain unexecuted until explicitly authorized device validation.
`git diff --check` and separate whitespace checks of all newly added files
passed.

## Later hardware execution and restoration — explicit approval required

Reuse the [B3B2 reversible procedure](M1_012B3B2_RESULTS.md#hardware-procedure--approval-required)
and unmodified [offline planner](../tools/prepare_i2s_fault_validation.py).
Only the app image is eligible for a write, at the existing active stable
OTA slot chosen by the planner. The test's own bootloader, partition table,
OTA data and full-project flash arguments stay on the host. Use a new local
private backup directory for this run; do not reuse the existing B3B2 dumps.

The B3C-2a procedure review verified that the existing performance-profile
image and ELF match the SHA-256 values above, their app-only ranges fit both
OTA slots and their mapped segments are compatible. The B3B2 installed
bootloader was accepted through a documented, exact, session-specific
exception after the original planner rejected it. If it remains installed,
the unmodified planner will reject that identity again. Recheck the fresh
backup bootloader against the verified references, reproduce the byte-level
compatibility review as needed, and obtain a new explicit session-specific
approval before proceeding with that exact identity. Use a freshly reviewed
session-specific planner invocation with the new backup directory, new
candidate hash and approved exact bootloader hash in that process only.
The saved B3B2 `review_bootloader.py` has the historical session identities
and output locations and serves as review evidence. The general planner
allowlist remains unchanged.

1. Obtain explicit approval for read-only device identification and backups.
   Follow B3B2 step 1, substituting the B3C-1c `Backup`, `Image`, `Expected`
   and `Link` variables below before the commands. Keep its security,
   chip revision, MAC, exact partition/bootloader, stable OTA and matching
   32 MiB backup checks. Inspect the chosen slot and plan. Any incompatible
   result requires review. Present the calculated range and backup hashes
   for approval before writing.
2. With approval for the exact planned app-sector write and its restoration,
   recheck the MAC, security and flash identity as in the actual B3B2
   session. Take a fresh pre-write full-flash baseline using the command
   below and require exact equality with the original backup. Then execute
   B3B2 step 2 (MAC, saved plan and payload hash rechecks, app-only
   write, full flash readback and `written` verification). Require the
   entire outside range, including OTA metadata, unchanged. The test image
   never requests flash writes.
3. Follow the monitored boot below. The prior B3B2 session showed that
   opening a monitor may reset the device even with `--no-reset`.
4. After pass, failure or incomplete output, return to ROM download mode
   and execute B3B2 step 4 using the same MAC and approved plan. Read all
   32 MiB; require `outside` verification, record `written` verification,
   recheck `restore.bin` and restore only the saved app-sector range. Read
   the entire flash again and require `restored` byte equality before any
   normal firmware boot. If bytes outside the range have changed, stop
   for review without normal boot or an automatic full-flash write. Preserve
   both dumps, all readbacks, plan, transcript and test artifacts.

Replace the four corresponding assignments in B3B2 step 1 with the
following values, keeping the existing `New-Item` for the new backup folder
and all other preflight commands. The actual B3B2 session used the stable
115200 transfer rate after the 460800 attempt failed. Allow approximately
51 minutes for each complete 32 MiB read at that rate, based on the earlier
session. The 60-second boot observation limit below applies only to the
application boot and test, with flash transfers outside that interval.

```powershell
$Backup = Join-Path $Root ("tulip/esp32s3/build/m1-012b3c1c/device-" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
$Image = Join-Path $Root 'tulip/esp32s3/build/m1-012b3c1c/r11-perf/amy_r11_audio_test.bin'
$Expected = '89286d9f2e4a35e95348e1f39196b6d19ef6580d076d8dc30f1d431143fde140'
$Link = @('--chip','esp32s3','--port',$Port,'--baud','115200','--before','default_reset','--after','no_reset')
```

Immediately before B3B2 step 2, after re-identification and write approval:

```powershell
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-prewrite-baseline.bin")
& $Py $Planner restored $Backup "$Backup/flash-prewrite-baseline.bin"
if ($LASTEXITCODE -ne 0) { throw 'Live baseline differs from original; stop for review' }
```

After pre-boot verification, use the same confirmed UART0 interface at
115200 with a stable bridge. The installed monitor supports `--save-log`,
so logging starts as the interface opens. Limit open attempts and capture
timestamps. If opening the interface already boots the test, collect that
boot without a second reset. Only if the ROM loader is demonstrably still
running, with no test or product boot observed, manually reset once. If
boot evidence is unclear, stop and restore. Do not send application
commands or change the selected OTA slot.

```powershell
$Elf = Join-Path (Split-Path $Image) 'amy_r11_audio_test.elf'
Push-Location $Backup
try {
    & $Py -m esp_idf_monitor --target esp32s3 --port $Port --baud 115200 `
        --no-reset --disable-address-decoding --save-log --timestamps --open-port-attempts 1 $Elf
} finally { Pop-Location }
```

Use at most **60 s from the monitored boot** to observe the test, with a
progress check at 30 s. The earlier 30-second limit came from the shorter
B3B2 SDK test and is insufficient as a conservative outer deadline for the
full standalone AMY sequence. Eight checked start/stop cycles alone permit
up to 25.6 s (2 s start and 1.2 s stop each). The six failed starts, the
native service warm-up and recovery, two notification waits, retained
release, heap checks, boot and console output add further time. The 60 s
limit is an operator cutoff with margin. A worst-case bound for the complete
sequence has yet to be established. All per-case assertions and timing
criteria remain unchanged. If
there is no final marker by 60 s, treat the run as incomplete and restore
without another test reset. Capture the
SDK banner identifying `amy_r11_audio_test`, `BEGIN M1-012B3C-1c R11 audio
validation (app-only)`, every required case and timing/heap line, and the
last two exact messages from the same boot:

```text
PASS ambiguous driver state retained; reset into ROM for restoration
PASS M1-012B3C-1c ALL CASES (terminal resources intentionally retained)
```

Expected SDK errors at injection points include `create I2S DMA descriptor
array failed`, `create I2S DMA buffer array failed`, `initialize channel
failed while setting slot` and `I2S pm lock create failed`. The terminal
retention is intentional and is the last test. Assertions, panic,
watchdog, unplanned reset, unexpected error, wrong image, missing or
unreliable output, or missing final marker are failure/inconclusive. Exit
the monitor with Ctrl+] and proceed to the approved restoration even when
the test fails. An approved, high-impedance I2S capture during the Juno
test can observe WS at 44.1 kHz, BCLK at 2.8224 MHz and stereo Philips data
on GPIO 5, with output draining to zeros within the six-block ring (about
35 ms after the last submitted data) while the renderer is held. Record
actual capture timing and any limits of correlation to the software trace.

The operator must provide the full transcript, device identity, original
and restored flash hashes and all measured results for human review.
B3C-2a records the independent B3B2 raw evidence reconciliation. B3C-2b
records execution of this standalone candidate and B3C-2c records the later
integrated development validation. Physical I2S and interrupt measurements
remain open. Production audio remains OFF until its activation gate is
approved.

No hardware access, flash, dependency update, commit or push was performed.

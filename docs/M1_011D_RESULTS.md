# M1-011D Native ESP32 AMY file hooks

Validated on 2026-12-19 on branch `modula/m1-011d-native-amy-files`, revision
`8dd50552fb26d7948f76a38dbcccf7652d2749c2`, Modula VERSION `0.0.0-dev`,
with a dirty worktree (local settings and the task changes). This follows
[M1-011C](M1_011C_RESULTS.md), [M1-011G](M1_011G_RESULTS.md), and D-10/D-12
of the [MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md).

## Native adapter

`tulip/esp32s3/native_amy_storage.c` and `native_amy_storage.h` prepare the
five existing `amy_config_t` file hooks through `modula_amy_storage_register()`.
The adapter uses the M1-011C native storage API directly. Its positive
32-bit handles are passed to AMY without translation or a second handle table;
both interfaces consume the same eight slots. The adapter has only two
additional static values, the owner task handle and the most recent error.

Call registration from the long-lived native control task before publishing
the configuration to `amy_start()`. The same task owns the native storage
mounts. Registration binds the task identity, sets only the five file hooks,
and leaves mounting and AMY startup to the caller. Interrupt or other-task
registration is rejected. Every hook checks `xPortInIsrContext()` and
`xTaskGetCurrentTaskHandle()` before accessing storage. Calls from other tasks
or interrupts return the applicable AMY failure result without performing
storage operations or altering the owner's error status. The owner must be
a serialized control context that never executes audio rendering itself.
Registration is a startup operation, with the owner retained for the native
session. No runtime owner migration or task creation is introduced.

The existing boot mounts the `system` partition at `/sys`, the `vfs` partition
at `/user` and initially changes directory to `/user`. The adapter maps
absolute `/sys/<file>` and `/user/<file>` to the corresponding volume. Relative
file names resolve within the user volume, including `./` paths. Exact mount
prefixes are required for absolute paths, and parent (`..`) components are
rejected to prevent a path from resolving on the wrong partition. Application
working-directory changes and cross-mount relative paths must be resolved by
the future host to canonical absolute paths before invoking this interface.
The adapter does not implement a second VFS or change either filesystem layout.

## AMY contract at the recorded pin

`amy/src/amy.h` defines the five callback signatures (lines 1085–1089).
`amy/src/transfer.h` defines `HANDLE_INVALID` as zero. The existing
MicroPython connector returns zero for invalid handles and supplies an absolute
seek offset. The actual pinned AMY callers open files in modes `rb` (PCM),
`wb` (transfer) or `r` (file dump).

| Hook | Native behavior |
| --- | --- |
| Open `uint32_t(char *, const char *)` | Returns the existing positive storage handle, or zero for invalid paths, unsupported modes, missing files, unmounted volumes and resource failure. Supports `r`/`rb`, `w`/`wb` (create/truncate), `a`/`ab` (create/append), `r+`/`r+b`/`rb+` (existing read/write). |
| Read `uint32_t(uint32_t, uint8_t *, uint32_t)` | Returns the actual number of bytes read, including short reads. EOF and failures return zero. |
| Write `uint32_t(uint32_t, uint8_t *, uint32_t)` | Returns the actual number of bytes written. Errors return zero without converting negative errors to huge unsigned counts. |
| Seek `void(uint32_t, uint32_t)` | Absolute offset from the start of the file. Rejects positions beyond `INT32_MAX`; failed seeks report an error and leave ownership of the handle to the caller. |
| Close `void(uint32_t)` | Calls the native close operation and releases its slot even when committing pending writes fails, following the M1-011C contract. |

Zero, stale and out-of-range handles fail through the native storage API.
`modula_amy_storage_last_error()` reports the most recent hook's original
negative storage error, `-EINVAL` for invalid adapter arguments, or zero for
success (including EOF and valid short reads). The accessor returns `-EPERM`
outside the owner task. This per-call status is needed because read/write
cannot distinguish an I/O failure from zero bytes, and seek/close have no
return status. A subsequent successful hook clears the previous error.
Existing AMY call sites cannot observe errors through the new accessor until
the native host explicitly checks it; the adapter does not change AMY's
protocol or error recovery.

The current ESP32 build's `transfer_init()` disassembly is a return-only
function, so it does not replace configured hooks with the POSIX file hooks
on this target. Native registration remains isolated from `run_amy()` and
the other legacy connector startup paths.

## Execution-context analysis

The calling contexts below follow the pinned AMY source and the existing
[execution model](architecture/EXECUTION_MODEL.md). All runtime activation
is deferred in this milestone; the adapter's guard is a fail-closed boundary
for storage calls, not a mechanism for safely running the following AMY
operations from arbitrary contexts.

| Call path | Context and remaining constraint |
| --- | --- |
| `parse.c` `amy_parse_transfer_layer_message` → `pcm_load_file` (`zF`/disk sample) → `wave_parse_header` | On the current MicroPython build the file load is scheduled into the VM; on the M1-011G native parser it executes in the message caller. A successful load creates a file-backed PCM preset with a live handle. Do not enable file-backed PCM. |
| `i2s.c` `esp_fill_audio_buffer_task` → `amy_execute_deltas` → `osc_note_on`/`pcm_mod_trigger` → `pcm_note_on` | The fill task holds the render lock while applying deltas. A file-backed note-on seeks, reads the WAVE header and potentially closes a file. The owner gate rejects this task; the render deadline cannot tolerate synchronous flash I/O. |
| `i2s.c` `esp_render_on_cores` / `esp_render_task` → `amy_render` → `render_pcm` → `fill_sample_from_file` → `wave_read_pcm_frames_s16` | The fill task and second-core render worker can read file blocks while rendering. No sample streaming or buffering is introduced. |
| `pcm_unload_preset`, `pcm_unload_all_presets`, `pcm_deinit` → `fclose_if_file` | Called by sample replacement/unload in the message caller, by `amy_reset_oscs` during delta execution, and by engine teardown. A refused close during render would leave an open storage slot after AMY forgets the handle. File-backed presets must remain disabled and later teardown must run in the owner context after render and producers quiesce. |
| `parse.c` `zT` → `start_receiving_file_transfer`; `amy_add_message_with_sysex_flag` → `parse_transfer_message` | Opens and writes transfer chunks synchronously, closes on completion. The current parser stops the sequencer before attempting to open the file. If the hook refuses or a write fails, AMY may leave the sequencer stopped or the transfer incomplete. Native transfer must remain disabled until the whole protocol has one control owner and failure recovery. |
| `parse.c` `zD` → `amy_dump_file_to_sysex` | Synchronous open/read loop, MIDI output and close in the message caller. A zero read is interpreted as EOF even when storage failed. File dump activation is deferred. |
| `amy_midi.c` `esp_poll_midi` / `usb_host.c` USB MIDI callback → `convert_midi_bytes_to_messages` → `parse_sysex` | The UART task and USB host service can both call the native parser directly. The M1-011G non-`TULIP` branch calls `amy_add_message` in that context, without the old VM deferral. Transfer payload routing through `amy_send_wire_from_sysex`, acknowledgment, parser ownership and timing still need review. |
| `amy_execute_deltas` → `sequencer_check_and_fill` → `sequencer_process_tick` → `amy_play_message` | Scheduled wire messages are parsed in the fill/render context. External MIDI clock calls `sequencer_midi_clock_tick` and can also fire stored messages from MIDI ingress. File-related messages must be kept out of both routes. |

Additional pinned limitations remain relevant. `pcm_load_file()` returns
after a preset allocation failure without closing the opened file, and
`pcm_note_on()` can close a handle after a failed WAVE parse without clearing
the preset's handle. The storage token design prevents a stale handle from
reaching another file, but it cannot recover a lost open handle. Seek and close
errors cannot be conveyed by their AMY callbacks. These constraints reinforce
deferring file-backed PCM, transfer and dump activation. The existing native
host must establish control ownership before enabling these operations. No
AMY source, VM connector, scheduling path, sample streaming or other hook was
modified.

## Reproduction

From the repository root, using native Windows PowerShell and the documented
workspace tools:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/test_esp32_storage/compile_esp32.py --amy-hooks

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-011d'
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -DMODULA_TEST_AMY_STORAGE -DLFS2_MULTIVERSION -DLFS2_NO_MALLOC -DLFS2_NO_DEBUG `
    -Itulip/esp32s3 -Itools/test_esp32_storage -Imicropython/lib/littlefs -Iamy/src `
    tools/test_esp32_storage/test_storage.c tulip/esp32s3/native_storage.c `
    tulip/esp32s3/native_amy_storage.c micropython/lib/littlefs/lfs2.c `
    micropython/lib/littlefs/lfs2_util.c -o "$out/test_storage.exe"
& "$out/test_storage.exe"
```

The existing M1-011C compile probe has an optional `--amy-hooks` build. It
reuses the R11 ESP-IDF component's target flags and adds the SDK driver include
paths from AMY's compile database, plus the pinned AMY headers. No VM defines
or headers are used. The original storage-only probe and harness commands still
work. The extended host harness uses the same disposable NOR images and mock
partition API, and two mock FreeRTOS task identities plus an ISR flag to
exercise the owner guard. It does not create tasks or perform physical flash I/O.

## Executed validation

| Check | Result |
| --- | --- |
| M1-011C storage-only regression | Passed with the original host harness build. |
| AMY path and file modes | Passed distinct system/user files, relative user paths, read/write/append, missing paths, rejected parent components and unsupported modes. |
| Read/write/seek/close semantics | Passed short read and EOF, exact absolute seek, rejected oversized offset, invalid/stale handle and invalid buffer/count checks, I/O errors from reads, writes and close with negative status retained for the owner. |
| Shared handles | Passed with seven direct storage opens plus one AMY open; both interfaces rejected a ninth. Closed token could not access a reused slot. |
| Context ownership | Passed registration from the control task, rejected ISR/non-owner registration, rejected non-owner and ISR open/read/write/seek/close with no partition reads, writes or erases. Owner status, position and handle remained valid. |
| Native ESP32-S3 build | Passed four objects in isolated `libmodula_storage.a`, including `native_amy_storage.o`. |
| Compiler prerequisites and undefined symbols | Passed. 143 unique prerequisites for the adapter, 149 for the archive. The only paths under MicroPython are the four standalone LittleFS sources. The adapter references the five native storage operations, C string functions, `xTaskGetCurrentTaskHandle` and `xPortInIsrContext`; no MicroPython runtime references. |
| Existing TULIP4_R11 firmware | Passed with the documented Windows build wrapper and workspace tool access. Final ELF retains the five `mp_f*_hook` symbols and has no `modula_amy_storage_*` or `modula_storage_*` symbols. |
| `git diff --check` | Passed. |

The host used w64devkit GCC 15.2.0 and CPython 3.11.9. The native adapter and
regression firmware used ESP-IDF 5.4.1 and Xtensa GCC 14.2.0
(`esp-14.2.0_20241119`), with SDK configuration SHA-256
`83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
The adapter object uses 8 bytes of static BSS and has no allocations of its own.
The isolated native archive size is 702,104 bytes (including debug information),
SHA-256 `803eafb76b29debb3765bf4c9acd44e7ce3c22ca02917a927d66efd3a36c6707`.

The regression firmware project description reports
`tulip-windows-baseline-39-g8dd50552`, ESP-IDF `v5.4.1`, target `esp32s3`.
Its Git version string excludes untracked files; full worktree identity is
recorded above. The image size is 3,168,384 bytes (`0x305880`), leaving
567,168 bytes (15%) free in the 3,735,552-byte application partition. SHA-256
`4a256103c46906140b08896de7f3209a89ed42fd8e982cc4953f0acd0535498e`.

Build logs, host results, native prerequisites, compiler commands, undefined
symbols and the isolated archive are under `tulip/esp32s3/build/m1-011d/`.
AMY remains pinned to `a3bd14b6c6594ac01ee075e30e07c511bb89c471` and
MicroPython to `82e69df33e379bf491bea647e217d6d56c5b8090`. The AMY worktree
is clean; existing MicroPython modifications and local VS Code settings were
preserved. Windows product sources and build rules are untouched.

Validation establishes successful object compilation and off-device file-hook
behavior. The existing MicroPython regression firmware is the only linked
firmware. Native firmware link retention, actual RTOS context behavior,
physical filesystem access, audio timing and runtime file-hook activation
remain deferred. No physical storage was accessed, no dependency pins or
partition layout changed, and no flashing, commits or pushes were performed.

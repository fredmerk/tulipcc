# M1-012B3 — Native ESP32-S3 AMY, I2S and Juno-6 startup review

**Status — blocked by the pinned AMY ESP32-S3 startup/shutdown contract.**
The existing B2 firmware remains the native baseline. Audio and instrument
activation are deferred pending a reviewed AMY lifecycle correction. No
production changes or third-party patches were made during this task.

## Identity and scope

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3-native-audio` |
| Git SHA | `6230a559e4a98c4da37f80401083637bb35053c8` |
| Worktree | Dirty (pre-existing MicroPython changes and local VS Code settings, and the milestone documentation) |
| Board / target | `TULIP4_R11` / `esp32s3` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| Host toolchain | Workspace w64devkit GCC 15.2.0 |
| AMY | 1.2.220 (`a3bd14b6c6594ac01ee075e30e07c511bb89c471`) |
| MicroPython / LittleFS tree | `82e69df33e379bf491bea647e217d6d56c5b8090` |
| LVGL | 9.1.1, tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |

The [roadmap](../ROADMAP.md) places AMY/I2S and the shared instrument in B3,
external MIDI ownership in B4 and the complete startup/failure handling in
B5. The existing [execution model](architecture/EXECUTION_MODEL.md) records
the render-task ownership and deadline constraints. The M1-011G profile
preserves the R11 AMY hardware and memory configuration, M1-008C establishes
the guarded shared module lifecycle, M1-012A retains their linked symbols and
M1-012B2 establishes the existing platform/storage/UI startup owner. The
requested B3 boundary requires checked audio startup and an ordered shutdown
that proves render quiescence before releasing resources. The source review
below establishes why that boundary cannot yet be met at the current AMY pin.

## Blocking initialization and shutdown dependencies

### Initialization cannot establish readiness or safely unwind

The existing ESP connector [`run_amy()`](../tulip/shared/amy_connector.c)
(lines 551–617) sets the R11 hardware configuration and calls `amy_start()`.
It can return an error for external CV-map allocation but receives no result
from AMY startup itself. `amy_start()` returns `void`.

| Pinned source | Observed behavior and failure consequence |
| --- | --- |
| [`api.c`](../amy/src/api.c), lines 568–594 | `amy_start()` sets `amy_started` before initialization, ignores the results of `global_init()` and `oscs_init()`, calls `amy_platform_init()` and then `run_midi()`. The flag records an attempted start, not successful acquisition. |
| [`amy.c`](../amy/src/amy.c), lines 608–674 | `global_init()` can return `-1` on bus-table and bus-state allocation failure. The locks are initialized only later. The caller proceeds to oscillator initialization even on that failure. ESP `lock_init()` itself discards mutex allocation failure (lines 152–161 and 197–199). |
| [`amy.c`](../amy/src/amy.c), lines 1523–1578 | `oscs_init()` dereferences allocations without null checks, for example `bzero(synth, ...)` and `bzero(fbl[core][bus], ...)`. Some allocation failures return `-1`, which `amy_start()` discards. Later render tasks can access incomplete state. |
| [`i2s.c`](../amy/src/i2s.c), lines 93–149 | The R11 `esp32_setup_i2s()` calls `i2s_new_channel()`, `i2s_channel_init_std_mode()` and `i2s_channel_enable()` without checking their ESP-IDF results. It returns `AMY_OK` even if a driver call fails. |
| [`i2s.c`](../amy/src/i2s.c), lines 435–469 | `amy_platform_init()` creates the render completion semaphore and both existing pinned tasks without checking the results. It launches the fill task after attempting the worker creation and sets `i2s_is_in_background` regardless of creation success. A missing worker or semaphore can result in invalid handle access or a fill task waiting indefinitely for completion. |
| [`i2s.c`](../amy/src/i2s.c), lines 357–432 and 525–541 | The fill task loops indefinitely. It sets `last_audio_buffer` after mixing and before calling `amy_i2s_write()`. The I2S backend ignores the driver status and logs only a short byte count, then returns a constant `1`. Neither `last_audio_buffer` nor `i2s_is_in_background` demonstrates successful I2S output. |

The optional `amy_external_block_done_hook` is also insufficient for audio
readiness. [`amy.c`](../amy/src/amy.c), lines 2761–2780 and 2807–2818, calls it
from `amy_fill_buffer()` before the final mix and before the I2S write. The
host cannot use it as evidence of successful I2S transfer. On the current
initialization path, a host-side check after `amy_start()` would occur after
the unchecked worker/driver operations have already begun, potentially on
the other core. The retained I2S backend supplies neither a complete checked
acquisition result nor an actual I2S/render startup acknowledgement.

### Shutdown can release live resources

The render ownership contract holds the render mutex while the fill task
executes deltas, dispatches the second-core render, waits for completion and
mixes. The second-core worker renders inside that ownership interval without
taking the mutex independently. The fill task releases the mutex before the
I2S write and performs the overload handler outside the render block.
See `i2s.c`, lines 294–316 and 371–432.

The pinned stop path runs in the following order:

1. `amy_stop()` clears `amy_started`, stops MIDI and calls
   `amy_platform_deinit()` (`api.c`, lines 596–606).
2. `amy_platform_deinit()` calls `esp32_teardown_i2s()` first. That routine
   disables and deletes the TX channel (and RX, if configured) without
   checking the driver results (`i2s.c`, lines 268–274 and 471–483).
3. The same platform deinitializer deletes the render worker and its
   completion semaphore before deleting the fill task. No cooperative stop
   request or completion acknowledgement precedes any of these operations.
4. `amy_stop()` immediately calls `oscs_deinit()` and `global_deinit()`, which
   free mix buffers, oscillator allocations, patches, instruments, delta pool
   and bus storage, and assume the corresponding structures were fully
   initialized (`amy.c`, lines 677–686 and 1693–1728).

For example, the core-1 fill task may be between releasing the render mutex
and invoking `amy_i2s_write()` when the core-0 startup owner deletes the TX
channel. The next write can access the freed channel. Alternatively, after
the render worker and semaphore have been deleted, the still-running fill
task can reach the next render task notification or semaphore wait. There is
also an indefinite wait dependency on I2S channel disable: at the pinned
ESP-IDF revision `components/esp_driver_i2s/i2s_common.c`, lines 1185–1208,
spends `portMAX_DELAY` acquiring the writer synchronization semaphore.
The AMY write path itself uses an indefinite timeout. The SDK documentation
in `docs/en/api-reference/system/freertos_idf.rst` advises against deleting a
task running on the other core because it can hold a resource or be partway
through work. An unchecked task-creation failure can also leave an initial
null handle in the later `vTaskDelete()` call, which denotes the calling task.

The render mutex protects voice mutation during a block, but it does not
cover the driver's write, the fill task's complete lifetime or the overload
handler. It cannot establish the required shutdown barrier. The boolean
`amy_started` prevents repeated calls to full teardown after clearing the flag,
but does not track which resources were acquired or prove that any task has
quiesced. As a result, both failure recovery and normal shutdown need engine
lifecycle changes before native activation. Preserving the existing two audio
tasks, their affinities and the I2S backend requires those changes in AMY
itself. A host callback or a new readiness wrapper alone cannot supply the
missing guarantees.

## External MIDI, file-operation and module ownership review

- The current native-compiled `run_amy()` sets `AMY_MIDI_IS_UART` in
  `amy_connector.c` (lines 576–581). `amy_start()` calls `run_midi()`
  unconditionally. On ESP, `amy_midi.c` lines 525–557 and 599–618 set up the
  UART and create `run_midi_task()` if the UART bit is set and multithread
  is enabled. The task polls MIDI and invokes the parser. B3 activation must
  select `AMY_MIDI_IS_NONE`, which prevents UART install/task creation and
  the non-threaded update-path poll in `i2s.c` lines 487–498. `run_midi()`
  still allocates a SysEx buffer, so its allocation must also be accounted for
  by checked engine startup. R11 compiles neither AMYBOARD USB gadget path.
  Native USB host remains deferred to B4.
- `amy_default_config()` initializes all callbacks to null, including the
  external MIDI input/output, file, execution and reboot hooks. The connector
  currently assigns the MIDI input hook, and AMY's output path calls its output
  hook before checking the physical transport. B3 should retain null MIDI
  hooks until B4 owns ingress and output. `features.default_synths` must stay
  zero, and the existing connector's `start_midi_instruments()` creates the
  sine and drum synths in addition to the native module path. A B3-only host
  should initialize the existing hardware profile and activate the single
  registered Juno module, with the raw startup bleep remaining compatible
  with that configuration.
- `amy_connector.c` lines 555–567 install the five VM file hooks and other VM
  callbacks only outside `MODULA_NATIVE_LVGL`. The native image's
  `transfer_init()` disassembly is return-only; it does not install the
  POSIX callbacks. `modula_amy_storage_register` is absent from the native
  ELF. The parser still compiles direct SysEx, file-load and transfer paths
  at the pin. External MIDI/other parser ingress must be gated before later
  activation, with the file prerequisites in the
  [technical debt register](TECHNICAL_DEBT.md). The unchanged B2 native
  `app_main` has no call to AMY, MIDI, file hooks, the module lifecycle or OTA
  confirmation.
- The shared [`module_registry.c`](../tulip/shared/modula/module_registry.c)
  registers only `modula_juno_module`. Its
  [`juno_module.c`](https://github.com/fredmerk/tulipcc/blob/6230a559e4a98c4da37f80401083637bb35053c8/tulip/shared/modula/juno_module.c) uses channel 1,
  preset 0 and six requested voices through `tulip_start_juno`. Under the
  existing render lock it checks that the channel is unoccupied, verifies
  six voice IDs and a mapped oscillator for every voice, and releases the
  attempted assignment if that check fails. Preset 0 requires six
  oscillators per voice at the recorded AMY pin. The patch allocator can
  register six voices even when unable to allocate a contiguous oscillator
  block for one of them (`patches.c`, lines 1724–1780). The Juno instance
  slot and callbacks belong to one serialized control owner. A successful
  target audio engine initialization and valid render mutex/completion path
  are prerequisites for using these lifecycle calls alongside rendering.

## Validation executed

The independent checks below exercise the unchanged B2 baseline and the
shared instrument logic. They do not exercise a native B3 activation path.

| Check | Result |
| --- | --- |
| Existing module registry/lifecycle harness | Passed, including activation failure and retry. |
| Existing leading/trailing canary tests | Both passed in separate processes. |
| Offline Juno success | Passed with actual AMY and shared Juno/module objects. Channel 1 held six distinct voice assignments with six oscillators per voice (36 total). Deactivation/unload released the instrument and all voice-to-oscillator mappings. |
| Offline Juno partial allocation | Passed with an intentionally restricted 30-oscillator pool. AMY reported that voice 5 could not receive its six-oscillator block. The shared Juno activation returned `MODULA_MODULE_ACTIVATE_FAILED`, released the partial instrument and all oscillator assignments, and the module unloaded. |
| Native and legacy TULIP4_R11 builds | Passed with the existing `Build-Tulip.ps1 -Native` and `Build-Tulip.ps1` commands respectively. These are B2 baseline builds, with native audio startup inactive. |
| Native ELF and dependencies | Passed the reused M1-012B2 dependency/linkage inspection. No MicroPython runtime symbols, runtime objects or VM headers. The only MicroPython-tree dependencies are pinned LittleFS files. |
| Target configuration | Native and legacy SDK header hashes, partition tables and lock match M1-012B2. All 19 hardware-preserving AMY object disassembly/relocation comparisons against the legacy build match. |
| Focused ESP32 audio startup, failure injection and active I2S/render quiescence | Blocked by the source-level lifecycle defects above. Neither the target engine nor Juno was activated on ESP32-S3. |
| Windows Debug production build and simulator regressions | Conditional checks not required because shared production code did not change. The independent host module and offline allocation tests ran on Windows. |
| `git diff --check` | Passed. |

The offline checks use the already-built Windows Debug objects at the M1-012A
validation identity `29ab3e5d50582bb159302d993d1409dcc0b45fec` (`dirty=true`),
whose recorded AMY pin and shared module sources are unchanged. The test
entry point links in place of the Windows application main object using the
existing link argument list and workspace GCC. Each scenario is a separate
process with AMY audio and MIDI set to NONE, default synths and startup bleep
disabled and no render workers. The success scenario uses the default
250-oscillator capacity; the partial scenario uses 30. These are offline
instrument-allocation checks. The ESP32 I2S task/driver lifecycle and target
memory allocation remain untested by them. The initial host test executable
launch exited before producing output; adding the previously installed SDL2
directory to the process-local PATH allowed both cases to exit successfully.

The executable and test source are recorded in the ignored evidence directory
below. No new host product build or dependency change was performed.

### Reproduction of independent checks

The target baseline builds use the existing Windows PowerShell wrappers from
the repository root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1

$out = 'tulip/esp32s3/build/m1-012b3'
New-Item -ItemType Directory -Force $out | Out-Null
$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
gcc -std=gnu99 -O0 -g -Wall -Wextra -Werror `
    tools/test_modula_module.c tulip/shared/modula/module.c -o "$out/test_modula_module.exe"
if ($LASTEXITCODE -ne 0) { throw 'Module compilation failed' }
& "$out/test_modula_module.exe"
& "$out/test_modula_module.exe" underflow
& "$out/test_modula_module.exe" overflow
```

The focused offline test in the evidence directory is `test_juno_offline.c`.
It uses the Windows native AMY/module object flags and links the existing
Debug object response list, minus the Windows application main object and
`-mwindows`, saved as `juno-link-args.txt`. Running the resulting
`test_juno_offline.exe six-voices` and `test_juno_offline.exe partial` with
the existing `tulip/windows/build-standard/native` directory in the current
process PATH reproduces the two offline checks. The native inspection reuses
the prior B2 inspection script with its output under the B3 evidence folder.

### Image size and static placement

Both ESP-IDF project descriptions report `tulip-windows-baseline-46-g6230a559`,
target `esp32s3`, SDK `v5.4.1`. The full revision and dirty worktree status are
recorded above; the generated project version did not reflect the existing
local submodule/settings changes. The smallest app partition is unchanged at
3,735,552 bytes (`0x390000`).

| Baseline image | Bytes | Free partition bytes | Free |
| --- | ---: | ---: | ---: |
| Native `modula.bin` | 1,196,352 (`0x124140`) | 2,539,200 (`0x26bec0`) | 67.97% |
| Legacy `micropython.bin` | 3,168,400 (`0x305890`) | 567,152 (`0x8a770`) | 15.18% |

| Artifact | SHA-256 |
| --- | --- |
| Native `modula.bin` | `36bdf01ea3422f3c28fb4f360f938c51791e8a37cf7d541ab684a88276de017d` |
| Legacy `micropython.bin` | `d39b323aba2b0704fbd01f44b4754a9e61c62e2a54d4d3d65829be65d288c1e0` |
| Native `config/sdkconfig.h` | `fe41b61a46b3824658a6d313d468905bd14f72b2a3edb7432ac61ba20e8c11d2` |
| Legacy `config/sdkconfig.h` | `83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165` |
| Both partition-table binaries | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| `dependencies.lock` | `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc` |

The unchanged native ELF retains 460,880 bytes in `.flash.text`, 653,688
bytes in `.flash.rodata`, 69,039 bytes in `.iram0.text`, 11,324 bytes in
`.dram0.data` and 12,656 bytes in `.dram0.bss` (Xtensa `size -A`). `amy_render`,
`filter_process`, `render_lut` and both ESP audio task entry functions remain
in `.flash.text`; `clipping_lookup_table` and `sine_fxpt_lutable_0` are in
`.flash.rodata`. The 32-bit output conversion buffer `block32` occupies 2,048
bytes in `.dram0.bss`, and each retained render task handle occupies four BSS
bytes. Runtime allocations, DMA availability, PSRAM placement/fragmentation,
stack use and audio deadlines still require checked startup and hardware
validation. The native-r11 allocation caps, 44.1 kHz rate, 256 frames/block,
six I2S DMA descriptors of 256 frames, 32-bit stereo Philips slots and
multicore/multithread task priorities/affinities remain unchanged at the pin.
The R11 configuration uses I2S master mode, LRCLK GPIO 2, BCLK GPIO 8,
DOUT GPIO 5 and unused DIN/MCLK with capture disabled. The render worker
remains on core 0 with a 12 KiB stack and the fill task on core 1 with a
16 KiB stack; both have priority 24. AMY's event, oscillator, synth, delay,
sample and SysEx caps remain PSRAM, with the audio block and fill-buffer caps
set to `MALLOC_CAP_DEFAULT`. These are the retained configuration values
from M1-011G and the actual linked baseline, with no new audio task creation
in the native entry point.

The four undefined SDK linker roots in the native ELF are the same as in
the legacy ELF and B2 (`__cxx_fatal_exception`, `esp_system_include_coredump_init`,
`start_app`, `start_app_other_cores`). Neither firmware has changed its SDK
configuration or partition layout for this task.

Evidence is under `tulip/esp32s3/build/m1-012b3/`, including both target build
logs, `module-tests.log`, the offline Juno source and case logs, the reused
`inspection.json`, archive/compiler/link/ELF inspection files, native main
undefined references, `native-elf-sections.txt`, `audio-symbol-placement.txt`
and disassembly of the relevant AMY initialization, MIDI, I2S and teardown
functions.

## Prerequisite for resuming M1-012B3

The pinned engine needs a reviewed lifecycle change that propagates failures
from engine allocation, lock/semaphore/task creation and I2S acquisition,
tracks acquired resources, and publishes actual render/I2S readiness. The
existing fill and render tasks need a cooperative stop/request/acknowledgement
contract that prevents new work, handles in-flight I2S operations and confirms
task quiescence before channel, semaphore, oscillator or module resources are
released. Recovery must account for partially initialized engine state and
an unconfirmed stop without freeing resources still accessible to a task.
The existing task topology, DMA profile, memory caps and render lock should
be retained. Fault injection at each acquisition and shutdown stage is
required before target Juno startup can be safely connected to the B2 owner
and report actual audio/application readiness. The existing B2 UI/storage
unwind can then be extended in reverse dependency order.

Such a change crosses the AMY dependency boundary and requires explicit
review/approval. This milestone stops at the blocker. B4/B5 and physical
hardware validation remain deferred. No hardware flashing, dependency
changes, third-party patches, commits or pushes were performed. The existing
MicroPython local files and VS Code settings are preserved.

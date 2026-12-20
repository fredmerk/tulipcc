# M1-012B3A — Checked AMY core initialization

**Status — implemented and validated for human review.** The checked
offline core is linked into the native TULIP4_R11 firmware. Native startup
continues to stop after platform, storage, display and touch initialization.

## Identity

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3a-amy-core-lifecycle` |
| Git SHA | `0abb537e53cdc095608a96de77d9839cc4e72872` |
| Worktree | Dirty with this milestone, pre-existing MicroPython modifications and local VS Code settings |
| Target | Native and legacy `TULIP4_R11` / `esp32s3`, Windows Debug |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| Windows compiler | Workspace w64devkit GCC 15.2.0 |
| AMY | 1.2.220 (`a3bd14b6c6594ac01ee075e30e07c511bb89c471`) |
| MicroPython / LittleFS | `82e69df33e379bf491bea647e217d6d56c5b8090` |

The [M1-012B3 review](M1_012B3_RESULTS.md) identified core allocation,
backend acquisition and render-task quiescence as separate blockers. This
milestone addresses core allocation and lock acquisition. It prepares the
contract for the subsequent I2S lifecycle work.

## Build-local patch

The versioned [AMY core patch](../tools/amy_core_init_a3bd14b.patch) has
SHA-256 `cdfdf33bcdb5c0b382bf97646f0e3ca7c9ad4bbb00d2a1edcc1b3d2169c0c573`.
[prepare_amy_core.py](../tools/prepare_amy_core.py) verifies the submodule
HEAD and the Git blob identity of all 57 prepared C, header and include
files against the recorded pin. Windows CRLF checkouts are normalized only
when required to match the canonical Git blob. The script stages the files
inside the build directory, checks and applies the unified diff, and copies
the resulting bytes to the local source directory. The AMY core compiler
inputs and legacy QSTR preprocessing inputs use this directory.

The ESP-IDF source list and the Windows Makefile share this preparation
step. The existing Windows miniaudio patch continues to be applied
independently. The AMY submodule and its licenses and attribution remain
intact. Two independent preparations produced identical SHA-256 manifests
for all 57 files. Those manifests matched the native, legacy and Windows
Debug build-local trees. Comparison against the canonical pinned blobs
identified exactly the ten changed files below.

| Patched source | Scope |
| --- | --- |
| `amy.c` | Checked global bus allocation, lock acquisition and release, reset results, oscillator pointer tables, I/O and mix blocks, first delta-pool block and partial cleanup |
| `filters.c` | Check each EQ coefficient and delay table allocation, initialize pointer slots and unwind partially populated tables |
| `algorithms.c` | Check FM scratch allocation and clear its pointer on release |
| `patches.c` | Check the combined patch/voice map allocation before pointer arithmetic and reset allocation state on release |
| `instrument.c` | Check instrument pointer and voice-level arrays, release partial acquisitions and clear aliases |
| `sequencer.c`, `sequencer.h` | Check the sequencer table and propagate its result |
| `midi_mappings.c` | Propagate the existing allocation failure from the three mapping-root tables |
| `amy.h`, `api.c` | Expose checked core lifecycle and errors, preserve the existing `amy_start()` and `amy_stop()` entry points |

The pin's allocation sizes, alignment and memory capabilities are
preserved. The oscillator capacity and allocation policy, audio sample
rate, block size, DSP algorithms, DMA settings, task priorities and
affinities retain their existing definitions. No I2S or MIDI driver source
is patched.

## Checked core contract

`amy_core_init(config)` runs the checked global initialization, initializes
profiling and initializes the oscillator core. Successful initialization
sets the core-ready state only after the last acquisition completes.
The result is `AMY_OK`, `AMY_CORE_ERR_ALLOC`, `AMY_CORE_ERR_LOCK` or
`AMY_CORE_ERR_BUSY` for an already initialized core.

- Global acquisition covers volume and bus tables, contiguous bus state,
  every nested EQ allocation, MIDI mapping roots and the two engine mutexes.
  Allocated pointer arrays are initialized before a following acquisition
  can fail.
- Oscillator acquisition covers FM scratch, patches and voice maps,
  instruments, sequencer, PCM initialization, oscillator pointer tables,
  output and input blocks, reset-time mapping roots, the first delta-pool
  block and each per-core/per-bus mix buffer. The PCM and custom callback
  lifecycle records whether initialization was reached.
- The pinned defaults for chorus, reverb, echo and FX lowcut are zero.
  Delay buffers and the chorus oscillator are therefore acquired only by
  subsequent effect configuration. CV initialization and profiling use
  static state. Mapping roots are internal core resources used by the
  instrument engine.
- Failure releases acquired members, clears owning pointers and aliases,
  and permits a subsequent initialization with the same or a different
  configuration. The delta queue is cleared before its backing pool is
  freed.
- A caller owns the offline lifecycle in a single execution context.
  `amy_core_deinit()` is idempotent after failure or successful release and
  rejects teardown while the legacy startup wrapper owns the core. A
  future backend owner must establish complete render and MIDI quiescence
  before core release.

The Windows profile checks `InitializeCriticalSectionAndSpinCount()`.
The compiled R11 profile selects the existing POSIX lock branch owing to
`_POSIX_THREADS`. Native disassembly confirms both
`pthread_mutex_init()` return values are checked and that failure of the
second acquisition calls `pthread_mutex_destroy()` for the first.
ESP-IDF 5.4.1's pinned pthread implementation returns `ENOMEM` when its
mutex wrapper allocation fails and frees the wrapper before returning
`EAGAIN` if the underlying FreeRTOS semaphore cannot be created.
The conditional FreeRTOS branch checks `xSemaphoreCreateMutex()` and
deletes acquired handles. Successful teardown releases both mutexes.

The legacy `amy_start()` signature is preserved and delegates to
`amy_start_with_core_check()`. The shared connector propagates or reports
the core error before entering backend or instrument-dependent startup.
The existing successful legacy path installs its transfer hooks after core
acquisition and continues with platform initialization, MIDI and the
configured default sounds. The returned status describes the core.
Legacy miniaudio readiness still uses its existing running-state check.

Direct offline initialization does not install transfer hooks, run default
synths or startup bleep, start an audio backend or start MIDI. The native
entry point has no AMY core or backend startup call. Native AMY storage
registration, file-backed PCM, MIDI file transfers, dumps and OTA
confirmation remain inactive.

## Focused host validation

[test_amy_core.c](../tools/test_amy_core.c) promotes both B3 offline Juno
cases into tracked tests and adds fault injection. The
[runner](../tools/test_amy_core.py) compiles the test main against the
prepared headers, reuses the actual Windows Debug production link response
and objects, and substitutes the test main for the executable entry point.
GNU linker wrapping injects failures at the real AMY allocator call site
and the two Win32 mutex acquisitions. The harness tracks each successful
AMY acquisition and release, excluding MinGW TLS/CRT bookkeeping.
Backend, MIDI, miniaudio and transfer entry points are wrapped with
assertions during offline operation and failed legacy startup.

Run from the repository root after the documented Debug build.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python tools/test_amy_core.py
```

| Test | Result |
| --- | --- |
| Default four-bus core | 86 allocation failure points and both mutex creation failures passed |
| Two-bus core | 56 allocation failure points and both mutex creation failures passed |
| Failure cleanup | All 142 allocation cases and four mutex cases released every tracked allocation and mutex. Each case was followed by successful offline initialization, synchronous rendering and teardown |
| Lifecycle | Duplicate initialization returns busy, release is idempotent, pointers and maps are cleared |
| Juno six voices | Six distinct voices, six oscillator assignments each, 36 total. Deactivation, unload, synchronous processing of oscillator frees and core teardown passed |
| Restricted 30-oscillator Juno | Activation failed on the sixth voice as expected. Every voice and oscillator assignment was released, the module unloaded and queued oscillator frees processed. Core teardown released every tracked acquisition |
| Backend and file isolation | The wrapped backend/MIDI/transfer entry points were never reached and offline file hooks stayed NULL |

The tests execute the actual patched Windows AMY implementation. Windows
compiles the one-core engine profile. The two-core ESP32-S3 allocation
loop, capability-specific heap behavior and IDF mutex failures require
target execution for runtime validation.

## Build and regression validation

| Check | Result |
| --- | --- |
| Windows Debug | Passed, production objects compiled from the prepared source tree |
| Windows smoke suite | All seven passed using playback index 1 (USB_AUDIO_6950) and capture index 0 (Discrete 4 Recording 3/4) |
| Native TULIP4_R11 | Passed |
| Legacy TULIP4_R11 | Passed |
| Native linkage | Compiler dependency, linker rule, archive, map and ELF inspection passed. 21 AMY source files and 285 LVGL source files compiled. The only MicroPython tree inputs are the two LittleFS C sources and their headers. Both checked core symbols are retained |
| R11 compilation profiles | Disassembly of all 19 hardware-profile AMY objects matches between native and legacy builds. The native parser and MIDI translation units retain their existing VM-independent definitions |
| Native entry | Disassembly confirms platform, storage and UI startup. Native AMY storage hook registration is absent from the linked symbols |
| Patch reproduction and dependency identity | Identical prepared trees across both independent preparations and all three build profiles. AMY HEAD and worktree unchanged |
| Whitespace | `git diff --check` passed |

The ESP32-S3 builds used the repository's documented
`.vscode/Build-Tulip.ps1 -Native` and `.vscode/Build-Tulip.ps1` commands.
The SDK configuration and partition table hashes match M1-012B3.
Both project descriptions report
`tulip-windows-baseline-47-g0abb537e-dirty`.
The component lock SHA-256 remains
`5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.
The partition table SHA-256 remains
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.

| TULIP4_R11 image | Bytes | Free bytes in 3,735,552-byte app partition | Headroom |
| --- | ---: | ---: | ---: |
| Native | 1,197,136 | 2,538,416 | 67.95% |
| Legacy | 3,168,992 | 566,560 | 15.17% |

The native ELF contains 11,324 bytes of `.dram0.data`, 12,672 bytes
of `.dram0.bss`, 69,039 bytes of `.iram0.text`, 461,720 bytes of
`.flash.text` and 653,624 bytes of `.flash.rodata`. These are static
section sizes. Core heap usage on ESP32-S3 will be measured during later
hardware activation.

Raw evidence is located under the ignored
`tulip/esp32s3/build/m1-012b3a/` directory, including the final three
build logs, `core-tests.log`, `windows-smoke.log`, reproducibility
manifest and native linker/ELF inspection. Existing MicroPython changes
and local VS Code settings were preserved byte-for-byte.

## Remaining lifecycle prerequisites

- The legacy I2S and render-task shutdown contract remains the blocker
  documented in M1-012B3. Core teardown after backend use requires
  confirmed quiescence. M1-012B3B must check I2S driver, DMA and task
  acquisition and establish acknowledged fill/render shutdown.
- Optional custom oscillator initialization is an external void callback
  contract. No custom oscillator is registered in the validated Modula
  profiles. Any future registered custom implementation must establish
  its own checked acquisition and cleanup.
- Runtime effect and file-backed PCM allocation, external MIDI and
  hardware timing remain governed by the existing technical debt.
  M1-012B3C is the proposed integration step once B3B is reviewed.

No flashing, commits, pushes, dependency upgrades or submodule working
tree modifications were performed. Stop for human review.

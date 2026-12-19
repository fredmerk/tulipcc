# M1-011G Native ESP32-S3 AMY compilation probe

Validated on 2026-12-19 on branch `modula/m1-011g-native-amy-esp32`, revision
`ea90b52d51290b56bb059c43b2644f57c588fb26`, Modula VERSION `0.0.0-dev`.
The probe records `dirty=true` (local settings and new worktree files).
The AMY pin remains `a3bd14b6c6594ac01ee075e30e07c511bb89c471` (1.2.220).

## Decision

The existing AMY configuration API can reproduce the RAM allocation caps,
oscillator capacity and hardware routing of TULIP4_R11. Voice allocation bias
and the render/LUT section placement are compile-time policies. Removing
`TULIP` from every source changes both.

At this pin only `amy_midi.c` and `parse.c` use `TULIP` to include or invoke
MicroPython. A per-source compilation profile retains `TULIP` for the other
19 AMY sources and omits it for these two. This preserves the R11 hardware
policies and compiles the native MIDI and PCM parser paths without MicroPython
headers or runtime symbols. No dependency patch, runtime stub or production
build change is required for this probe.

This resolves the compilation portion of D-11 and OD-1 in the
[MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md).
The [execution model](architecture/EXECUTION_MODEL.md) supplies the existing
task and ownership constraints. [M1-011B](M1_011B_RESULTS.md) established the
shared instrument archive integration and deferred firmware activation.

## Effects of `TULIP` at the pinned revision

| Source | Existing TULIP4_R11 effect | Effect when `TULIP` is absent |
| --- | --- | --- |
| `amy_midi.c` (lines 5, 287, 333, 778) | Includes `py/runtime.h`, defers SPSS SysEx via `mp_sched_schedule` and `tulip_amy_send_sysex_obj`. USB gadget branch can call `mp_usbd_task` on hosted targets. | Native SPSS processing calls `amy_add_message` synchronously. The MicroPython include and scheduler references disappear. |
| `parse.c` (lines 8, 395, 700) | Schedules `tulip_pcm_load_file_obj` through the VM. | Calls `pcm_load_file()` directly in the calling context. |
| `api.c` (lines 64–81) | Six allocation caps select PSRAM. | All eight caps default to `MALLOC_CAP_DEFAULT`. The host can set the caps through `amy_config_t`. |
| `patches.c` (line 1729) | Starts allocation at oscillator 0 for voice IDs congruent to 2 modulo 3; other voices begin at `max_oscs / 2`. Favors the fill core because core 0 also handles display work. | Starts at oscillator 0 for odd voice IDs, distributing preferred halves approximately equally. `platform.multicore=0` would pack from zero and would alter the render model. The API has no voice-bias setting. |
| `amy.h` (lines 220–237) | `AMY_IRAM_ATTR` and `AMY_DRAM_ATTR` expand to nothing on Tulip. The source records a prior boot issue from internal SRAM pressure. | Activates `IRAM_ATTR` for render functions and `DRAM_ATTR` for hot lookup tables. This is a compile-time placement decision. |

The complete `TULIP` search in AMY's R11 source set found these five files.
`amy_midi.h` allocates eight SysEx copies only for `AMYBOARD`, with zero extra
slots on R11 in either profile. The USB gadget code is selected by `AMYBOARD`
or `AMYBOARD_ARDUINO`, neither of which is set for R11. Accordingly, the actual
legacy R11 objects reference `mp_sched_schedule`, `tulip_amy_send_sysex_obj`
and `tulip_pcm_load_file_obj`; `mp_usbd_task` is absent from their undefined
symbol lists. The R11 USB host remains a host-platform service outside AMY.

### Configuration comparison

The following settings derive from `amy_default_config()` in `api.c`, the
existing `run_amy()` in `tulip/shared/amy_connector.c`, `esp32s3/pins.h`,
`amy.h`, `amy_midi.h`, `i2s.c` and the existing generated SDK configuration.
The probe copies that SDK configuration and retains the ESP32-S3 target and
compiler settings. The selected `native-r11` profile retains the existing
hardware-specific code in every relevant translation unit.

| Setting | TULIP4_R11 and `native-r11` |
| --- | --- |
| Audio representation | 44,100 Hz, 256 frames/block, stereo, fixed-point AMY samples, 16-bit output samples |
| Resource defaults | 250 oscillators, 64 voices, 64 synths, 4 FX buses, 256 sequencer tags, 32 memory patches, 1 Karplus-Strong oscillator |
| RAM caps | `events`, `oscs`, `sysex`, `synth`, `delay`, `sample` use `MALLOC_CAP_SPIRAM`; `block` and `fbl` use `MALLOC_CAP_DEFAULT` (capability-based allocation, no forced internal address). Existing 32-byte oscillator alignment and 16-byte aligned block allocation are retained. |
| SDK | Dual-core, FreeRTOS 1,000 Hz tick, octal PSRAM at 120 MHz, PSRAM instruction fetch and rodata enabled |
| Render tasks | `platform.multicore=1`, `platform.multithread=1`; `amy_fb_task` core 1, priority 24, 16 KiB stack; `amy_r_task` core 0, priority 24, 12 KiB stack. Existing notification/semaphore rendezvous. |
| Oscillator allocation | Preferred lower half for `voice % 3 == 2`; upper half for other voices. The existing fallback scan remains available. |
| I2S | ESP master, 32-bit stereo Philips slots, 6 DMA descriptors of 256 frames, LRCLK GPIO 2, BCLK GPIO 8, DOUT GPIO 5, DIN and MCLK unused. Audio input disabled on R11. Default MCLK multiplier 256. |
| UART MIDI | UART 1, 31,250 baud, 8N1, RX GPIO 12, TX GPIO 11; 1,024-byte receive buffer, FIFO threshold 1, polling timeout at least one tick. MIDI task core 0, priority 23, stack argument `8 * 1024 / sizeof(StackType_t)`. |
| PCM | Existing PCM ROM, memory and file paths and `GAMMA9001` support compiled. The current host maps the drum partition before `amy_start()`. |
| Other host configuration | Default synth initialization disabled, startup bleep enabled, and existing Juno/UI/drum startup in the host retained by the regression firmware. Native hook registration is future host work. |

If a future build chooses to undefine `TULIP` globally, the host can restore
the six PSRAM caps immediately after `amy_default_config()` using the public
fields, with `ram_caps_block` and `ram_caps_fbl` left at their existing default.
The pinned API does not expose the oscillator bias or code/LUT section
placement. A minimal source-level alternative for a globally macro-free R11
build would change two AMY preprocessor conditions:

- In `patches.c`, replace `#ifdef TULIP` at the voice allocation branch with
  `#if defined(TULIP) || defined(TULIP4_R11)`.
- In `amy.h`, extend the attribute guard to
  `#if defined(ESP_PLATFORM) && !defined(TULIP) && !defined(TULIP4_R11)`.

The existing board definition would retain both policies, and the public
config fields would restore the RAM caps. This alternative would require
third-party source approval. Neither change was applied. The chosen per-source
probe demonstrates the same hardware policies with the exact pinned sources.

## Reproduction

From the repository root in native Windows PowerShell, using the existing
workspace ESP-IDF 5.4.1 installation and host CPython 3.11.9:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/probe_amy_esp32.py
```

The probe reads the TULIP4_R11 `compile_commands.json` and
`project_description.json`, selecting all 21 AMY source files used by the
firmware. It uses the recorded Xtensa compiler and copies `sdkconfig.h` to
its output directory. Include paths are restricted to AMY and ESP-IDF plus
that copied configuration; compiler system headers are supplied by the
toolchain. The probe keeps the target definitions and compiler options,
removes VM and unrelated component defines and uses a private temporary
directory. It compiles two profiles:

- `without-tulip` undefines `TULIP` on all 21 sources to expose the native paths
  and quantify the hardware-policy differences.
- `native-r11` retains `TULIP` on the 19 hardware-preserving sources and omits
  it on `amy_midi.c` and `parse.c`.

For each object, GCC `-MD` records all prerequisites, including system
headers. The script checks the prerequisites against the allowed roots and
checks `xtensa-esp32s3-elf-nm -u` output for MicroPython references. It saves
the actual compiler argument lists and `objdump -h` section listings. All
outputs are under `tulip/esp32s3/build/m1-011g/`, separate from the firmware
objects. The existing firmware build supplies SDK configuration and compiler
arguments to reproduce R11 settings. The isolated object compilation itself
does not consume MicroPython headers, objects or libraries.

## Executed validation

| Check | Result |
| --- | --- |
| `without-tulip` | All 21 ESP32-S3 AMY objects compiled. |
| `native-r11` | All 21 ESP32-S3 AMY objects compiled. |
| Compiler prerequisites | 177 unique prerequisite paths in each profile, all within the AMY, ESP-IDF, Xtensa toolchain or copied SDK configuration roots. |
| Undefined symbols | No MicroPython runtime references in either profile. After subtracting AMY definitions, both have the same 72 remaining references to ESP-IDF, FreeRTOS, newlib and compiler routines. Includes UART, I2S, heap capability allocation and task primitives. |
| Hardware object comparison | On `native-r11`, `objdump -dr` disassembly and relocation listings match the existing firmware objects for all 19 sources retaining `TULIP`, including `api`, `patches`, `amy`, `filters`, `pcm` and `i2s`. Only `amy_midi` and `parse` differ. |
| UART MIDI comparison | `objdump -dr -j .text.<function>` matches for `esp_init_midi`, `esp_deinit_midi`, `esp_poll_midi`, `run_midi_task`, `run_midi`, `midi_out` and `convert_midi_bytes_to_messages`. `parse_sysex` differs as expected. |
| Existing TULIP4_R11 firmware | Passed with `.vscode/Build-Tulip.ps1` using local access to the workspace ESP-IDF tools. |
| Windows native Debug and focused regressions | Outside this change's validation scope because only isolated tooling and documentation were added. |
| `git diff --check` | Passed. |

The object-section comparison used `xtensa-esp32s3-elf-objdump -h` and `-t`.
The sizes below are sums of AMY object sections with `.iram1` or `.dram1`
prefixes (including literals), before final linker placement or garbage
collection.

| Profile | `.iram1*` bytes | `.dram1*` bytes |
| --- | ---: | ---: |
| Existing firmware AMY objects | 0 | 0 |
| `without-tulip` | 9,642 | 10,342 |
| `native-r11` | 0 | 0 |

In the existing firmware and `native-r11`, `amy_render`, `filter_process`
and `render_lut` remain in `.text.*`, with `clipping_lookup_table` and
`sine_fxpt_lutable_0` in `.rodata.*`. In `without-tulip` these functions move
to `.iram1.*` and the lookup tables move to `.dram1.*`. The measured section
differences confirm why a blanket macro removal is insufficient to preserve
the current placement policy.

The probe used Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`) and SDK configuration
SHA-256 `83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
The regression firmware's `project_description.json` reports
`tulip-windows-baseline-37-gea90b52d`, ESP-IDF `v5.4.1`, target `esp32s3`.
Git's project version excludes untracked files; the full worktree identity
above records their presence. The image is 3,168,384 bytes (`0x305880`), with
567,168 bytes (15%) free in the 3,735,552-byte application partition.
Firmware SHA-256 is
`148e00a8980d5c404d469c34455250ea96e631016c73a67ef79e38ec7d189ee3`.

Evidence files include `probe.log`, `identity.json`, per-profile `commands.json`,
`.d` files, `undefined-symbols.txt`, `sections.txt`,
`hardware-object-comparison.log`, `midi-object-comparison.log`,
`external-symbols.log` and `firmware-build.log` in the probe output directory.

## Remaining integration work

The native profiles are object compilation probes. The existing MicroPython
regression firmware is the only firmware linked in this task. Native firmware
linking, startup, actual PSRAM allocation, instruction/data placement under the
final linker script, audio deadlines and hardware behavior require later
validation.

The native parser paths change execution context. R11 previously ACKed SPSS
messages through the scheduled callback with no copy slots; the native branch
processes SPSS directly and does not issue that callback's ACK. PCM file loads
also proceed synchronously through AMY's file hooks. Before activating these
paths, the native host must establish their ownership and timing, including
the existing UART and USB ingress contexts, and implement the applicable file
and other host hooks. Normal UART hardware setup and the multicore render
configuration have been preserved at compilation. No physical MIDI or audio
delivery has been exercised.

AMY and MicroPython pins remain at the recorded revisions (`a3bd14b6...` and
`82e69df33e379bf491bea647e217d6d56c5b8090`). The AMY worktree is clean.
Existing staged MicroPython changes, its backup file and local VS Code settings
were preserved. Existing license notices remain in place. No flashing,
hardware configuration changes, dependency updates, commits or pushes were
performed.

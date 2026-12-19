# M1-011F1 — Native ESP32-S3 LVGL foundation

## Scope and identity

Status: isolated native compilation and legacy firmware regression passed,
pending human review. Native linking, startup, touch, scheduling and hardware
validation remain deferred.

| Item | Recorded value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-011f1-native-lvgl-foundation` |
| Base Git SHA | `c6e802079ded9a9d44a30544fb37ebab7849afcf` |
| Target | ESP32-S3, TULIP4_R11 |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) |
| Xtensa GCC | 14.2.0 (`esp-14.2.0_20241119`) |
| LVGL | 9.1.1, tracked tree `ba74472c36c860702da6ac57ddbd1ad4fbad5621` |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython | `82e69df33e379bf491bea647e217d6d56c5b8090` |

The starting worktree contained the untracked `.vscode/settings.json` and
existing local MicroPython changes to `mpy-cross/Makefile`,
`ports/esp32/mpconfigport.h` and an untracked `mpy-cross/Makefile.bak`.
These were preserved. The final worktree also contains this milestone's
uncommitted changes. No dependencies were introduced or updated. LVGL remains
at its existing location under `lv_binding_micropython_tulip/lvgl` with its
original MIT license, copyright (c) 2021 LVGL Kft
([LICENCE.txt](../lv_binding_micropython_tulip/lvgl/LICENCE.txt)).

## Native configuration and allocator

The previous Windows work introduced `MODULA_NATIVE_LVGL` in the common
`lv_conf.h`. It selects the C-library heap and static LVGL global state.
The legacy profile selects `LV_STDLIB_MICROPYTHON`, the VM GC initializer
and a custom global rooted in MicroPython. The native ESP32 profile
[`native_lvgl_conf.h`](../tulip/esp32s3/native_lvgl_conf.h) uses the same
native branch as Windows, then selects `LV_STDLIB_CUSTOM` for the heap.
It requires the ESP platform and checks the shared display and execution
settings at compilation. The common configuration file is unchanged.

The R11 SDK configuration enables octal PSRAM at 120 MHz, instruction fetch,
rodata placement and `CONFIG_SPIRAM_USE_CAPS_ALLOC`. The optional
`CONFIG_SPIRAM_USE_MALLOC` is disabled. With the pinned ESP-IDF, the latter
option controls adding external memory to generic malloc. Accordingly,
reusing the Windows C-library allocator directly would put LVGL heap pressure
on scarce internal byte-addressable RAM. The dormant LVGL built-in pool
configuration reserves 512 KiB and uses the existing AMY allocation helper
on ESP32. Its built-in deinitializer does not release that externally
allocated backing pool. A direct capability allocator avoids a fixed pool,
an AMY dependency for LVGL allocation and a global change to SDK allocation
policy.

[`native_lvgl_alloc.c`](../tulip/esp32s3/native_lvgl_alloc.c) implements the
pinned LVGL memory-core API using `heap_caps_malloc`, `heap_caps_realloc`
and `heap_caps_free`. Allocation and reallocation both require
`MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT` (0x404, verified in disassembly).
There is no implicit internal-RAM fallback or dedicated heap reservation.
The empty initialization/deinitialization, unsupported pool operations and
monitoring behavior match the existing Windows C-library backend. LVGL
objects must be destroyed through its normal lifecycle to release memory.
The pinned wrappers retain their existing null/allocation assertions and
the configured assertion handler halts on failure. An exhausted or fragmented
PSRAM heap can therefore prevent UI startup from completing. Readiness and
failure handling must be validated before native activation.

## Retained display behavior and allocation

| Setting | Native probe and existing R11 configuration |
| --- | --- |
| Color | 8-bit LVGL, explicit RGB332 display format |
| Logical / physical resolution | 1152 x 700 / 1024 x 600, zero offset |
| Render | One software draw unit, no LVGL OS, anti-aliasing disabled on the display |
| Draw buffer | Partial render, single 80,640-byte band, 70 full logical-width rows |
| Alignment | LVGL stride 1 byte, draw buffer 4 bytes; shared allocations aligned to 32 bytes |
| LVGL default refresh period | 33 ms |
| LCD scanout | Existing 28 MHz pixel clock, no driver framebuffer, two 12-row bounce buffers, 64-byte PSRAM transfer alignment |

The existing `display_create_lvgl()` sets the display geometry and borrows
`lv_buf`; `lv_flush_cb_8b()` copies the flushed region into the background
with the existing 1152-pixel stride and calls `lv_display_flush_ready()`.
Both functions compiled from the unchanged shared `display.c`. The native
guard already excludes legacy `setup_lvgl()` and Python LVGL input and
frame scheduling callbacks. The existing R11 panel and bounce implementation
also compiled without source changes.

The existing shared display allocation requests the following payloads
(calculated from the R11 constants and ESP32-S3 pointer width).

| Allocation | Bytes | Policy |
| --- | ---: | --- |
| Background | 806,400 | PSRAM, byte-addressable |
| LVGL band | 80,640 | PSRAM, byte-addressable |
| Text framebuffer | 614,400 | PSRAM, byte-addressable |
| Total display PSRAM request | 1,501,440 | Existing aligned allocations |
| Sprite arrays, text metadata, scroll offsets and row pointers | 68,336 | Internal RAM |
| Two LCD bounce buffers | 24,576 | Existing driver DMA allocations |
| LVGL dynamic heap objects | Variable | PSRAM, byte-addressable |

These payload sizes exclude heap metadata, alignment overhead, fonts and
static state, other driver allocations, task stacks and AMY. The previous
2 MiB MicroPython heap is still present in the legacy firmware. Its eventual
removal will change the available PSRAM budget; the probe does not measure
the resulting free heap, fragmentation, DMA reserve or peak UI usage.

## Reproduction

Run from the repository root in native Windows PowerShell using the existing
workspace ESP-IDF tools and Python 3.9 or newer:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/probe_lvgl_esp32.py
```

The probe uses the existing R11 compile database, project description and
generated SDK configuration. It retains the target compiler settings and SDK
includes, uses a common native profile for every translation unit, and excludes
the MicroPython allocator source and VM/binding include paths. The LVGL parent
include path is needed by the generated Montserrat font sources. The full
compiler prerequisite check limits the actual files consumed to the engine,
the common/native profile, existing native display/support sources, AMY
headers, the SDK and toolchain. It rejects a changed LVGL tree or common
configuration relative to HEAD and verifies the engine source list against
the R11 build.

The probe produces a separate LVGL archive and six display objects in
`tulip/esp32s3/build/m1-011f1/native/`, along with complete compiler commands,
preprocessor definitions, GCC `-MD` prerequisite files, undefined symbols
and object sizes. The first exploratory compile exposed a missing font include
path; the corrected probe completed successfully.

## Validation results

| Check | Result |
| --- | --- |
| Native engine | 285 LVGL C sources and one native allocator compiled and archived (286 members). The existing legacy source list contained 286 LVGL C sources, including the MicroPython allocator. |
| Display sources | All six compiled: `display.c`, `esp32s3_display.c`, `polyfills.c`, `keyscan.c`, `smallfont.c`, `bigfont.c`. |
| Configuration | All 292 translation units forced the same LVGL configuration, with both native and common headers present in each prerequisite list. Global custom state is disabled, no `LV_GC_INIT`, custom allocator, RGB332-compatible depth 8, no OS, one draw unit, 33 ms refresh. |
| Compiler prerequisites | 292 dependency files, 957 distinct paths. No MicroPython headers, VM allocator files or generated bindings. |
| Undefined symbols | Xtensa `nm -u` inspection passed the VM-symbol check for the archive and display objects. The native allocator references exactly the three capability-heap APIs. No direct `malloc`, `calloc`, `realloc` or `free` undefined references in the probe. One definition each of `lv_malloc_core`, `lv_realloc_core` and `lv_free_core`, all in the native allocator. |
| R11 firmware regression | Passed with the existing build script. The legacy ELF retains `mp_lv_init_gc` and `mp_lv_roots`; the native allocator is absent from the legacy map. |
| Windows native Debug and seven smoke tests | Conditional validation unnecessary because only new ESP32-native files, a probe and documentation were added. Shared configuration, production sources and Windows build rules are unchanged. |
| `git diff --check` | Passed. |

Xtensa `size -t` before linking gives the following aggregate sections in bytes.
The archive contains conditionally empty objects as well as enabled modules.

| Probe output | Text/rodata | Data | BSS |
| --- | ---: | ---: | ---: |
| LVGL archive including allocator | 394,608 | 212 | 428 |
| Native allocator alone (included above) | 98 | 0 | 0 |
| Six display objects | 28,555 | 9 | 713 |

The static `lv_global` symbol occupies 424 bytes of the LVGL BSS. There is
no 512 KiB static LVGL pool in this configuration. These are relocatable
object section totals; final linker retention, flash/PSRAM placement and
runtime internal-memory consumption depend on the future native link and
startup. No native executable or native firmware image was linked.

Comparing the undefined and defined symbol lists across all probe objects
leaves the ESP-IDF LCD, GPIO, LEDC, heap and timer APIs, FreeRTOS and
toolchain/C-library functions, AMY's `malloc_caps`, and the existing board
globals `display_handle`, `mouse_x_pos` and `mouse_y_pos`. Inspection of
that remaining list found no interpreter or Python binding dependencies.

The legacy R11 firmware uses ESP-IDF v5.4.1 and project version
`tulip-windows-baseline-41-gc6e80207`. The Git-derived version string does
not reflect untracked files; the dirty-state record above does.
Generated SDK configuration SHA-256
`83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
Legacy firmware SHA-256
`f15142ab1bddb268dc8e9c2b20872958075190c9dc16750787495d17cd484dcd`.
The firmware is 3,168,384 bytes (0x305880), leaving 567,168 bytes
(15%, 0x8a780) in the 3,735,552-byte application partition.
Build logs are under `tulip/esp32s3/build/m1-011f1/`.

## Remaining runtime integration

- Integrate this profile and its allocator in every LVGL/native display
  translation unit of the future native firmware. Resolve existing display
  and SDK references at link time, including AMY capability helpers, the
  USB host mouse coordinates and the LCD `display_handle` currently owned
  by legacy startup.
- After PSRAM and shared display initialization succeed, initialize LVGL,
  provide the native millisecond tick callback using the existing platform
  clock, create the display, and check UI readiness before reporting it to
  the M1-011E startup gate. Validate memory exhaustion and partial-startup
  cleanup. On shutdown, retain the shared draw buffer until LVGL releases
  its display and retain scanout storage until the LCD callbacks are quiescent.
- Keep LVGL calls in the serialized non-audio UI/control context. Decide
  ownership, timing and touch integration in the subsequent task. The ISR
  and bounce compositor still consume shared display state; their concurrency
  and scanout deadlines require validation with audio active.
- Measure actual internal RAM and PSRAM availability, peak UI allocation
  and fragmentation, and audio/display timing under representative workloads.
  Keep the existing task placement, hardware timing and buffer dimensions.

The legacy firmware behavior and build remain unchanged. No flashing or
hardware execution was performed. The remaining activation prerequisites
are tracked in [TECHNICAL_DEBT.md](TECHNICAL_DEBT.md),
[M1-011E](M1_011E_RESULTS.md), the
[MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md)
and the [execution model](architecture/EXECUTION_MODEL.md).

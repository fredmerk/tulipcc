# P1-001 — Display Performance Feasibility Study

**Status: FEASIBILITY STUDY COMPLETE — NO IMPLEMENTATION**

| Item | Value |
|---|---|
| Type | Analysis only. No source, build configuration, HAL, dependency or submodule change. |
| Baseline | Git `36514384` (`quality/error-handling`). |
| Target of study | ESP32-S3 display path (Tulip4 R11 / MakerFabs / MaTouch 7" RGB panel, plus the T-Deck SPI variant), with the Windows/SDL path as context. |
| Hardware used | **None.** No ESP32-S3 board, no build, no measurement was available. |
| Measured results | **None.** Every number below is derived from source code, configuration or arithmetic, and is labelled as such. |

## 0. Evidence legend

Every quantitative statement carries one of these tags.

| Tag | Meaning |
|---|---|
| **[SRC]** | Read directly from first-party source or configuration in this repository (file reference given). |
| **[DOC]** | Taken from vendor documentation (ESP-IDF, LVGL, esp_lvgl_port). The page or version is named. |
| **[CALC]** | Arithmetic from [SRC] values. Valid only if the assumptions stated next to it hold. |
| **[ASSUMED]** | A plausible value or behaviour that has not been verified here. It must be measured or confirmed before it is relied upon. |
| **[MEASURED]** | A result from real ESP32-S3 hardware. **No such result exists in this report.** |

`docs/audit/PERFORMANCE_BASELINE.md` already records that no performance measurements exist for the project. This study does not change that.

## 1. Executive summary

1. **No ESP32-S3-specific optimization is justified today.** There is no measured evidence of a display bottleneck, and the dominant costs are most likely memory traffic and callback latency rather than arithmetic.
2. The ESP32-S3 RGB path uses **RGB332 end to end** [SRC]. It has no pixel-format conversion step to accelerate. The pixel data is moved, not transformed, so SIMD arithmetic has little to work on.
3. The hot routine, `display_bounce_empty`, runs in the **LCD driver's bounce-buffer interrupt context** [SRC][DOC]. Its main cost is a PSRAM-to-internal-RAM row copy. Two facts make "use PIE/SIMD there" a poor first move:
   - the copy is probably limited by PSRAM bandwidth and cache refills, not by instruction count [CALC, ASSUMED];
   - the S3 vector unit (PIE) is a lazily-saved coprocessor whose use in interrupt context is unsafe without explicit handling [ASSUMED — see §5.1, to be confirmed against IDF 5.4.1].
4. The most interesting direction is **not** SIMD but **where LVGL's render band lives** (PSRAM today). It is a placement and measurement question, to be settled by benchmarking.
5. The time spent in `display_bounce_empty` also competes with the audio render task on core 0. **Audio headroom, not frame rate, is the metric that matters most** and is the one that must be protected.
6. **Recommended next step:** a lightweight baseline measurement campaign (§6) using instrumentation that already exists. Optimization work should be reconsidered only if that baseline shows a bounded, reproducible problem.

Classification summary (details in §5):

| Class | Candidates |
|---|---|
| **Promising: worth benchmarking** | LVGL render-band placement and size (C-5). Characterising the bounce-callback worst case (C-0, a measurement rather than an optimization). |
| **Conditional** | Bounce-copy prefetch or async DMA (C-3); data-cache configuration (C-4); LVGL RGB332 blend via the ASM hook (C-7); sprite loop restructuring (C-8); T-Deck conversion/transfer overlap (C-10); scrolled-row misalignment (C-2b); framebuffer-mode alternative (C-13). |
| **Low value** | PIE in the bounce copy (C-1); `memset` of `sprite_ids` (C-9); text-layer rasteriser (C-11); `bb_invalidate_cache` (C-12); `lv_flush_cb_8b` as arithmetic (C-6). |
| **Already optimized** | Pixel-format handling on the RGB path (C-14); LCD DMA, alignment and bounce structure for the unscrolled case (C-2a, C-15). |

## 2. Existing display architecture

All line references are to commit `36514384` and may drift.

### 2.1 Data flow (ESP32-S3, RGB panel)

```
 LVGL (task, core 1, MicroPython scheduler)           Python / VM drawing (task, core 1)
   renders band into lv_buf  (PSRAM, 80,640 B)          writes bg / bg_tfb / sprite RAM
        │ lv_flush_cb_8b: row-wise memcpy                   │
        ▼                                                   ▼
   bg  (PSRAM, 1152×700 = 806,400 B, RGB332)    bg_tfb (PSRAM, 1024×600 = 614,400 B)
        │  bg_lines[y] -> per-line scroll pointer              │  TFB_pxlen[y] valid bytes
        └───────────────────────┬──────────────────────────────┘
                                ▼
   display_bounce_empty()  — LCD-driver bounce interrupt, 12 scanlines per call
     1. memcpy bg row      -> bounce buffer (internal RAM)
     2. memcpy bg_tfb span -> bounce buffer (if text layer active)
     3. per-pixel sprite overlay + collision bits (internal-RAM sprite_ram)
                                ▼
   ESP-IDF esp_lcd RGB driver: GDMA bounce buffer -> LCD_CAM peripheral -> 8 data pins + sync
   vsync interrupt: display_frame_done -> display_frame_done_generic (scroll tables, mouse sprite, vsync_count)
```

### 2.2 Components and where they live

| Component | Location | Role |
|---|---|---|
| Panel setup, callbacks, display task, fps/GPU-usage report | [esp32s3_display.c](../../tulip/esp32s3/esp32s3_display.c) (callbacks 39–40, 174–175; config 105–171; report 198–216) | **Below** the HAL. ESP32-S3 specific. |
| T-Deck SPI panel | [tdeck_display.c](../../tulip/esp32s3/tdeck_display.c) (loop ~136–162) | Below the HAL. Variant board. |
| SDL desktop display | [unix_display.c](../../tulip/shared/desktop/unix_display.c) (texture format 309; bounce call 209) | Below the HAL. Windows/Unix. |
| Composition (`display_bounce_empty`, scroll tables, sprites, text layer, screenshot) | [display.c](../../tulip/shared/display.c) (bounce 236–300; frame-done ~180–205; tfb update 306; flush 1058; allocation 1216–1246) | **Shared** across all platforms, with `#ifdef ESP_PLATFORM` sections inside. |
| Constants | [display.h](../../tulip/shared/display.h) (`DEFAULT_PIXEL_CLOCK_MHZ` 140, `BOUNCE_BUFFER_SIZE_PX` 141) | Shared. |
| Task and core layout | [tasks.h](../../tulip/esp32s3/tasks.h) | ESP32-S3. |
| Pixel clock and porches per board | [pins.h](../../tulip/esp32s3/pins.h) | ESP32-S3. |
| LVGL (vendored in-tree, v9.1.x) and Tulip RGB332 blend | `lv_binding_micropython_tulip/lvgl/…/lv_draw_sw_blend_to_rgb332.c`, `lv_binding_micropython_tulip/lv_conf.h` | Third-party. Not to be modified by a performance task without a separate decision. |

### 2.3 Framebuffer organisation and pixel format

- **Pixel format:** RGB332, 1 byte per pixel, defined by `#define RGB332` in `display.h` [SRC]. LVGL is configured with `LV_COLOR_FORMAT_RGB332` and `LV_COLOR_DEPTH 8` (`display.c` ~1161, `lv_conf.h`) [SRC]. The RGB panel is run with `data_width = BYTES_PER_PIXEL*8` (8 data lines), other data pins held low [SRC].
- **Panel mode:** `flags.no_fb = 1`, `num_fbs = 0`, `bounce_buffer_size_px = H_RES*12`, `psram_trans_align = 64`, `bb_invalidate_cache = 0` [SRC]. This is the "bounce buffer only" mode, in which ESP-IDF expects the callback to produce the pixels, "possibly converting on the fly from a PSRAM buffer" [DOC: ESP-IDF RGB LCD driver documentation, bounce-buffer section].
- **Geometry:** 1024 × 600 visible (T-Deck 320 × 240), background 1152 × 700 including a 128 × 100 off-screen margin used for hardware-style scrolling [SRC].
- **Scrolling:** per-line pointers `bg_lines[y]` into `bg`, advanced by `x_offsets/y_offsets/x_speeds/y_speeds` in the vsync interrupt [SRC].
- **Layers composed per scanline:** background, then text-layer span (`bg_tfb`, only the first `TFB_pxlen[y]` bytes), then up to `SPRITES` (32) sprites, then a touch marker [SRC].

### 2.4 Buffers and memory placement

| Buffer | Size | Memory | Source |
|---|---|---|---|
| `bg` | 806,400 B | PSRAM | `display.c` 1216 |
| `bg_tfb` | 614,400 B | PSRAM | `display.c` 1220 |
| `lv_buf` (LVGL band, PARTIAL mode) | 80,640 B (`bg` size / 10) | **PSRAM** | `display.c` 44, 1218 |
| `sprite_ram` | `SPRITE_RAM_BYTES` (32,768 B) | Internal | `display.c` 1224 |
| `sprite_ids`, sprite descriptors, `collision_bitfield`, `TFB_pxlen` | about 1 to 2 KB each | Internal | `display.c` 1223–1232 |
| `TFB`, `TFBf`, `TFBfg`, `TFBbg` | `TFB_ROWS × TFB_COLS` each | Internal | `display.c` 1235–1238 |
| `bg_lines`, scroll tables | `V_RES` entries each | Internal | `display.c` 1241–1246 |
| Bounce buffers (2) | 12 × 1024 = 12,288 B each [CALC] | Internal (driver-allocated, DMA-capable) | ESP-IDF driver |

### 2.5 Memory and cache configuration relevant to display

From `tulip/esp32s3/boards/sdkconfig.tulip`, the N32R8 board configuration and the MicroPython ESP32 sdkconfig fragments [SRC]:

- 240 MHz CPU, octal PSRAM (`SPIRAM_MODE_OCT`) at 120 MHz, 32 MB octal flash.
- `SPIRAM_FETCH_INSTRUCTIONS=y` and `SPIRAM_RODATA=y`: **instructions and read-only data are also served from PSRAM through the cache.** Code fetch therefore competes with display pixel reads on the same bus and cache.
- `LCD_RGB_ISR_IRAM_SAFE=n`: the LCD interrupt can be delayed while the flash cache is disabled (for example during flash writes). This is a robustness property, not an optimization candidate, but it affects the interpretation of any timing measurement.
- `LCD_RGB_RESTART_IN_VSYNC=y`: the driver restarts the frame on an underrun in the vsync handler.
- `COMPILER_OPTIMIZATION_PERF=y`, `FREERTOS_HZ=1000`, `FREERTOS_GENERATE_RUN_TIME_STATS=y`, `SPIRAM_CACHE_WORKAROUND=y`, `SPIRAM_USE_CAPS_ALLOC=y`.
- ESP-IDF version pinned in `dependencies.lock`: **5.4.1** [SRC]. The data-cache size and line size actually configured for this build were **not verified** [ASSUMED].

### 2.6 Cores, priorities and interrupt contexts

| Context | Core | Priority | Source |
|---|---|---|---|
| Display task (`run_esp32s3_display`) | 0 | minimum | `tasks.h` |
| LCD bounce and vsync callbacks | Interrupt on the core where the panel was created; by construction the display task's core, **0** [ASSUMED — confirm by measurement] | Above all tasks | `esp32s3_display.c`, ESP-IDF driver |
| AMY render task | **0** | `ESP_TASK_PRIO_MAX - 1` | `amy.h` 1748; `i2s.c` 459 |
| AMY fill-buffer / I2S task | 1 | `ESP_TASK_PRIO_MAX - 1` | `amy.h` 1750; `i2s.c` 463 |
| MicroPython VM task (also LVGL, `display_tfb_update`, sprite registration) | 1 | `MIN+1` | `tasks.h` |
| Sequencer task | 0 | `MAX-1` | `tasks.h` |
| Touch task | 0 | `MIN+1` | `tasks.h` |

Consequence [CALC from the above]: the bounce callback runs fifty times per frame and, if it is on core 0, **preempts the AMY render task** for the whole of each call. Its duration therefore feeds directly into audio scheduling latency. `tasks.h` itself notes that things on core 0 "will be slower".

### 2.7 What remains in the future native Modula architecture

This is partly an open question, so the classification is deliberately conservative.

| Component | Expected to remain? | Basis |
|---|---|---|
| ESP32-S3 RGB panel setup and callbacks (below the HAL) | **Yes** (hardware target) | `ROADMAP.md`: ESP32-S3 is the hardware target. |
| LVGL and its software renderer | **Yes** | The native Windows path already uses LVGL via SDL (`MODULA_NATIVE_LVGL`); `docs/audit/M1_004A_ARCHITECTURE.md` lists display and input as current UI requirements. |
| `lv_flush_cb_8b` / band buffer concept | Probably, in some form. The ESP32 native flush design is not yet defined [ASSUMED]. | Follows from LVGL retention. |
| Scroll tables, sprites, text layer (`TFB`, `bg_tfb`), `display_tfb_update` | **Unlikely.** They are tied to the VM and its Python bindings, which `ROADMAP.md` schedules for gradual removal. `MODULA_NATIVE_LVGL` already excludes them. | `ROADMAP.md`; `display.c` `#ifndef MODULA_NATIVE_LVGL` blocks. |
| `display_bounce_empty` as a function | Retained as long as the bounce-buffer mode is retained; its sprite and text portions are legacy. | |
| T-Deck SPI path | Undetermined; a variant board. | |
| SDL / Windows display | Retained, but desktop timings are **not** hardware evidence. | |

Consequence: optimization effort spent on sprites and the text rasteriser has a short expected lifetime. Effort on LVGL placement and the bounce hot path has a longer one.

## 3. HAL boundary assessment

The brief requires any processor-specific optimization to sit **below** the display HAL and to leave the HAL contract and application code untouched.

What the code offers:

- **Platform glue is separated** per target (`esp32s3_display.c`, `tdeck_display.c`, `unix_display.c`) and calls into shared composition through the `display.h` entry points [SRC]. This is a usable boundary for panel and DMA configuration.
- **Composition is not below the HAL.** `display_bounce_empty` lives in shared `display.c`, is `IRAM_ATTR`, and is called from four different contexts [SRC]:
  1. the ESP32-S3 bounce interrupt (`esp32s3_display.c` 39–40);
  2. the T-Deck display task (`tdeck_display.c` ~150);
  3. the SDL display loop (`unix_display.c` ~209);
  4. the screenshot routine, from task context, into a PSRAM destination (`display.c` ~670).
- **There is no "compose one row" primitive** that a platform could override. A processor-specific row copy would have to be selected inside `display.c` under `#ifdef ESP_PLATFORM`, or require a new internal hook.
- **One function serves interrupt and task contexts.** Any optimization valid only in interrupt context (or only in task context) cannot be dropped in without a context check. This matters for PIE (§5.1).

**Limitation, documented without proposing a change:** the current HAL does not provide a clean place for ISA-specific row composition. Optimizations confined to panel configuration (cache, alignment, buffer placement, clocks) fit below the HAL; optimizations inside the compose routine would touch shared code. An optional internal helper behind the existing function, with a portable C fallback, would be the least intrusive route if it is ever justified. That is a design decision for a later task and is **not** proposed here.

## 4. Theoretical estimates (not measurements)

All values in this section are **[CALC]** from source constants, using the stated assumptions. They exist to size the problem and to choose what to measure, not to claim performance.

### 4.1 Frame timing

Assumptions: the board uses the default 28 MHz pixel clock (`DEFAULT_PIXEL_CLOCK_MHZ`); R11 porches are `HSYNC` 16 + 210 + 30 and `VSYNC` 10 + 22 + 13 (`pins.h`), i.e. 1280 clocks per line and 645 lines per frame (the sums of porch, pulse and active periods; the board constants were not re-derived).

| Quantity | Value |
|---|---|
| Clocks per frame | 1280 × 645 = 825,600 |
| Frame period | ≈ 29.5 ms (≈ 34 frames/s) |
| Bounce calls per frame | 600 / 12 = 50 |
| Frame-averaged time between bounce calls | ≈ 590 µs (matches the formula used by the existing GPU-usage report, `esp32s3_display.c` 202) |
| Active-pixel-only time to drain one 12-row bounce buffer | 12,288 px / 28 MHz ≈ 440 µs |
| Panel data rate | 28 MB/s (8 bits per clock) |

The usable budget per bounce call is therefore roughly **0.44 to 0.59 ms**. Because there are two buffers, the effective deadline is about one buffer period. The exact margin depends on driver internals and must be measured.

### 4.2 Memory traffic

| Traffic | Estimate | Assumption |
|---|---|---|
| CPU reads from PSRAM for the background copy | 614,400 B/frame ≈ **21 MB/s** at 34 fps | Unscrolled or scrolled alike; 1024 bytes per scanline. |
| Additional reads for the text overlay | up to 614,400 B/frame more (≈ 21 MB/s) when the screen is full of text | `TFB_pxlen[y]` bytes per line. |
| Writes to internal bounce buffers | 28 MB/s | Always. |
| LVGL band traffic (PSRAM) | Render read-modify-write plus flush copy: up to about 3× the dirty-area byte count through PSRAM per refresh [ASSUMED] | Depends on the LVGL workload; opaque fills may write only. |
| Code and rodata fetched from PSRAM | Unknown | `SPIRAM_FETCH_INSTRUCTIONS`, `SPIRAM_RODATA`. |

### 4.3 Sensitivity of the bounce copy to effective PSRAM bandwidth

The effective bandwidth a CPU achieves reading cold PSRAM data through the cache is **not known** for this build. The table only shows how strongly the answer depends on it.

| Assumed effective read rate | Time to copy 12 rows (12,288 B) | Fraction of the 440 µs budget |
|---|---|---|
| 30 MB/s | ≈ 410 µs | ≈ 93 % |
| 60 MB/s | ≈ 205 µs | ≈ 47 % |
| 100 MB/s | ≈ 123 µs | ≈ 28 % |

These rates are illustrative **[ASSUMED]**, not data. If the real figure is near the low end, the callback is memory-bound with little headroom, and instruction-level tuning cannot help. If it is near the high end, there is ample slack and no optimization is needed. Either way the first action is to measure.

The ESP-IDF documentation for this mode states that PSRAM bandwidth is shared between CPU cores and the LCD DMA, and that a copy that is too slow produces a shifted image [DOC]. This confirms the risk category but not its magnitude on this board.

### 4.4 T-Deck (SPI) wire time

320 × 240 × 16 bit = 1,228,800 bit per frame; at the configured 80 MHz SPI clock (`pins.h` 20) the wire time is ≈ 15.4 ms/frame [CALC], so ≈ 65 frames/s at best. The path is bounded by the SPI link, not by the RGB332-to-RGB565 table lookup (§5.10).

## 5. Optimization candidates

Each entry states the relevant functions, why an optimization could help, and a classification. Numbers refer to §4 and are not measurements.

### 5.0 C-0: Bounce-callback worst-case characterisation — **Promising (measurement, not an optimization)**

- Functions: `display_bounce_empty`, `esp32s3_display_bounce_empty`, `display_frame_done_generic`.
- Why: the existing instrumentation reports only a **mean** (`bounce_time / bounce_count`, `esp32s3_display.c` 198–216) [SRC]. Underruns are caused by the **worst case**, which is currently unmeasured (audit item GFX-004 in `docs/audit/CODE_AUDIT.md`). Without it no optimization can be justified or compared.
- Existing counters (`bounce_time`, `bounce_count`, `vsync_count`) are plain, unsynchronised variables shared between interrupt and task context; `docs/hardening/DIAGNOSTICS_CONTRACT.md` already marks them as legacy diagnostics needing review. A new measurement must not copy that pattern (see §6).

### 5.1 C-1: PIE/SIMD in the bounce copy — **Low value**

- Functions: the two `memcpy` calls in `display_bounce_empty` (`display.c` 249–250).
- Potential benefit: 128-bit PIE loads and stores move 16 bytes per instruction instead of 4. AMY already uses PIE for an FM scratch block in `amy/src/algorithms.c` (~78–120) [SRC].
- Why it is low value here:
  1. The copy source is cold PSRAM data (806 KB background against a small data cache). Time is dominated by cache-line refills and bus availability, not by load/store instruction count [CALC, ASSUMED]. Wider loads do not fetch data faster.
  2. **Interrupt-context safety.** The PIE register file is a coprocessor state saved lazily per task by the FreeRTOS port. Using it from an interrupt handler, without saving and restoring state, can corrupt the interrupted task's PIE state or fault. AMY's use is in a task, which is a different situation. **[ASSUMED]** — this study did not read the IDF 5.4.1 coprocessor-handling code; any future attempt must confirm it first.
  3. PIE loads and stores force 16-byte alignment (the low address bits are dropped), so scrolled rows with an arbitrary byte offset (§5.2) would need explicit alignment handling.
  4. The same function also runs in task context (§3), so a context check would be required.
- Revisit only if C-0 shows the callback is instruction-bound rather than memory-bound.

### 5.2 C-2: Row alignment

- **C-2a, unscrolled case: Already optimized.** `bg` is allocated with 32-byte alignment [SRC], and the row stride is 1152 bytes (a multiple of 128). With zero scroll offset every source row is aligned, the destination bounce buffer is driver-aligned, and `psram_trans_align` is already 64 [SRC]. The standard libc copy handles this efficiently.
- **C-2b, scrolled case: Conditional.** With a non-zero `x_offsets[y]` the source pointer `bg_lines[y]` has an arbitrary byte alignment, so the copy takes the library's slower unaligned path. Whether the cost matters depends on how often scrolling is used on the retained path; scrolling is part of the legacy layer (§2.7). Which `memcpy` implementation is linked (ROM or newlib) was not verified [ASSUMED].

### 5.3 C-3: Bounce-copy prefetch or asynchronous DMA copy — **Conditional**

- Idea: the next bounce's rows are known ahead of time (the scroll tables are fixed per frame). A background mechanism (ESP-IDF `esp_async_memcpy`, GDMA-driven, or a cache prefetch) could stage PSRAM rows into internal RAM before the callback runs, turning a blocking PSRAM read in the interrupt into a short internal copy.
- Benefit if memory-bound: could cut interrupt time substantially, because the CPU would stop being the one that waits on PSRAM.
- Risks and unknowns: PSRAM alignment requirements for GDMA transfers (16/32/64 bytes depending on configuration) conflict with arbitrary scroll offsets [DOC, to be confirmed for IDF 5.4.1]; DMA completion handling in interrupt context; additional internal-RAM staging memory; the DMA competes for the same PSRAM bandwidth that is already the suspected limit, so it may move the wait without removing it; significantly more complexity and a new failure mode.
- Condition: only if C-0 shows the callback worst case is too close to the deadline **and** a PSRAM-bandwidth microbenchmark shows DMA copy is faster than CPU copy under realistic contention.

### 5.4 C-4: Cache configuration — **Conditional**

- Functions: none; this is configuration (data cache size, line size, instruction cache). The build's current values were not verified [ASSUMED].
- Why it could matter: with `SPIRAM_FETCH_INSTRUCTIONS` and `SPIRAM_RODATA`, code and read-only data share the cache with display reads. A larger data cache or a different line size changes both refill efficiency and contention.
- Why conditional: it is a build-level setting with system-wide effects (internal RAM budget, other subsystems), and a benchmark must show a gain without hurting audio. Build configuration is outside this study.

### 5.5 C-5: LVGL render-band placement and size — **Promising: worth benchmarking**

- Functions: `display_init` allocation of `lv_buf` (`display.c` 1218), `LV_BUF_BYTES` (`display.c` 44), `lv_flush_cb_8b` (`display.c` 1058).
- Observation [SRC]: LVGL renders into an 80,640-byte band located in **PSRAM**, then `lv_flush_cb_8b` copies each row to `bg`, which is also in PSRAM. Every LVGL-drawn byte can therefore cross the PSRAM bus several times (render read-modify-write for blended content, then flush read, then flush write) [CALC/ASSUMED], at the same time as the display callback needs read bandwidth from the same memory.
- Candidate: place the band in internal RAM (possibly with a smaller band) so render and flush-read traffic does not use PSRAM.
- Expected benefit: reduced PSRAM contention during LVGL activity, which should reduce the risk of bounce underruns and render time. Magnitude **unknown**.
- Risks: internal RAM is scarce and shared with WiFi, USB, the VM and DMA buffers; a smaller band means more bands per refresh, each re-traversing LVGL's object tree, which may cost more CPU; pixel output must remain identical.
- Implementation complexity: low, localized to buffer allocation and the `LV_BUF_BYTES` constant. It needs no processor-specific instructions and keeps a portable C implementation.
- Required validation: pixel-identical screenshots against a baseline; band-size sweep with the measurements from §6 (LVGL refresh time, bounce worst case, vsync jitter, internal-heap headroom at start-up and under load, audio underruns).
- Caveat: confirm LVGL's use on the ESP32 native path before investing, since the native flush design is not yet defined (§2.7).

### 5.6 C-6: `lv_flush_cb_8b` copy — **Low value (as arithmetic)**

- The routine is a row-wise `memcpy` (`display.c` 1058–1069) [SRC]. Rows cannot be coalesced because the source stride (band width) differs from the destination stride (1152). The copy is already a library call; an ISA-specific version would not change the bus traffic. The real lever is the memory placement in C-5.

### 5.7 C-7: LVGL RGB332 blend routines via the assembly hook — **Conditional**

- Functions: the solid fill, opacity, mask and image blend paths in `lv_draw_sw_blend_to_rgb332.c` (fill ~139; image ~241–300) [SRC].
- Observations [SRC]: the opaque fill is a 16-byte unrolled **byte-store** loop (no `memset`); opaque RGB332 image blend uses `memcpy`; opacity and mask paths use per-pixel `lv_color_8_8_mix`. The file provides assembly hooks (`LV_DRAW_SW_ASM_CUSTOM`, `LV_DRAW_SW_COLOR_BLEND_TO_RGB332*`), but the tree ships only Arm NEON and Helium implementations, none for ESP32-S3.
- Potential benefit: wider stores for fills (32-bit or PIE) and a vectorised alpha mix. This runs in the VM task (core 1), where PIE use is permitted in the same way AMY uses it in a task [ASSUMED].
- Existing vendor work: Espressif's `esp_lvgl_port` advertises ESP32-S3 SIMD blend routines through the same custom-include hook [DOC: esp_lvgl_port README]. **Whether they cover RGB332 is unverified and probably not** (RGB565 and ARGB8888 are the formats named) [ASSUMED]. Check before assuming this is "free".
- Why conditional: only worthwhile if the LVGL render time on core 1 is shown to be a bottleneck (frame latency, or CPU competition with the VM). Enabling the hook needs a `lv_conf.h` change and out-of-tree blend code; LVGL itself is vendored third-party code and must stay unmodified.

### 5.8 C-8: Sprite composition loop — **Conditional (legacy)**

- Function: the sprite section of `display_bounce_empty` (`display.c` ~253–294).
- Observations [SRC]: it is a per-pixel byte loop, with an alpha test, a store, collision-bit update and ID write per opaque pixel, executed in interrupt context for up to 32 sprites on every row. The column loop bound is `sprite_x + sprite_w`, **not** clamped to `H_RES`, so a sprite whose width extends far beyond the right edge still iterates its full width doing nothing; its worst case is bounded only by the registered width. This is a WCET observation, not a defect report, and registration limits were not re-audited here.
- Better levers than SIMD (not implemented): clamp the loop bound; skip sprites whose row range does not intersect the current row before any other work; avoid per-row `sprite_ids` clearing when no sprite touches the row.
- Why conditional: the sprite layer is VM-bound legacy that `ROADMAP.md` expects to disappear. Spending effort here has a short lifetime unless the worst case from C-0 is dominated by sprites.

### 5.9 C-9: Per-row `memset(sprite_ids, 255, H_RES)` — **Low value**

- 1 KB of internal RAM per row when any sprite is active (12 KB per callback). Internal RAM is fast; the cost is estimated at a few microseconds per callback [CALC, ASSUMED]. Only worth revisiting as part of C-8.

### 5.10 C-10: T-Deck RGB332 to RGB565 conversion and transfer overlap — **Conditional (variant board)**

- Function: the loop in `tdeck_display.c` (~136–162) converts through the 256-entry table `rgb332_rgb565_i` (`display.c` 90) [SRC].
- Observation [SRC, inferred from control flow]: for each 12-row chunk the loop composes pixels, **waits for the previous transfer to finish**, converts into the same `bb565` buffer, then queues the next transfer. Conversion therefore appears not to overlap with the transfer of the previous chunk, whereas composition does. A second conversion buffer would allow overlap. This is a pipelining change inside the platform file, not a SIMD change. The completion-notification mechanism (`tdeck_trans_done`) was not traced.
- Bound: wire time is ≈ 15.4 ms/frame (§4.4); the conversion of 76,800 pixels is likely small compared with that [CALC, ASSUMED]. Benefit is therefore bounded by SPI wire time.
- Conditional on the T-Deck remaining a supported target.

### 5.11 C-11: Text-layer rasteriser `display_tfb_update` — **Low value**

- It already has hand-unrolled glyph handling, and the code comment records that the unrolled version was 1.5× faster than loops on the ESP32-S3 [SRC; the measurement itself is not available here]. It runs in the VM task, not in the interrupt, and it is part of the legacy text layer (§2.7).

### 5.12 C-12: `bb_invalidate_cache` — **Low value**

- The driver option exists and is set to 0 [SRC]. ESP-IDF guidance warns that enabling it can produce slight corruption when another core writes to the frame buffer [DOC]. Here `bg` is written by the LVGL flush on core 1, so enabling it carries a correctness risk for an unmeasured gain.

### 5.13 C-13: Frame-buffer mode instead of callback composition — **Conditional (architectural; documented only)**

- Idea: use a full PSRAM frame buffer so the driver performs the PSRAM-to-bounce copy and the composition (text, sprites) happens in task context, where wider instructions are permitted.
- Why it is not proposed: it changes the architecture, adds a 614 KB write path to a PSRAM buffer that the LCD DMA will also read, shifts rather than removes the PSRAM bandwidth demand, and the driver's own copy still executes in interrupt context. Recorded only so that the option is not rediscovered as new.

### 5.14 C-14: Pixel-format conversion on the RGB path — **Already optimized**

- RGB332 is used from LVGL through `bg` to the panel pins with no conversion [SRC]. There is nothing to accelerate on the ESP32-S3 RGB path. Conversion exists only on the T-Deck (C-10) and in the desktop SDL texture upload (ARGB8888, `unix_display.c` 309), which is not an ESP32-S3 concern.

### 5.15 C-15: DMA, alignment and structure of the existing bounce design — **Already optimized**

- Display output already uses the driver's GDMA with two internal-RAM bounce buffers, 64-byte `psram_trans_align`, and a callback that writes into internal memory [SRC]. The design is the documented ESP-IDF mechanism for this use. `docs/audit/CODE_AUDIT.md` lists partial LVGL rendering, RGB332 storage and DMA bounce buffers as positive design features.

### 5.16 Candidate summary

| ID | Candidate | Classification | Fits below HAL? | Needs measurement first? |
|---|---|---|---|---|
| C-0 | Callback worst-case characterisation | **Promising** (measurement) | n/a | It is the measurement |
| C-1 | PIE in the bounce copy | Low value | Partly (inside shared `display.c`) | Yes |
| C-2a | Aligned row copy (unscrolled) | Already optimized | Yes | No |
| C-2b | Misaligned row copy (scrolled) | Conditional | Partly | Yes |
| C-3 | Prefetch or async DMA copy | Conditional | Partly | Yes |
| C-4 | Cache configuration | Conditional | Yes (build config) | Yes |
| C-5 | LVGL band placement and size | **Promising** | Yes (allocation, localized) | Yes |
| C-6 | `lv_flush_cb_8b` copy | Low value | n/a | n/a |
| C-7 | LVGL RGB332 blend via hook | Conditional | Yes (hook) | Yes |
| C-8 | Sprite loop | Conditional (legacy) | Partly | Yes |
| C-9 | `sprite_ids` clear | Low value | n/a | n/a |
| C-10 | T-Deck conversion and overlap | Conditional | Yes | Yes |
| C-11 | Text rasteriser | Low value | n/a | n/a |
| C-12 | `bb_invalidate_cache` | Low value | n/a | n/a |
| C-13 | Frame-buffer mode | Conditional (architectural) | No | Yes |
| C-14 | Pixel conversion on RGB path | Already optimized | n/a | n/a |
| C-15 | DMA, alignment, bounce structure | Already optimized | n/a | n/a |

## 6. Measurement strategy

The goal is a lightweight, reproducible method that tells a future engineer whether any display optimization is justified. It must not itself disturb audio.

### 6.1 Principles

- Measure on **real ESP32-S3 hardware**. Desktop (SDL) timings are not evidence for the S3.
- Record for every run: ESP-IDF version (5.4.1 per `dependencies.lock`), Git SHA, dirty state, board and pixel clock, `sdkconfig` hash, cache settings, PSRAM mode and speed, and workload.
- Keep **theoretical estimates and measured results in separate tables**. A measured result needs a count of samples, the statistic reported, and the instrumentation overhead.
- Use instrumentation in internal RAM that does not allocate, log or take locks inside the interrupt. Do not print from the callback. Accumulate fixed-size counters in the interrupt and read them from a task.
- Avoid the shared-plain-variable pattern criticised in `docs/hardening/DIAGNOSTICS_CONTRACT.md`: use a single-writer scheme (the interrupt writes, the task reads a consistent snapshot, for example by a sequence counter).

### 6.2 Metrics and methods

| Metric | Method | Notes |
|---|---|---|
| **CPU cycles per scanline / per pixel** | Read the CPU cycle counter at entry and exit of `display_bounce_empty`; divide by rows and pixels. | The 32-bit counter wraps about every 17.9 s at 240 MHz, which is harmless for per-call deltas. Reads are per-core; read on the same core. |
| **Display callback execution time** | Same counter. Record min, mean, max and a coarse histogram (for example 16 fixed buckets) in internal RAM; measure `display_frame_done_generic` separately. | The existing mean-only report is the starting point. |
| **Worst-case execution time** | Maximum of the above over long runs (minutes to hours) under the stress workloads in §6.3. Cross-check with a logic analyzer: toggle a spare GPIO at callback entry and exit. | A short test cannot establish a WCET; report it as "maximum observed". |
| **CPU utilisation per core** | FreeRTOS run-time statistics (`CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS=y` is already set) plus interrupt time accumulated from the cycle counter, reported per core. | Interrupt time is not attributed to tasks by run-time stats; account for it separately. |
| **Memory bandwidth** | (a) Synthetic: timed `memcpy` of 12 KB PSRAM-to-internal in a quiet system and again while the other core generates PSRAM traffic; (b) application level: bytes moved per frame from the §4.2 table multiplied by the measured frame rate. | Gives the real effective rate to replace the assumptions in §4.3. |
| **Frame rate and frame latency** | Count vsync callbacks per second; measure the vsync-to-vsync interval (mean, jitter, maximum). For end-to-end latency, drive a GPIO on the event and capture the panel with a camera or light sensor on a scope. | Verify that exactly 50 bounce callbacks occur between consecutive vsyncs; a different count signals desynchronisation. |
| **Underrun detection** | Callbacks-per-frame count; vsync-to-vsync jitter; visual shift detection on a test pattern; the driver's vsync restart behaviour (`LCD_RGB_RESTART_IN_VSYNC`). | The driver is not known to provide a public counter [ASSUMED]; infer from the counts and the pattern. |
| **Audio underruns under display load** | Run an audio loopback or underrun-counter method (the project's M0 audio documents describe loopback measurement) while the stress workloads run; log AMY/I2S underrun messages (`i2s.c` prints on short writes). | Pass or fail is a count of underruns across a stated duration, not an average. |

### 6.3 Workloads

Run each for a fixed duration with identical content between builds:

1. Idle UI (LVGL screen, no animation).
2. Full-screen LVGL animation (worst-case band traffic).
3. Text layer full of characters (maximum overlay reads), if the legacy layer is still present.
4. 32 sprites active at maximum size and at screen edges (exercises the unclamped column loop).
5. Scrolling active (misaligned source rows).
6. VM-heavy Python workload on core 1 (code/rodata fetch and heap traffic in PSRAM).
7. All of the above while AMY renders a dense, representative patch, and while flash or NVS writes occur (checks the effects of `LCD_RGB_ISR_IRAM_SAFE=n`).

### 6.4 Acceptance criteria for any future optimization

An optimization is justified only if repeated measurements on hardware show **all** of the following:

- a measurable improvement in the chosen metric (callback maximum, frame jitter or audio underrun count), beyond run-to-run noise (state the number of runs and the spread);
- pixel-identical output against the portable C implementation (screenshot comparison on a fixed pattern set);
- no increase in audio underruns or audio scheduling latency;
- no increase in internal RAM use that endangers other subsystems;
- a portable C fallback is retained and selected by configuration.

## 7. Recommendation

1. **Do not implement any ESP32-S3 display optimization now.** There is no evidence of a problem, the arithmetic cost is not the likely bottleneck, and the most "obvious" candidate (vector instructions in the bounce callback) has an interrupt-context hazard and a probable memory-bound ceiling.
2. **Measure first.** Plan a baseline campaign (§6) before any optimization task is opened. The first two deliverables are the callback worst case (C-0) and an effective-PSRAM-bandwidth measurement; they replace the assumptions in §4.3.
3. **If a first optimization is ever justified, start with C-5** (LVGL band placement and size). It is low complexity, needs no ISA-specific code, fits below the HAL, and addresses the PSRAM contention that is the most plausible shared cause of both display jitter and audio impact.
4. Treat C-7, C-8, C-10 and C-13 as conditional on measured need and on the retained architecture. Do not spend effort on legacy sprites and text rasterisation unless they dominate the measured worst case.
5. Do not use `bb_invalidate_cache` (C-12) or PIE inside the callback (C-1) without first resolving the hazards above.
6. A conclusion of "no further optimization is worthwhile" remains an acceptable outcome of the baseline campaign.

For the **Promising** optimization candidate:

| | C-5 LVGL band placement and size |
|---|---|
| Expected benefit | Less PSRAM traffic during LVGL rendering; possible reduction in bounce jitter and render time. Magnitude unknown. |
| Risks | Internal RAM pressure; more bands per refresh may increase CPU cost; interaction with WiFi, USB and VM memory. |
| Implementation complexity | Low (allocation and constant). |
| Required validation | Pixel-identical screenshots; band-size sweep; §6 metrics including audio underruns; internal heap headroom at idle and under load. |

C-0 is a measurement task. Its risk is the instrumentation itself, which must meet the no-allocation, no-logging, no-lock requirement in the interrupt.

## 8. Unverified items and limits of this study

- No ESP32-S3 hardware, build, benchmark or profile was used. **No result in this report is measured.**
- Not verified: the effective PSRAM read throughput; the actual `display_bounce_empty` execution time and worst case; the configured data-cache size and line size; which core services the LCD interrupt; the `memcpy` implementation linked; the per-board pixel clock actually in use; the porch totals beyond the constants cited.
- Not verified against IDF 5.4.1 source: the safety rules for PIE in interrupt context; `esp_async_memcpy` alignment and interrupt-context behaviour; any driver counters for underruns.
- Not verified: whether Espressif's `esp_lvgl_port` SIMD blend covers RGB332 (believed not).
- The native ESP32 display architecture is not defined by `ROADMAP.md`, so the retention table in §2.7 is an expectation, not a decision.
- Sprite registration limits were not re-audited; the sprite worst case in C-8 is stated from the render loop only.
- No third-party content was modified; the LVGL, AMY and ESP-IDF statements come from reading the pinned sources and public vendor documentation.

## 9. References

First-party source (commit `36514384`):

- [tulip/esp32s3/esp32s3_display.c](../../tulip/esp32s3/esp32s3_display.c)
- [tulip/esp32s3/tdeck_display.c](../../tulip/esp32s3/tdeck_display.c)
- [tulip/esp32s3/tasks.h](../../tulip/esp32s3/tasks.h)
- [tulip/esp32s3/pins.h](../../tulip/esp32s3/pins.h)
- [tulip/esp32s3/dependencies.lock](../../tulip/esp32s3/dependencies.lock)
- [tulip/shared/display.c](../../tulip/shared/display.c)
- [tulip/shared/display.h](../../tulip/shared/display.h)
- [tulip/shared/desktop/unix_display.c](../../tulip/shared/desktop/unix_display.c)
- [lv_binding_micropython_tulip/lv_conf.h](../../lv_binding_micropython_tulip/lv_conf.h)
- [lv_draw_sw_blend_to_rgb332.c](../../lv_binding_micropython_tulip/lvgl/src/draw/sw/blend/lv_draw_sw_blend_to_rgb332.c)

Third-party sources read (not modified):

- [amy/src/amy.h](../../amy/src/amy.h) (task priorities and cores, block size and sample rate)
- [amy/src/i2s.c](../../amy/src/i2s.c) (task creation, DMA configuration, underrun messages)
- [amy/src/algorithms.c](../../amy/src/algorithms.c) (existing PIE use)

Project documents:

- [ROADMAP.md](../../ROADMAP.md)
- [docs/audit/M1_004A_ARCHITECTURE.md](../audit/M1_004A_ARCHITECTURE.md)
- [docs/audit/CODE_AUDIT.md](../audit/CODE_AUDIT.md)
- [docs/audit/PERFORMANCE_BASELINE.md](../audit/PERFORMANCE_BASELINE.md)
- [docs/hardening/DIAGNOSTICS_CONTRACT.md](../hardening/DIAGNOSTICS_CONTRACT.md)
- [docs/tulip_api.md](../tulip_api.md) (`tulip.gpu()`, `tulip.fps()`, `tulip.gpu_log()`)

Vendor documentation consulted online (not stored in the repository):

- ESP-IDF RGB LCD driver documentation, bounce-buffer mode and PSRAM bandwidth notes (v5.3.x and latest).
- Espressif `esp_lvgl_port` README (ESP32-S3 SIMD blend through the LVGL custom-assembly hook).

---

**FEASIBILITY STUDY COMPLETE — NO IMPLEMENTATION**

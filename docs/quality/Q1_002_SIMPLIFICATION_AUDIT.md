# Q1-002 Simplification and Maintainability Audit

Status: static review and five Category A changes. No compilation or runtime validation was performed.
Branch: `quality/simplification`, baseline `93b839b7` (end of Q1-001). Not merged.

Principle: reduce complexity without adding architecture. A proposal is implemented only if it is demonstrably simpler, local, behaviour preserving, and needs no new dependency.

## 1. Reviewed scope

Measured set (30 files, 5,785 NLOC at the baseline): `tulip/windows/*.c,*.h`, `tulip/shared/modula/*`, and in `tulip/shared/`: `amy_connector`, `modtulip`, `display`, `tsequencer`, `tulip_helpers`, `polyfills`, `ui`, `keyscan`, `vm_callbacks`, `tasks`, plus `tulip/esp32s3/main.c`. Vendored and generated files (`lodepng.c`, font tables) are not in the set.

Also inspected, not measured: `tulip/shared/lodepng.c` (vendored), `bresenham.c`, `editor.c`, `u8g2_fonts.c`, `lvgl_u8g2.c` (legacy or vendored-derived), the rest of `tulip/esp32s3/`, and `tulip/shared/desktop/`. Third-party contracts were read in `amy/src` and `micropython/ports` where needed (for example the atomic-section definitions); nothing in a submodule was modified.

Tools: `lizard` 1.26.1 (installed with `pip --user`, used only for measurement, not a project dependency) for lines, cyclomatic complexity and duplicate blocks; a short script that lists functions referenced only at their definition; `git grep` over the tracked tree and submodules to verify that a symbol is unused before removal.

Method note: `lizard` does not run the preprocessor, so code under `#ifdef` branches is counted as written. Where a number would be misleading (the ESP32 and VCV copies in `amy_connector.c`), the text says so.

## 2. Overall finding

The retained native code is already small and direct. Native Windows files are 10 to 250 lines each (`module.c` 108, `juno_module.c` 69, `native_lvgl.c` 78, `win_midi.c` 247, `win_midi_bridge.c` 64); their functions are short, with two exceptions that are conditional-compilation or option-parsing heavy (`main`, `run_midi_worker`). Most complexity is in legacy-oriented shared code (`display_tfb_str` CCN 79, `keyscan.c` conversions CCN 63, the MicroPython bindings in `modtulip.c`) and in the Windows VM path that is scheduled for removal. That limits what can be done safely without a compiler: the opportunities that remain are mostly repeated expressions, duplicated branches and a few unused definitions.

## 3. Proposals

Classification: **A** implement, **B** recommend, **C** defer. Every A item was checked against the Q1-001 constraints in §5.

### Category A — implemented

| ID | Location | Problem | Change | Benefit | Regression risk | Commit |
|----|----------|---------|--------|---------|-----------------|--------|
| A-01 | `amy_connector.c` | `synth_for_osc` and `cv_synth_map` were copied verbatim for the ESP32 and VCV builds; `MAX_CV_SYNTHS` was defined twice more although `amy_connector.h` already defines it; the AMYboard DAC write (8 lines) appeared twice in the ESP32 render hook | One definition under `ESP_PLATFORM \|\| AMYBOARD_VCV`; one `amyboard_cv_write`; duplicate macros removed | 20 lines fewer, two `lizard` duplicate groups removed, one place to change the CV lookup | Low. The shared block compiles in the same configurations as before (the two original blocks were mutually exclusive). `external_cv_render` keeps its single-read snapshots and adds no lock, allocation or blocking call; `amyboard_cv_write` is the same arithmetic and the same I2C call | `8ba24284` |
| A-02 | `display.c` | `bg[((y*(H_RES+OFFSCREEN_X_PX)+x)*BYTES_PER_PIXEL)] ` written out 14 times in two spellings; a permanently true `if(1)`; five `else` blocks holding only a commented-out `fprintf`; `unpack_pal_idx_wide`, an unreferenced copy of `unpack_pal_idx`; a pixel re-read in `blit_alpha` | `BG_PIXEL(x, y)` local macro; dead branches removed; unused function removed (no reference in the tracked tree or any submodule); `blit_alpha` reuses `c` | Net 16 lines fewer, shorter expressions in the hottest bitmap code, one definition of the addressing | Low. Each replacement was generated mechanically and the diff reviewed: argument order, parenthesisation and `+ 0` forms are arithmetically identical for `int` operands. No change to any bounds check. Macro arguments are plain identifiers at every use | `4a79fd38` |
| A-03 | `modtulip.c` | `tulip_midi_out` and `tulip_midi_local` each carried the same bytes-or-list branch, with the Q1-001 length, byte-range and buffer-release handling | `midi_send_arg(arg, send)`; the two bindings are three lines each | Validation and ownership logic exists once; about 10 lines fewer | Low. Both destinations are `void (uint8_t *, uint16_t)` functions in every build that compiles this block. The helper adds one indirect call on a non-real-time VM path | `2e89f8b3` |
| A-04 | `windows/main.c` | `InterlockedCompareExchange(&audio_status, AUDIO_STARTING, AUDIO_STARTING)` used as a read at three sites | `audio_status_get()` beside the variable | The intent (an interlocked read) is stated once | Negligible: same operation and ordering | `916d3600` |
| A-05 | `modtulip.c` | The same two-line scroll-line check was copied into two of the five scroll bindings; the other three had no check | `scroll_line_arg()` used by all five | One definition. **Also a defect fix**: `bg_scroll_y_speed`, `bg_scroll_x_offset` and `bg_scroll_y_offset` indexed the `V_RES`-entry tables with an unvalidated `uint16_t`. Q1-001 (MEM-004) corrected only two of the five; see §6 | Low. Valid lines behave as before; out-of-range lines raise `ValueError` as in the other two bindings | `4b8042fe` |

### Category B — recommended, not implemented

| ID | Location | Proposal | Why not now |
|----|----------|----------|-------------|
| B-01 | `amy_connector.c` | Replace three local `extern void tulip_amy_sequencer_hook(uint32_t)` declarations with an include of `tsequencer.h` | Adds an include chain (`sequencer.h` from AMY, `py/runtime.h`) to a file built for several targets; needs a compile of every target |
| B-02 | `modtulip.c`, `tulip_helpers.c` | Remove local `extern` declarations already provided by headers (`tfb_active`, `tfb_font`, `last_touch_x/y`, `rgb332_rgb565_i`, `compute_cpu_usage`, `display_start/stop`, `last_scan`, `keyboard_send_keys_to_micropython`, `keyboard_grab_ui_focus`) | `modtulip.c` includes `display.h` only for non-AMYBOARD builds, so some externs are required in some configurations; each needs a per-target check |
| B-03 | `modtulip.c` `tulip_tfb_str` | Three identical attribute loops (`TFBf`, `TFBfg`, `TFBbg`) could be one helper | The function is also unchecked (see §6, R-1); fix the bounds first, then simplify, with a functional test |
| B-04 | `display.c` `my_log_cb`, `tdeck_display.c` `check_joy` | Unreferenced debug callback and a stub marked TODO | No reference in the tree, but both are developer or hardware-bring-up hooks; removing them is a maintainer decision, not a simplification |
| B-05 | `windows/main.c` | `play_test_notes` as a step table; `main()` option parsing (CCN 75) extracted from startup | Behaviour on the Windows command line (`return 0/2` from inside the loop) must be re-verified by running every option; needs a Windows build |
| B-06 | `windows/win_midi.c` `run_midi_worker` (CCN 23) | Split input draining, output draining and wait handling | Real-time worker; changes the structure Q1-001 reviewed for join and cleanup; needs a MIDI loopback test |
| B-07 | `modtulip.c` `bg_clear`, `display.c` `display_frame_done_generic` | Use `BG_PIXEL` / a row helper in the remaining spellings | Different forms (`bg_lines`, strides); little gain |

### Category C — deferred

| ID | Proposal | Reason |
|----|----------|--------|
| C-01 | The three `run_amy` variants (ESP32, desktop, VCV) repeat about a dozen AMY hook assignments; a shared config builder would remove them | Cross-target restructuring of startup; every target must be built and started |
| C-02 | `display_tfb_str` (157 lines, CCN 79) and `keyscan.c` `utf8_convert_2xxx` / `scan_ascii` (CCN 63 each) as table-driven code | Large rewrites of legacy text and keyboard paths with no test harness |
| C-03 | The Windows VM path in `main.c` (`run_vm`, `do_repl`, `execute_from_lexer`, about 250 lines under `#ifndef MODULA_NATIVE_LVGL`) | It goes away with the embedded MicroPython; removing it is a migration step, not a simplification |
| C-04 | Splitting `modtulip.c` (about 2,100 lines) by feature | Architectural; the file is the MicroPython module table |

Considered and rejected as not worth a change: the four one-line scroll setters and the drawing bindings that repeat "convert, narrow, call" (a macro would hide the conversions that Q1-001 treats as the risk); `win_midi.c` `win_midi_device_name` (the input and output branches use different WinMM structures); the Windows `tulip_win_midi_output` wrapper (the AMY hook signature differs); `module.c` and `juno_module.c` (already minimal).

## 4. Complexity measurements

First-party measured set, `lizard`, before (`93b839b7`) and after:

| Measure | Before | After | Note |
|---------|--------|-------|------|
| Lines of code (NLOC, whole set) | 5,785 | 5,755 | -30. Diff: 74 insertions, 106 deletions in 4 files |
| Function NLOC (sum over functions) | 4,457 | 4,453 | |
| Functions | 350 | 353 | +4 new helpers, -1 removed function; `lizard` counts each `#ifdef` copy |
| Sum of cyclomatic complexity | 1,651 | 1,652 | Helpers add branches that were already present once per call site |
| Maximum cyclomatic complexity | 79 | 79 | `display_tfb_str`, untouched (C-02) |
| Average cyclomatic complexity | 4.7 | 4.7 | |
| Maximum nesting depth (`lizard` ND) | 61 | 61 | `keyscan.c` `utf8_convert_2xxx` (a 61-long `else if` chain, counted as nesting); untouched (C-02). Average ND 2.1 before and after. `display_set_bg_bitmap_rgba` lost one level (the `if(1)`) |
| `lizard` duplicate rate | 3.04 % | 2.43 % | |
| `lizard` duplicate groups | 10 | 9 | The two ESP32/VCV groups and two `display.c` groups were removed; one new group appears, the four parallel scroll setters |
| Duplicated implementations removed | | 4 | `synth_for_osc`, `cv_synth_map` + `MAX_CV_SYNTHS`, AMYboard DAC write, bytes-or-list MIDI branch |
| Unnecessary dependencies removed | | 0 | No include or module dependency was removable without a compile (B-01, B-02) |
| Unreferenced functions removed | | 1 | `unpack_pal_idx_wide` |

Per-function changes (selected): `tulip_midi_out` and `tulip_midi_local` 13 -> 4 NLOC each; `display_set_bg_bitmap_rgba` CCN 7 -> 6, 18 -> 15 NLOC; `tulip_bg_scroll` CCN 5 -> 3; `tulip_bg_scroll_x_speed` CCN 3 -> 1. These are supporting evidence, not goals: A-05 adds a validation that was missing.

## 5. Q1-001 preservation check

| Q1-001 item | Where touched | Result |
|-------------|---------------|--------|
| Single-read CV mapping bytes, acquire loads of `external_map` | A-01 | Unchanged: `cv_osc_channel`, `synth_channel` snapshot and the `osc_channel`/`synth_channel` locals are intact in both hooks |
| No lock, allocation or blocking call added to the render hook | A-01 | `amyboard_cv_write` is a static function with the same body; the existing 10 ms I2C timeout is unchanged (residual R-4) |
| Length, byte-range and buffer release for MIDI | A-03 | Same functions called in the same order; only the call site moved |
| Validation before narrowing | A-05 | Extended to three more bindings |
| Bounds of the background and sprite buffers | A-02 | `check_dim_xywh` and the per-pixel guards are untouched; `BG_PIXEL` is addressing only |
| Atomic operations, memory ordering, callback lifetime | none | `tsequencer.c`, `sched_claim`, the MIDI queue and `sequencer_retired` were not edited |
| Interlocked reads in `main.c` | A-04 | Same `InterlockedCompareExchange` |

## 6. Residual concerns that must stay open

### From Q1-001 (not resolved, not reclassified)

Q1-A04 (`amy_start` is `void`); Q1-A06 (CORRUPT reload policy); CODE-003, AUD-006, GFX-003 (scheduler drop policy); MIDI-001, MIDI-002 (SysEx single buffer, silent overflow); ARCH-002 (display start wait has no timeout); AUD-001 to AUD-003 and AMY's unchecked `run_midi` allocation (third-party AMY); non-Windows `unix_display_init` ignoring `display_init()`; the ESP32 CV render hook's blocking I2C write (R-4); `mp_obj_new_int(tick_count)` allocation in the sequencer hook after about 144 days; the Python layer (EXC, LIFE, CODE-004).

**Concurrency items remain unvalidated.** The release/acquire publication in `tsequencer.c`, the retired-callback root, the lock-free `sched_claim` from the ESP32 vsync callback, the MIDI queue atomic section and the sprite snapshot rest on code reading and static review only. None was exercised on dual-core ESP32 hardware. Q1-002 did not touch them and does not claim them resolved.

### Newly observed during this review (Q1-001 coverage gaps, not simplification work)

The Q1-001 closure statement that no confirmed High item with an unambiguous local correction remained in the C code was too strong. While factoring the scroll bindings this review found more Python-reachable out-of-bounds writes of the same class as MEM-004, in `modtulip.c`:

| ID | Binding | Defect | Status |
|----|---------|--------|--------|
| R-1 | `tulip_tfb_str` | `x`, `y` narrowed to `uint16_t`, then `TFB[y*TFB_COLS+x+i]`, `TFBf`, `TFBfg`, `TFBbg` written for the whole string length with no bound on `x`, `y` or the length; the get path reads `TFB*[y*TFB_COLS+x]` unchecked | **Open.** Not fixed here: clip or raise on a too-long string is a policy decision. Recommended as a Q1-001 follow-up on `quality/error-handling` |
| R-2 | `tulip_cv_local` (AMYboard, web and VCV builds) | `uint8_t channel` indexes `cv_local_value[2]` and `cv_local_override[2]`; no range check | **Open.** The domain is 0..1 (the VCV `cv_input_hook` already rejects `channel > 1`); a `ValueError` is the consistent fix. Not in the Windows or Tulip ESP32 build |
| R-3 | AMYBOARD_WEB `cv_input_hook` | Indexes `cv_local_value[channel]` without the `channel > 1` guard the VCV variant has | **Open**, same note |
| R-4 | ESP32 `external_cv_render` | Blocking `i2c_master_write_to_device` (10 ms timeout) on the render path | Pre-existing design, recorded in Q1-001 |
| (fixed) | `bg_scroll_y_speed`, `bg_scroll_x_offset`, `bg_scroll_y_offset` | Same class | **Fixed in A-05** because the repeated check was being factored; the fix only adds the existing `ValueError` |

A-05 is the only behaviour change in this branch (out-of-range scroll lines now raise instead of writing out of bounds). It is listed separately in the results report.

## 7. Implementation decisions

- A change was made only where the old and new code could be compared line by line without a compiler: identical expressions, identical branches, or one function body moved. Nothing that depends on preprocessor interaction across targets (B-01, B-02) was touched.
- The `BG_PIXEL` macro was kept local to `display.c`; `modtulip.c` and `display.h` were not given a second definition.
- No symbol was renamed, no repository-wide formatting was done, no public interface changed (`midi_send_arg`, `scroll_line_arg`, `amyboard_cv_write`, `audio_status_get` are file-local).

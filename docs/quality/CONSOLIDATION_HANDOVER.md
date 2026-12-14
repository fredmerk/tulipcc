# Q1-003 — Consolidation Handover

Date: 2026-12-14. Scope: Q1-001 (robustness), Q1-002 (simplification), P1-001 (display feasibility).

**Nothing in this report has been compiled, run or measured.** No build, test or hardware run exists for any of the three branches. This handover adds documentation only. No code audit was repeated; every statement below comes from the existing reports, from `git` metadata, or from the small number of direct checks listed in §10.

## 0. Evidence classes used in this report

| Class | Meaning |
|---|---|
| **IMPLEMENTED** | A source change committed on a branch. Says nothing about whether it compiles or works. |
| **STATIC REVIEW** | Human or agent reading of code, contracts or diffs. Includes the independent reviewer-agent passes. A reviewer agent is not a compiler and not a human sign-off. |
| **EXECUTED** | A build or test actually run. **None exist for these branches.** |
| **UNVALIDATED** | An assumption, expectation or claim that rests on reading only. |

## 1. Branch topology and exact commit references

Verified with `git fetch` and `git rev-list` on 2026-12-14. `main` is `f63664fa` (M1-009C). `origin/modula/m1-009d-native-display` points at the same commit.

```
main f63664fa (M1-009C)
 └─ quality/error-handling: 32 commits ──────────────► 93b839b7  (end of Q1-001 revision 5)
        │                                                │
        │  4 commits (R-1..R-3 + docs)                   │  6 commits (Q1-002 A-01..A-05 + docs)
        ▼                                                ▼
   36514384  quality/error-handling (head)          2eea2a17  quality/simplification (head)
        │  1 commit (P1-001 report)
        ▼
   b5d4e985  perf/p1-001-display-feasibility  (+ this handover commit)
```

| Branch | Head | Ahead of `main` | Behind `main` | Based on |
|---|---|---|---|---|
| `main` | `f63664fa` | – | – | – |
| `quality/error-handling` | `36514384` | 36 | 0 | `main` |
| `quality/simplification` | `2eea2a17` | 38 | 0 | `93b839b7` on `quality/error-handling` |
| `perf/p1-001-display-feasibility` | `b5d4e985`, plus the commit containing this file | 37 (+1) | 0 | `36514384` |
| `modula/m1-004a-dependency-audit` | `4864c4b1` | 2 (not an ancestor of `main`) | 13 | `e719e543` (M1-003) |

Facts that matter for integration:

- `quality/simplification` **contains** the 32 Q1-001 commits up to `93b839b7` but **not** the four later Q1-001 commits. `quality/error-handling` is 4 commits ahead and `quality/simplification` is 6 commits ahead of their merge base `93b839b7`.
- `perf/p1-001-display-feasibility` is **stacked on `quality/error-handling`**. It contains all 36 Q1-001 commits plus one documentation commit.
- All other `origin/modula/*`, `audit-baseline`, `tulip-hardening` and `windows-esp32s3-step1` branches are ancestors of `main` and need no action.
- Working-tree note: an untracked `.vscode/settings.json` exists locally. It is not part of any commit.

## 2. Summary of the three tasks

### 2.1 Q1-001 — Error handling and robustness (`quality/error-handling`)

Static audit of first-party C code with targeted corrections, delivered in six revisions. Documents: [audit](./Q1_001_ERROR_HANDLING_AUDIT.md), [results](./Q1_001_RESULTS.md), [validation](./Q1_001_VALIDATION.md).

- **IMPLEMENTED:** new findings Q1-A01 to Q1-A15 (A04 and A06 not changed, see §6), and corrections of register entries MEM-003 to MEM-008, CODE-001, EXC-006 and GFX-002, plus partial SEC-006 (handle leak only). Highlights: sprite and bitmap bounds (Critical Q1-A08, High Q1-A09, A10), PNG limits, WinHTTP handle leaks, sequencer and deferred-call slot publication (Q1-A12), `tulip.tfb_str`, `tulip.cv_local`, `cv_input_hook` (Q1-A13 to A15), checked Windows waits with `GetLastError()` captured at the call (Q1-A01 to A03, A07), a MIDI queue atomic section and an atomic scheduler claim.
- **STATIC REVIEW:** every code commit read with its callers and callees, AMY and helper contracts checked in the initialized submodules, `git diff --check` clean, and independent reviewer-agent passes on revisions 4, 5 and 6 (one regression found and corrected, `ed388ea3`).
- **Erratum on record:** revision 5 claimed no confirmed Critical or High item remained. That was wrong; revision 6 corrected Q1-A13 to A15, which Q1-002 had found. The binding sweep was pattern driven, not exhaustive.
- **EXECUTED:** nothing.
- Third-party code, submodules, dependency pins and licence files were not changed.

### 2.2 Q1-002 — Simplification (`quality/simplification`)

Five Category A changes, each its own commit. Documents exist **only on that branch**: `docs/quality/Q1_002_SIMPLIFICATION_AUDIT.md`, `Q1_002_RESULTS.md`, `Q1_002_VALIDATION.md`.

| ID | Commit | Change |
|---|---|---|
| A-01 | `8ba24284` | One shared `synth_for_osc` / `cv_synth_map` / `amyboard_cv_write` in `amy_connector.c` |
| A-02 | `4a79fd38` | `BG_PIXEL` macro and dead-code removal in `display.c` |
| A-03 | `2e89f8b3` | `midi_send_arg` shared by `midi_out` and `midi_local` |
| A-04 | `916d3600` | `audio_status_get()` in the Windows `main.c` |
| A-05 | `4b8042fe` | `scroll_line_arg()` for all five scroll bindings (**also a defect fix**, see §3.3) |
| docs | `2eea2a17` | Audit, results, validation |

- **STATIC REVIEW:** hunk-by-hunk review, `git grep` for dead code, an independent reviewer-agent pass of the final diff (no defects reported), `lizard` metrics (NLOC 5,785 to 5,755, duplicate groups 10 to 9, maximum cyclomatic complexity and nesting unchanged). The metrics are static counts, not tests.
- **Deferred proposals:** Category B items B-01 to B-07 and Category C items C-01 to C-04 (listed in `Q1_002_RESULTS.md` §4); none implemented.
- **EXECUTED:** nothing.

### 2.3 P1-001 — Display performance feasibility (`perf/p1-001-display-feasibility`)

One document, [P1_001_DISPLAY_FEASIBILITY.md](../performance/P1_001_DISPLAY_FEASIBILITY.md) (`b5d4e985`). No source change.

- **Conclusion:** no ESP32-S3 display optimization is justified today. The RGB path is RGB332 end to end, so there is no format conversion to accelerate, and the dominant costs are likely PSRAM traffic and callback latency, not arithmetic.
- **Promising (worth benchmarking):** LVGL band placement and size (C-5), plus worst-case characterisation of the bounce callback (C-0, a measurement).
- **Hazards recorded:** PIE/SIMD inside the bounce interrupt (UNVALIDATED: not checked against ESP-IDF 5.4.1), and the HAL boundary, where `display_bounce_empty` lives in shared `display.c` and serves interrupt, task, SDL and screenshot contexts.
- **STATIC REVIEW / UNVALIDATED:** every number is tagged as read, calculated or assumed. **No figure is measured.** The report lists what was not verified, including effective PSRAM throughput, the callback worst case, cache configuration and the core servicing the LCD interrupt.

## 3. Recommended integration order

This is a recommendation. Nothing was merged, rebased or deleted. No integration should happen before the build gate in §3.4.

### 3.1 Order

1. **`quality/error-handling` into `main`.** It holds all Critical and High corrections and the largest set of documentation. It is based on `main` and cannot conflict with it.
2. **`quality/simplification` into `main`**, after step 1 and after the Q1-002 delta checks (§7, group J). It adds A-05, a memory-safety fix that is *not* on `quality/error-handling` (§3.3), so steps 1 and 2 should follow each other closely.
3. **`perf/p1-001-display-feasibility` into `main` last.** After step 1 its only unique content is the P1-001 report and this handover (documentation). Because the branch is stacked on step 1, merging it first would silently merge all of Q1-001; do not do that out of order.
4. **`modula/m1-004a-dependency-audit`: do not merge as is** (§5).

Whether to use merge commits, squash or fast-forward is the repository owner's decision. The roadmap's "reviewed merges" rule applies.

### 3.2 Why this order

- Step 1 carries the highest-severity defects and has no dependency on anything else.
- Step 2 is a behaviour-preserving cleanup plus one fix; it is easiest to review as a delta on top of step 1.
- Step 3 is risk-free for code and contains the handover and the measurement plan, which should land after the validated code.
- Validating the Windows, native and ESP32 builds once on the integrated result is cheaper than validating each branch separately, but only if every failure can be attributed. Keep the two code steps as separate merges so a build break can be bisected to Q1-001 or Q1-002.

### 3.3 A defect fix that exists only on the simplification branch

Observed in this handover by reading `origin/quality/error-handling:tulip/shared/modtulip.c`: `tulip_bg_scroll_y_speed`, `tulip_bg_scroll_x_offset` and `tulip_bg_scroll_y_offset` still take an unvalidated `uint16_t` line and write the `V_RES`-entry scroll tables. `tulip_bg_scroll_x_speed` has an inline check. Q1-002 commit `4b8042fe` (A-05) closes the other three. **If only `quality/error-handling` is merged, MEM-004 stays incomplete.** Record this in the merge description of step 1 and keep step 2 close behind.

### 3.4 Gate before any integration (UNVALIDATED until done)

- The build and functional items in §7, groups A to F, on each merge candidate, with Git SHA, dirty state, target and toolchain recorded.
- A human review of the diffs. The only reviews so far were by a reviewer agent.
- No tag, release, hardware flash or version change without explicit approval (project rule).

## 4. Potential merge conflicts between robustness and simplification

A dry run was performed with `git merge-tree --write-tree` (no refs, working tree or branches changed) on `origin/quality/error-handling` and `origin/quality/simplification`.

- **Textual result: clean, exit code 0.** The resulting tree is `b5cadf22`. It is a loose object only and is not referenced by any branch.
- **Files changed on both sides of the fork point:** only `tulip/shared/modtulip.c`. The two sides edit disjoint regions:

  | Side | Region of `modtulip.c` |
  |---|---|
  | `quality/error-handling` (R-1 to R-3) | `cv_input_hook`, `tulip_cv_local`, `tulip_cv_in`, `tulip_tfb_str` |
  | `quality/simplification` (A-03, A-05) | `midi_send_arg` and the two `midi_*` bindings, `scroll_line_arg` and the five scroll bindings |

- `amy_connector.c`, `display.c` and `tulip/windows/main.c` are changed only on the simplification side after `93b839b7`. Q1-001 documents are changed only on `quality/error-handling`; Q1-002 documents only on `quality/simplification`.
- **Semantic points a text merge cannot catch (UNVALIDATED, need a build and tests):**
  1. The merged `modtulip.c` contains `midi_send_arg`, `scroll_line_arg`, the R-2/R-3 `MP_ARRAY_SIZE(cv_local_value)` checks and `tulip_tfb_str`; the merged `amy_connector.c` has exactly one `synth_for_osc` and one `cv_synth_map` definition (checked by `git grep` on the merged tree). Whether the result compiles on every configuration is not known.
  2. A-01 merged the ESP32 and VCV copies of the CV render hooks that Q1-001 MEM-006 hardened (single read of each mapping byte, ordered publication of `external_map`). Q1-002's reviewer reported the merged code byte-identical to the two removed copies; the Q1-001 concurrency checks still need to be re-run after the merge.
  3. A-05 replaces the inline line check that `quality/error-handling` has in `bg_scroll_x_speed`. The intended behaviour is the same (`ValueError` outside `0..V_RES-1`); this is a reading, not a test.
- **Documentation will be stale after the merge** (no textual conflict, but incorrect statements):
  - `Q1_002_RESULTS.md` §6 and `Q1_002_VALIDATION.md` §8 say R-1 to R-3 are not fixed. They are fixed on `quality/error-handling` as Q1-A13 to A15.
  - `Q1_001_RESULTS.md` §6 says the simplification diff "will need to be reconciled" in `modtulip.c`; the dry run found no textual conflict.
  - Add a short erratum to each when the merge is made. Do not edit the historical reports silently.
- `ROADMAP.md` is not touched by any of the three branches, so none of them conflicts with it.

## 5. Remaining unintegrated commits from `modula/m1-004a-dependency-audit`

Two commits are not on `main`. `git cherry` reports both as patch-unique (`+`).

| Commit | Content | Status |
|---|---|---|
| `f3425670` "Plan dependency audit and error handling recovery" | `ROADMAP.md` (+7 lines) | Unintegrated |
| `4864c4b1` "Audit retained Windows and ESP32 architecture and dependencies" | `docs/audit/M1_004A_ARCHITECTURE.md`, `tools/audit/m1_004a_edges.py`, `ROADMAP.md` (+1) | Files already on `main` |

- The two audit files introduced by `4864c4b1` are **already on `main`**, added by `5aa793da` (M1-004), and are **identical** to the branch versions (`git diff` empty).
- What is genuinely missing from `main` is the `ROADMAP.md` text: the M1-004A to M1-004D plan lines (including the error-handling and recovery convention in M1-004D), an M1-005 and M1-006 plan, and a working-rules sentence. `main`'s `ROADMAP.md` has since been rewritten (it no longer contains M1-004B to M1-004D, and differs by 81 lines). A merge would therefore conflict in `ROADMAP.md` and would reintroduce an older plan, against the rule that `ROADMAP.md` is the sole active plan.
- **Recommendation:** do not merge or cherry-pick the branch. Leave it in place as historical evidence. Decide whether any of the M1-004D wording (status returns, reverse-order cleanup, bounded retries and reboot-loop protection, no blocking or allocation in audio callbacks) should be folded into M2 as part of the roadmap update in §9. Q1-001 followed the "no arbitrary retries, delays or fallback" constraint and did not adopt the M1-004D recovery policy.
- No branch has been deleted. Branch retention and deletion are the owner's decision.

## 6. Outstanding memory safety and concurrency risks

None is resolved by execution. Items below are either corrected-by-reading (not validated) or open.

### 6.1 Memory safety

| Risk | State | Source |
|---|---|---|
| Other bindings in `modtulip.c` that narrow arguments before use (the legacy drawing and text bindings, `bresenham.c` and character drawing callees) were not all read. R-1 to R-3 and A-05 were found *after* the sweep. | **Open.** A complete read plus AddressSanitizer runs is recommended before release. | Q1-001 audit §7, results §8 |
| Three scroll bindings unvalidated if only Q1-001 is merged | Open until Q1-002 A-05 is merged (§3.3). | This handover |
| Non-Windows `unix_display_init` ignores the result of `display_init()` and could dereference NULL buffers (Linux, macOS, web). | Deferred; recovery for a missing display is undefined. | Audit §7 |
| `read_png_file` treats a single short read as `OSError`; a VFS that returns fewer bytes than the file size could now fail large PNGs. | UNVALIDATED; check with a large file on each target. | Results §8 |
| `bg_bitmap` set with a non-`bytes` argument silently draws nothing. | Deferred, Low (behaviour change). | Audit §7 |
| All bounds and narrowing corrections were checked by reading only. No AddressSanitizer or guard-page run has been done. | UNVALIDATED | Validation §7 |

### 6.2 Concurrency and real-time (recorded as unresolved; do not classify as resolved)

| Risk | State |
|---|---|
| **CV mapping byte accesses.** `external_map`, `cv_synth_map` and `cv_local_override` are plain byte accesses between the VM task and the render thread without fences. `cv_local_value` and `cv_local_override` are two separate words (value is now stored first, but not with release/acquire). `run_amy` clears the maps with `memset` on restart. | **Open, not validated.** |
| **Sequencer callback lifetime.** The retired-callback root relies on a window believed unreachable and untested under a collect-on-every-allocation build. `tsequencer_init()` clears slots while a hook could run. A remove-then-add into one slot can fire the new callback once at the old period. `mp_obj_new_int(tick_count)` allocates in the hook after about 144 days. | **Open, not validated.** |
| Release/acquire publication, the lock-free `sched_claim` from the ESP32 vsync interrupt, and the MIDI queue critical section (at most three bytes, `CODE-001`) rest on code reading and two reviewer-agent passes. They have not run on dual-core ESP32 hardware, where such races occur. | UNVALIDATED |
| Sprite callback snapshot (IRAM function, timing at the pixel clock). P1-001 also notes the sprite column loop is not clamped to `H_RES` (a worst-case-time observation, not a defect report). | UNVALIDATED; measure |
| ESP32 CV render hook performs a blocking I2C write (10 ms timeout) on the audio render path. | Deferred, pre-existing design; conflicts with the roadmap's "no blocking in time-critical audio paths". |
| GFX-005 tearing (background written while the bounce callback scans), and the diagnostic counters `bounce_time`, `bounce_count`, `vsync_count`, which are plain variables shared across contexts. | Deferred; needs a design decision. |
| A failed Windows audio-control wait now exits the process with code 1 (Q1-A02). | Confirm this matches the intended native policy. |

## 7. Consolidated build and functional validation checklist

Every item is **NOT EXECUTED**. Duplicates across `Q1_001_VALIDATION.md` and `Q1_002_VALIDATION.md` are merged; each item names its sources. Record Git SHA, dirty state (`git status --short`), version, target and toolchain for every run. Use documented Windows build scripts only (no WSL, no global configuration changes). Run each group on the **integrated candidate**, and run group J after the second code merge.

### A. Builds (all **NOT EXECUTED**)

- [ ] Standard Windows Debug and Release (`tulip/windows/Makefile`): no new warnings in `modtulip.c`, `display.c`, `amy_connector.c`, `tsequencer.c`, `main.c`, `win_midi.c`, `win_mphal.c`, `win_http.c`, `juno_module.c`.
- [ ] Native Windows Debug and Release (`MODULA_NATIVE_LVGL=1`): `main.c` compiles in both VM and native configurations (`AUDIO_FAILED` exit-code check, `play_test_notes` returns `bool`, `audio_status_get`). Watch `array-bounds` and `unused-result` warnings.
- [ ] ESP32-S3 firmware, **Tulip** configuration (`AMYBOARD` unset): `amyboard_cv_write` not defined and no unused-function warning.
- [ ] ESP32-S3 firmware, **AMYboard** configuration: `amyboard_cv_write` defined and used twice.
- [ ] AMYboard **VCV** build (`vcvrack/test/*.c` still link, `amy_stubs.c` provides the no-op `stop_midi`), and **web** (`__EMSCRIPTEN__`) build.
- [ ] Linux and macOS desktop builds, if still maintained.
- [ ] Symbols and macros resolve in every configuration: `UINT16_MAX`, `MP_ENOENT`, `MP_EIO`, `AMY_OSCS`, `MP_ARRAY_SIZE` on the `cv_local_value[2]` arrays, `LodePNGState`/`lodepng_inspect`, `vstr_init_len`, `mp_obj_new_bytes_from_vstr`, the `__atomic_*` builtins on `mp_obj_t` array elements, `MP_OBJ_NULL`, `tsequencer_defer/add/remove`, the `sequencer_retired` root, `TULIP_CV_CHANNELS`, `external_map_len`, `MAX_CV_SYNTHS`, and `MICROPY_BEGIN_ATOMIC_SECTION` on every port that builds `amy_connector.c`. Confirm `TULIP_JUNO_VOICES <= MAX_VOICES_PER_INSTRUMENT` (6 <= 32 by reading).

### B. Smoke and regression

- [ ] Existing native smoke tests: window opens, LVGL renders, shutdown returns cleanly.
- [ ] Existing regression suites on each target, including the `-c` command path (`win_exec_cmd`).
- [ ] Bundled Python graphics and sprite examples on a VM build (`bunny_bounce`, `planet_boing`, scrolling examples), since several calls now raise instead of silently skipping.

### C. Initialization and shutdown

- [ ] Cold start and clean shutdown (`SetEvent`, `pthread_join`, `win_midi_stop`, `lv_deinit`); exit code 0 in `--native-midi`, `--native-midi-test` and VM mode.
- [ ] Repeated start and stop with no handle or thread leak; shutdown while the audio thread is in the `run_native_audio` poll loop.
- [ ] Start with AMY failing (Q1-A04 behaviour); module activate failure then unload (Q1-A06 behaviour, CORRUPT stays terminal).
- [ ] `display_init` allocation failure on Windows and ESP32: `display_teardown` runs and the process exits cleanly (MEM-006).

### D. Storage

- [ ] Data directory not writable, and missing: the self-test reports and does not crash; the `ENOENT` inference in `native_storage_test`.

### E. MIDI

- [ ] Invalid status bytes, mismatched lengths, NULL or zero-length `win_midi_send`: rejected and counted, no crash.
- [ ] Input device unplugged (notes released); output device unavailable (`midiOutOpen` failure, session not active); burst beyond 256 queue entries (drops counted, no deadlock).
- [ ] `midi_out` and `midi_local` (VM Windows and ESP32 only, excluded from the native LVGL build): bytes of 0, 1, 3 and 16384 (including SysEx) unchanged; lists with a non-integer, `256`, `-1`, `1000` raise and do not leak over 10,000 repetitions (`gc.mem_free()`); 65536 and 65541 bytes raise `ValueError` and nothing is sent; MIDI reaches the device and AMY (MEM-007, MEM-008, A-03).
- [ ] Sequence-tagged burst of at least 3,000 messages while the VM drains slowly, on ESP32 (both cores) and Windows: no duplicated, torn or out-of-order messages, no deadlock; measure interrupt latency while the critical section is held (CODE-001).

### F. Audio real-time regression

- [ ] The render callback never takes `tulip_win_amy_control_lock`; no allocation, logging or blocking call added on the render path (diff review).
- [ ] Underrun and glitch measurement under sustained MIDI input, before and after, on the same hardware.
- [ ] ESP32 render-hook timing before and after A-01.

### G. Windows wait and diagnostics fault injection

- [ ] Q1-A01: forced `WAIT_FAILED` in the MIDI worker; the worker exits, logs once, no spin; `win_midi_stop` joins, handles close, a later `win_midi_start` succeeds, `driver_errors` increments, exit code 1.
- [ ] Q1-A02: invalid or closed `audio_stop_event` during the run and before and during `play_test_notes`; one log line, exit code 1, normal deactivate, unload and `amy_stop`. Also in the VM build.
- [ ] Q1-A03: failing `WaitForSingleObject(std_in, 20)`; the REPL ends as EOF and does not spin.
- [ ] In every run above, the logged Windows error code is that of the failing call (for example `ERROR_INVALID_HANDLE`, 6), not 0 (Q1-A01 to A03, A07).
- [ ] Q1-A07 and Q1-A11 (WinHTTP): unresolvable host and refused port report a plausible error code; a response larger than the heap raises `MemoryError`; stable handle count over 1,000 repetitions.
- [ ] Q1-A05: `juno_has_voices` before patch init returns false without a crash.

### H. Python binding bounds (use AddressSanitizer or a guard-page desktop build where possible)

- [ ] `bg_scroll`, `bg_scroll_x_speed`, `bg_scroll_y_speed`, `bg_scroll_x_offset`, `bg_scroll_y_offset` with lines `-1`, `0`, `V_RES-1`, `V_RES`, `65536`: `ValueError` out of range, normal scrolling in range (MEM-004, A-05). Run on the integrated candidate; on `quality/error-handling` alone three of these are not yet validated in source.
- [ ] `sprite_bitmap`, `sprite_register`, `sprite_move/on/off`, `sprite_png`: out-of-range sprite number (`-1`, `32`, `65536`, `65536 + n`), `mem_pos` (`-1`, `32768`, `32769`), size beyond remaining RAM, exact fill accepted, wrong argument count raises `TypeError`, a registered 32x1024 sprite draws correctly (MEM-005, Q1-A08).
- [ ] `bg_bitmap` get and set, `bg_blit`, `check_dim_xywh`: valid rectangles correct byte for byte against the baseline (including partly off-screen destinations and the last row and column), invalid raise `ValueError`, no stack growth, a short bytes object raises, `y1+h > 65535` raises and does not hang (Q1-A09, A-02). `display_screenshot` still yields an identical PNG; MEM-001 screenshot valid on Windows x64 Debug and Release with no heap growth.
- [ ] `bg_png`, `sprite_png`: missing file (`OSError` ENOENT), zero-byte and truncated files (`RuntimeError`, nothing drawn), corrupt palette or IDAT, IHDR 60000x60000 with a tiny body (`ValueError`, no large allocation), 1152x700 accepted and one pixel more rejected, 32768 sprite pixels accepted and 32769 rejected, positions `-1`, `65536`, `H_RES + OFFSCREEN_X_PX`, a large valid PNG read whole on each target, no heap growth over 1,000 failing calls, simulated `malloc_caps` NULL raises `MemoryError` (MEM-003, Q1-A10).
- [ ] `tulip.tfb_str` set and get: `(0,0,"x")`, `(TFB_COLS-1,TFB_ROWS-1,"x")` accepted; one byte longer, `(TFB_COLS,0)`, `(0,TFB_ROWS)`, negative and `65536` positions raise; a string of exactly the table size accepted and one more byte rejected; a string longer than a row continues into the next row as before; 65536 and 70000 byte strings raise without hanging; ordinary calls render unchanged on every `tfb_font` and on the T-Deck grid (Q1-A13).
- [ ] `tulip.cv_local`, `tulip.cv_in`, web `cv_input_hook`: channels `0` and `1` unchanged; `-1`, `2`, `255`, `256`, `65536` raise (`cv_local`) or read `0.0` (`cv_in`, hook); non-numeric value leaves the override unchanged; `hwci`'s `no_cv` run still stops ADC traffic; a build with `-DAMY_MAX_CV_IN=3` reads channel 2 as `0`; a `cv_trigger` naming an out-of-range `pitch_cv` (AMY's own bound was not verified) (Q1-A14, A15).
- [ ] `tulip.amy_set_external_channel` and `tulip.set_cv_synth` (hardware or VCV): osc `-1`, `0`, `AMY_OSCS-1`, `AMY_OSCS`, `65536`; channel `-1`, `0`, `TULIP_CV_CHANNELS` (2 on AMYboard and VCV, 4 on Tulip CC), `TULIP_CV_CHANNELS+1`, `256`; synth `-1`, `31`, `32`, `256`; before `run_amy` raises `RuntimeError`; out-of-range values leave the map unchanged; valid CV output unchanged on every channel; repeated `amyboard_start` shows no heap growth and clears the map; an injected `run_amy` allocation failure (ESP32: `-1` and `ENOMEM`; VCV: logged, synth-based CV still works) (MEM-006, A-01).
- [ ] VCV `sysex_buffer`: SysEx of `MAX_SYSEX_BYTES - 1` and one byte longer after `run_amy` and after an `amy_stop`/`run_amy` cycle: no crash or heap error.
- [ ] **Binding sweep:** read every remaining `modtulip.c` binding that narrows an argument before indexing or sizing (legacy drawing and text bindings first) and run each with negative, out-of-range and `65536 + n` arguments under AddressSanitizer.

### I. Concurrency and lifecycle (need dual-core ESP32 hardware and a GC-stress build)

- [ ] `sched_claim` / GFX-002: concurrent vsync callback, touch task and handler with a counter: one request per claim period, none lost, pending word returns to 0, a refused `mp_sched_schedule` does not erase a newer claim, no FreeRTOS assertion from the vsync callback.
- [ ] EXC-006 and Q1-A12: saturate the scheduler, register `tulip.defer` calls, release the load: each deferred call runs exactly once and with its own argument (never `None`/NULL); `seq_add_callback` and `seq_remove_callback(s)` in a tight loop at a short period on both cores: no crash, divide fault or stale-slot call; non-integer `tick` or `period` consumes no slot.
- [ ] **Outstanding concern (a), CV mapping bytes:** toggle the `cv_local` override and value, `amy_set_external_channel` and `set_cv_synth` from Python while the coef hook and a mapped oscillator render on the audio thread (dual-core ESP32); CV2 never written when only CV1 is mapped; the audio thread never sees a flag with a stale value; restart `run_amy` while rendering.
- [ ] **Outstanding concern (b), sequencer callback lifetime:** run `seq_add_callback`, `seq_remove_callback` and `defer` loops under a build that collects after every allocation, with a short sequencer period and a hook on the other core; soft-reset the VM while the hook runs; remove and re-add into one slot while ticks fire.
- [ ] Re-register, move and clear sprites from the VM while the mouse pointer sits at the extreme right edge on ESP32 and Windows: no hang or out-of-range read (guard-page or AddressSanitizer on the desktop port); measure the bounce-callback time against the pre-change build.

### J. After the second code merge (Q1-002 delta on top of Q1-001)

- [ ] Compare against the validated `quality/error-handling` result: `bg_bitmap`, `bg_blit` (plain and alpha), `bg_png`, `display_invert_bg`, `bg_pixel`, screenshot and the LVGL flush are byte-identical (A-02).
- [ ] CV routing identical to the baseline: AMYboard `tulip.amy_set_external_channel(osc, 1)` and `(osc, 2)` at full scale, `amyboard.set_cv_out(channel, synth)` on both channels, Tulip CC channels 1 to 4 (register and address selection), VCV `amyboard_vcv_cv_out[0..1]` (A-01).
- [ ] Re-run groups E (MIDI), G (waits), H (scroll, sprite, bitmap, MEM-006) and I, because A-01, A-03 and A-05 touch their code.

### K. Display performance baseline (from P1-001 §6; **NOT EXECUTED**)

See §8. This is a measurement task, not a pass-or-fail test, and requires ESP32-S3 hardware.

## 8. Display performance measurement recommendations (from P1-001)

All of this is a plan. No measurement has been taken.

1. **Measure before optimizing.** The first two deliverables are the bounce-callback worst case (min, mean, maximum and a coarse histogram, `display_frame_done_generic` separately) and an effective PSRAM bandwidth figure. They replace the assumed values in P1-001 §4.3.
2. **Instrumentation rules.** Use the CPU cycle counter on the same core, internal-RAM fixed counters, a single writer, and a consistent snapshot read from a task. No printing, allocation or locking in the interrupt, and do not copy the plain-shared-variable pattern the diagnostics contract already criticises.
3. **Metrics:** cycles per scanline and per pixel; callback maximum observed under stress (report as "maximum observed", not a guarantee); per-core CPU use (FreeRTOS run-time statistics are enabled) plus interrupt time accounted separately; memory bandwidth by synthetic copy with and without competing traffic; frame rate, vsync-to-vsync jitter and exactly 50 bounce calls per frame; underrun indicators; audio underrun counts under display stress.
4. **Workloads:** idle UI, full-screen LVGL animation, full text layer, 32 sprites at maximum size and at screen edges, scrolling, a VM-heavy load, and all of these with dense AMY rendering and with flash or NVS writes.
5. **Record per run:** ESP-IDF version (5.4.1 per `dependencies.lock`), Git SHA, dirty state, board and pixel clock, `sdkconfig` hash, cache settings, PSRAM mode and speed, workload, sample count.
6. **First candidate if a problem is measured:** LVGL band placement and size (C-5). Pixel-identical screenshots and unchanged or better audio-underrun counts are required before accepting any change.
7. **Do not** use PIE inside the bounce callback or enable `bb_invalidate_cache` before the hazards in P1-001 §5.1 and §5.12 are resolved.
8. Desktop (SDL) timings are not evidence for the ESP32-S3.

## 9. Deferred findings and priorities

Priority is **this handover's proposal** for sequencing, not an audit severity. "Audit" is the severity or classification already recorded in the reports. P0 means address or decide before the validated code is declared ready for a release candidate; P1 means address within the M2 robustness work; P2 means track and schedule.

| Priority | ID | Audit | Why deferred | Next action |
|---|---|---|---|---|
| P0 | CV mapping byte accesses | Open, not validated | Needs dual-core hardware to demonstrate or exclude | Hardware test group I (a); decide whether release/acquire or a snapshot is justified |
| P0 | Sequencer callback lifetime | Open, not validated | Same | Test group I (b) under a GC-stress build |
| P0 | `modtulip.c` binding sweep | Open (residual risk) | Q1-001 sweep was pattern driven; three bindings were later found | Full read plus AddressSanitizer on a desktop build |
| P0 | Build and runtime validation of all corrections | NOT EXECUTED | No toolchain was available | §7 |
| P1 | CODE-003, AUD-006, GFX-003 | Medium to High | Scheduler-full policy (drop and count, pending flag, or a deeper queue) changes behaviour; touch edge order must be preserved | Architecture owner chooses a policy |
| P1 | MIDI-001 (single SysEx buffer), MIDI-002 (silent overflow) | High, no memory-safety defect | An atomic 16 KiB copy would risk delaying I2S interrupts | Policy: ring of slots or drop-and-count |
| P1 | ESP32 CV render hook blocking I2C write | Pre-existing design | Moving it is an architectural change | Decide under M2 real-time rules |
| P1 | Q1-A04 `amy_start` returns `void` | Medium, confirmed | Needs an upstream AMY API change | Report upstream |
| P1 | AUD-001 to AUD-005 (AMY) | High, third-party | Pinned submodule must not be modified | Report upstream |
| P1 | GFX-004, GFX-006, AUD-005 | Execution-time and counters | Need hardware measurement | §8 |
| P2 | Q1-A06 module CORRUPT is terminal | Medium, not reproduced | Reload policy is a lifecycle decision | Lifecycle owner |
| P2 | ARCH-002 residual (no timeout on the display-task start wait), `unix_display_init` | Medium | Recovery behaviour undefined | Define the no-display policy |
| P2 | GFX-005 tearing | Deferred | Needs double buffering or vsync-gated writes | Design decision |
| P2 | SEC-006 response size limit | Policy | Heap-bounded today | Policy decision |
| P2 | `mp_obj_new_int` in the sequencer hook (about 144 days) | Low | Clamping changes the value Python sees | Decide with sequencer owner |
| P2 | `bg_bitmap` non-`bytes` argument | Low | Raising is a behaviour change | Decide |
| P2 | BUILD-001, GFX-001 | Low, third-party or by design | Compiler diagnostic, latency characteristic | Report or accept |
| – | Q1-002 Category B (B-01 to B-07) and C (C-01 to C-04) | Recommended or deferred | Need a build or are architectural | Revisit after validation |
| – | Python-layer items EXC, LIFE, CODE-004, MIDI-003/004; ASSET, LIC, SEC security items | Legacy or out of scope | Not frozen into the native build, or release gates | Separate campaigns |

## 10. Checks performed for this handover

- **EXECUTED (metadata only):** `git fetch`, `git branch`, `git rev-list --count`, `git merge-base`, `git cherry`, a `git merge-tree --write-tree` dry run (this wrote one loose tree object and changed no ref or file), `git grep` on the merged tree, and reading the three branches' reports and the scroll bindings on `origin/quality/error-handling`.
- **Not performed:** any compilation, test, static-analysis run or measurement; any new code audit; any change to source, dependencies, build configuration, submodules, `ROADMAP.md` or other branches.
- The claim in §3.3 (three scroll bindings unvalidated on `quality/error-handling`) was confirmed by reading the file in this pass. The remaining claims are as recorded in the earlier reports.

## 11. Recommended roadmap updates after successful validation

Do not change `ROADMAP.md` until the build and functional gate in §7 has actually passed. Suggested edits at that point:

1. **M1:** add one-line records linking Q1-001, Q1-002 and the consolidation handover, with the validation results and their dates. State plainly which targets were built and tested.
2. **M2:** under "Reuse and re-triage existing audit findings", link the Q1-001 disposition table and list the open items from §9 as M2 work items: the P0 concurrency validations, the binding sweep, the scheduler-full and SysEx policies, and the blocking I2C write in the ESP32 CV render hook.
3. **M2 measurement bullet:** add the display worst-case and PSRAM bandwidth baseline (§8) and an audio-underrun-under-display-load test, using the P1-001 methodology.
4. **M3 (MATH-001):** record the P1-001 conclusion that no display optimization is justified without measurement, that PIE in the bounce interrupt is hazardous, and that LVGL band placement is the first candidate. Keep the existing rule that hardware-specific work needs hardware measurements.
5. **M4 gate:** add "binding sweep complete and CV and sequencer concurrency validated on dual-core hardware" to the "no unresolved critical defects" condition.
6. **Upstream:** track the AMY items (Q1-A04 and AUD-001 to AUD-005) as external actions that need explicit approval to send.
7. **M1-004D wording:** decide whether any part of the unintegrated error-handling and recovery convention (§5) belongs in M2, and write it as a short rule rather than restoring the old plan lines.
8. Leave `VERSION`, tags and releases untouched without explicit human approval.

## 12. Final status

| Item | Status |
|---|---|
| Q1-001 corrections | IMPLEMENTED — PENDING BUILD AND FUNCTIONAL VALIDATION |
| Q1-002 simplifications | IMPLEMENTED — PENDING BUILD AND FUNCTIONAL VALIDATION |
| P1-001 | FEASIBILITY STUDY COMPLETE — NO IMPLEMENTATION |
| Builds and tests | **NOT EXECUTED** |
| Branches merged, rebased or deleted | None |

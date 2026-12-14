# Q1-001 Results Report

Status: **IMPLEMENTED — PENDING BUILD AND FUNCTIONAL VALIDATION**

Base commit: `f63664fa` (M1-009C) on `quality/error-handling`.
Scope note: static audit plus targeted corrections (revision 6, final residual memory safety corrections, from `93b839b7`). No build, test, or runtime execution was performed. Compilation and functional validation are pending (see [Q1_001_VALIDATION.md](./Q1_001_VALIDATION.md)).

## 1. Scope of reviewed source

Native Windows path (sources from `tulip/windows/Makefile` when `MODULA_NATIVE_LVGL=1`) and the shared Modula layer:

- `tulip/shared/modula/module.c`, `module.h`, `module_registry.c`, `module_registry.h`
- `tulip/windows/juno_module.c`, `native_lvgl.c`, `native_storage.c`, `native_storage.h`
- `tulip/windows/win_midi.c`, `win_midi.h`, `win_midi_bridge.c`
- `tulip/windows/main.c` (startup, native audio thread, MIDI test path, shutdown)
- `tulip/windows/win_http.c`, `win_mphal.c`, `win_console.c`
- `tulip/shared/amy_connector.c`, `amy_connector.h` (`run_amy` variants, MIDI hook and queue, `external_map` lifecycle, render hooks)
- `tulip/shared/modtulip.c` (native-compiled through `tulip.mk`): MIDI send, `bg_scroll`, the bitmap and sprite bindings (`bg_bitmap`, `bg_blit`, `bg_png`, `sprite_png`, `sprite_bitmap`, `sprite_register`, `sprite_move/on/off`), `amy_set_external_channel`, `set_cv_synth`, `sched_claim`
- `tulip/shared/display.c` (native-compiled): screenshot path, `display_init`, `display_teardown`, `display_bounce_empty`, `check_dim_xywh`, sprite RAM loaders
- `tulip/shared/tsequencer.c`, `keyscan.c` (scheduler calls), `tulip/esp32s3/main.c` (task creation), `tulip/shared/desktop/unix_display.c`, `tulip/shared/tulip_helpers.c`, `tulip/shared/lodepng.c` (vendored; read only): contracts for MEM-003, MEM-006, EXC-006, ARCH-002
- `docs/audit/FINDINGS.md`: every entry dispositioned (audit report §7)
- `tulip/shared/polyfills.c` (native-compiled): `calloc_caps`, `free_caps`
- `tulip/windows/Makefile`, `tulip/shared/tulip.mk`: native source set (used to decide native relevance)
- `amy/src/` headers and sources (read-only, for API contracts)

Full details and per-file results are in [Q1_001_ERROR_HANDLING_AUDIT.md](./Q1_001_ERROR_HANDLING_AUDIT.md).

## 2. Files reviewed and excluded

Excluded:

- `lv_binding_micropython_tulip/` (759 files): vendored LVGL and binding. Third-party.
- `amy/` submodule: initialized; read only, not modified. `i2s.c` and `amy.c` were read to confirm AUD-001..005 and BUILD-001 are present or unreachable in the pinned revision. `micropython/`: only the atomic-section and scheduler contracts were read.
- `tools/` (2 files): not reviewed.
- Out of scope by the brief or constraints: licence and asset release gates (ASSET, LIC), security campaign items (SEC), build provenance (ARCH-001), configuration measurement (PERF-001).

Reviewed only in part, deferred to a follow-up audit:

- `tulip/esp32s3/` display, USB and touch tasks, and the Python layer (EXC, LIFE, CODE-004, MIDI-003/004), which is not frozen into the native build. Reasons per entry are in the audit report §7.

## 3. Findings by severity

| ID | Severity | Confidence | Title | Decision |
|----|----------|------------|-------|----------|
| Q1-A04 | Medium | Confirmed | `amy_start` is `void`; `run_amy` cannot report AMY start failure | Deferred (needs upstream AMY API change) |
| Q1-A06 | Medium | Not reproduced | Module CORRUPT is terminal; failed activate leaves phase INACTIVE | Not changed (CORRUPT preserved) |
| Q1-A01 | Low | Confirmed | MIDI worker spins after `MsgWaitForMultipleObjectsEx` `WAIT_FAILED` | Corrected (`54102435`, `3b89e8a8`); `running` readers reviewed, join and cleanup cannot be bypassed |
| Q1-A02 | Low | Confirmed | Audio thread treats `WAIT_FAILED` as stop, silently; remaining unchecked waits | Corrected (`ff80b1c1`, `0f3cc1a2`) |
| Q1-A03 | Low | Confirmed | Console stdin spins on failed wait | Corrected (`ece303cf`, `bb5fad91`), EOF policy documented |
| Q1-A05 | Low (NULL path) | Bounds not reproduced | `juno_has_voices` NULL `osc_to_voice`; bounds verified safe (6 <= 32) | Corrected (`c083db4d`) |
| Q1-A07 | Low | Confirmed | WinHTTP error code read after handle cleanup | Corrected (`058891e5`) |
| Q1-A08 | Critical | Confirmed | Sprite registration and drawing could read and write outside their arrays (unvalidated sprite number, RAM offset, size; callback loop) | Corrected (`27188e5a`, `90317637`) |
| Q1-A09 | High | Confirmed | `bg_bitmap` stack VLA and over-read, `check_dim_xywh` 16-bit wrap, `bg_blit` endless loop | Corrected (`27188e5a`, `90317637`, `ed388ea3`) |
| Q1-A10 | High | Confirmed | PNG dimensions, allocation limit and destination capacity unchecked | Corrected (`90317637`) |
| Q1-A11 | High | Confirmed | WinHTTP handles leaked when conversion or response growth raises | Corrected (`74c8eda0`) |
| Q1-A12 | High | Confirmed | Sequencer hook could divide by zero, schedule a half-published deferred call (NULL argument) or a callback the VM was removing | Corrected (`dc486fe8`) |
| Q1-A13 | High | Confirmed | `tulip.tfb_str` wrote and read the text frame buffer at an unchecked position and for an unchecked length (Q1-002 R-1) | Corrected (`16ba8a9b`) |
| Q1-A14 | High | Confirmed | `tulip.cv_local` indexed two-entry arrays with an unchecked `uint8_t` channel; AMYboard, web and VCV builds only (R-2) | Corrected (`08cdf67c`) |
| Q1-A15 | Medium | Confirmed (Python path), suspected (wire path) | Web `cv_input_hook` and `tulip.cv_in` channel unchecked / narrowed (R-3) | Corrected (`9c4f78ca`) |

Register entries (existing IDs):

| ID | Severity | Decision |
|----|----------|----------|
| MEM-001 | Critical (candidate) | Already corrected in the tree; `size_t` mismatch re-verified absent |
| MEM-003 | High | Corrected (`7796b6a8`, `90317637`) |
| MEM-004 | High | Corrected (`3f8f0a90`) |
| MEM-005 | High | Corrected (`15e35c70`) |
| MEM-006 | High | Corrected on all platforms (`567d6d89`, `5a9216c1`, `345f1c19`; `display_init` unwinding pre-existing); non-Windows `unix_display_init` residual deferred |
| MEM-007 | High | Corrected (`17370e3c`, `9ac2af79`) |
| MEM-008 | Medium | Corrected (`9ac2af79`) |
| CODE-001 | High | Corrected (`38ac98e1`) |
| EXC-006 | High | Corrected (`029e691d`) |
| GFX-002 | High | Corrected (`8ce2d0d3`, `82d9dcc6`: every pending-word access atomic, undo clears only its own stamp) |
| SEC-006 | High | Handle leak corrected (`74c8eda0`); size limit is a policy decision, deferred |
| CODE-003, AUD-006, GFX-003 | Medium/High | Deferred (scheduler drop policy; alternatives in audit report §7) |
| MIDI-001, MIDI-002 | High | Deferred (policy) |
| AUD-001..005 | High | Third-party AMY, confirmed present, deferred upstream |
| BUILD-001 | High | Third-party AMY; zero divisor analysed as unreachable |
| ARCH-002 | High | Task creation already checked; display-task start wait deferred |
| Others | various | Out of scope or legacy Python, with reasons in the audit report §7 |

Critical: 1 new (Q1-A08, corrected). High: 6 new (Q1-A09 to A14, corrected). Medium: 3 new (Q1-A04, Q1-A06, Q1-A15; A15 corrected). Low: 5 new (Q1-A01, A02, A03, A05, A07).

**Erratum to the revision 5 results:** revision 5 stated that no confirmed Critical or High C item with an unambiguous local fix remained. That was wrong: the Q1-002 simplification review found Q1-A13 and Q1-A14 (and Q1-A15), corrected in revision 6. The Q1-001 sweep of the Python bindings was pattern driven, not a full read, so the same class may exist in bindings not yet read (audit §7).

Overlaps with existing register entries are listed in the audit report §1.2.

## 4. Findings corrected and deferred

Corrected (source changes, each in its own commit):

- Q1-A01, Q1-A02, Q1-A03: failed Win32 waits no longer spin or silently continue. Each path is terminal or logs and reaches the existing cleanup. All `audio_stop_event` waits are checked. `GetLastError()` is captured immediately after the failing call.
- Q1-A05: NULL guard on `osc_to_voice`.
- Q1-A07: WinHTTP error code captured before handle cleanup.
- MEM-003: missing or unreadable PNG files, allocation failures and decode failures raise and free their buffers instead of using invalid image data.
- MEM-004: out-of-range `bg_scroll` line index raises `ValueError` instead of writing out of bounds.
- MEM-005: out-of-range `sprite_bitmap` read raises `ValueError` instead of reading out of bounds.
- MEM-006: `external_map` carries its allocated size, is reused across restarts, and is validated and guarded on every platform; osc, channel and synth are checked in the real domain before narrowing.
- MEM-007: a MIDI list element that raises no longer leaks the native buffer.
- MEM-008: MIDI lengths above `UINT16_MAX` and list values outside 0-255 are rejected before allocation or transmission.
- Q1-A08: sprite registration, drawing callback and sprite RAM loaders are bounded (and a sprite at or beyond the right edge is skipped). Q1-A09: `bg_bitmap`/`bg_blit`/`check_dim_xywh`. Q1-A10: PNG header, size and destination checks. Q1-A11: WinHTTP handle leak.
- Q1-A12: sequencer and deferred-call slots are published and cleared in a fixed order with release/acquire accesses, the hook reads the period once, and a removed callback stays rooted until its slot is removed again. No lock was added to the hook.
- Q1-A13: `tulip.tfb_str` validates its position in the wide type and the string length against the table. Q1-A14: `tulip.cv_local` validates its channel against the real array size, converts its float before writing, and stores value before flag. Q1-A15: the web `cv_input_hook` returns 0 outside its array and `tulip.cv_in` checks in the wide type.
- CODE-001, EXC-006, GFX-002: MIDI queue atomic section, deferred call kept pending when the scheduler is full, every scheduler-pending access atomic (interrupt-safe, lock-free).
- MEM-006 (revision 5): render hooks read each mapping byte once; `external_map` is published in order; the VCV `sysex_buffer` is static storage so the AMY parser can never find it NULL.

Deferred or not changed (full table with reasons and alternatives: audit report §7):

- Q1-A04: `amy_start` is `void`; needs an upstream AMY change. Q1-A06: CORRUPT preserved; reload policy is a lifecycle decision.
- CODE-003, AUD-006, GFX-003, MIDI-001, MIDI-002: need a loss or ownership policy.
- AUD-001..005, BUILD-001: third-party AMY.
- MEM-006 residual: non-Windows `unix_display_init`. ARCH-002 residual: display-task start wait. Pre-existing ESP32 CV render hook blocking I2C write; `mp_obj_new_int` allocation in the sequencer hook after about 144 days of uptime (both in audit §7).

Policy documented: a failed console wait (Q1-A03) is treated as end of input (`CHAR_CTRL_D`). A failed audio-control wait (Q1-A02) shuts down with exit code 1. A failed MIDI-worker wait (Q1-A01) stops the worker. Invalid image, bitmap, sprite, CV and MIDI arguments raise `ValueError` rather than being wrapped or skipped silently.

Regression risk: MEM-004, MEM-005, MEM-006, MEM-007, MEM-008, Q1-A08, Q1-A09, Q1-A10, Q1-A13 and Q1-A14 add `ValueError`, `RuntimeError` or `MemoryError` for inputs that previously caused out-of-bounds access, silent wrapping, silent skipping, NULL dereference or leaks. Python code that relied on a wrap or silent skip (a MIDI list element `256` or `-1`; a negative or oversized `bg_png` position; a `bg_bitmap` rectangle partly off the background; a sprite registered past sprite RAM or with a bad number; `set_cv_synth` with synth 32 or more; `tfb_str` outside the text grid or running past the end of it; `cv_local` with a channel other than 0 or 1) now raises. `tulip.cv_in` outside 0 and 1 still returns 0.0. A sprite that exactly fills the remaining sprite RAM is now loaded. MEM-003 and Q1-A10 raise on decode failures, missing files and oversized images that previously crashed, leaked or drew garbage. Valid inputs follow the same path. Q1-A01 and Q1-A02 change behaviour only when a wait fails; the Q1-A02 exit-code check now also applies to the VM Windows build. CODE-001 adds a critical section of at most three bytes. The sprite callback change adds a few integer operations per visible sprite per line. MEM-007 and MEM-008 are in the `#ifndef MODULA_NATIVE_LVGL` region of `modtulip.c`, so they apply to the VM Windows and ESP32 builds, not the native LVGL binary.


## 5. Modified files

- `tulip/windows/win_midi.c` (Q1-A01)
- `tulip/windows/main.c` (Q1-A02)
- `tulip/windows/win_mphal.c` (Q1-A03)
- `tulip/windows/juno_module.c` (Q1-A05)
- `tulip/windows/win_http.c` (Q1-A07, Q1-A11)
- `tulip/shared/modtulip.c` (MEM-003, MEM-004, MEM-005, MEM-006, MEM-007, MEM-008, Q1-A08, Q1-A09, Q1-A10, Q1-A13, Q1-A14, Q1-A15, GFX-002)
- `tulip/shared/display.c` (Q1-A08, Q1-A09)
- `tulip/shared/amy_connector.c`, `amy_connector.h` (MEM-006, CODE-001)
- `tulip/shared/tsequencer.c`, `tsequencer.h` (EXC-006, Q1-A12)
- `docs/quality/Q1_001_ERROR_HANDLING_AUDIT.md`, `docs/quality/Q1_001_RESULTS.md`, `docs/quality/Q1_001_VALIDATION.md`

No third-party, submodule, or licence files were changed. `docs/audit/FINDINGS.md` was not edited; its IDs are referenced, not duplicated. New findings use the Q1-A series (Q1-A08 to Q1-A11); no register ID was reused.

## 6. Commit identifiers

Commits on `quality/error-handling` (revisions 1 to 5 were pushed; revision 6 is pushed with the documentation commit below):

| Commit | Finding | Summary |
|--------|---------|---------|
| `28e6a4fe` | audit | Q1-001 audit documents (revision 1) |
| `54102435` | Q1-A01 | MIDI worker stops on wait failure |
| `ff80b1c1` | Q1-A02 | Native audio control wait failure reports and shuts down |
| `ece303cf` | Q1-A03 | Console stdin stops spinning on wait failure (EOF policy) |
| `c083db4d` | Q1-A05 | NULL guard on `osc_to_voice` in `juno_has_voices` |
| `3f8f0a90` | MEM-004 | Validate `bg_scroll` line index |
| `15e35c70` | MEM-005 | Bounds-check `sprite_bitmap` read |
| `17370e3c` | MEM-007 | Free MIDI list buffer on element conversion failure |
| `4620d4bb` | docs | Revision 2 audit, results and validation documents |
| `3b89e8a8` | Q1-A01 | Capture `GetLastError()` right after the failed wait |
| `0f3cc1a2` | Q1-A02 | All `audio_stop_event` waits checked through one helper; exit code in VM build |
| `bb5fad91` | Q1-A03 | Capture `GetLastError()` before reacquiring the GIL |
| `058891e5` | Q1-A07 | Capture WinHTTP error before closing handles |
| `9ac2af79` | MEM-008, MEM-007 | Reject MIDI lengths above `UINT16_MAX` and bytes outside 0-255 |
| `7796b6a8` | MEM-003 | PNG file and decode failure handling |
| `567d6d89` | MEM-006 | Bounds and NULL check in `amy_set_external_channel` |
| `be44e515` | docs | Revision 3 audit, results and validation documents |
| `5a9216c1` | MEM-006 | `external_map` size tracking, lifecycle, channel domain, render hook guards |
| `27188e5a` | Q1-A08 | Bounded sprite reads in the bounce callback; `check_dim_xywh`; sprite RAM loaders |
| `90317637` | Q1-A08, A09, A10, MEM-003 | Image, bitmap and sprite argument validation; header-first PNG decode |
| `029e691d` | EXC-006 | Deferred call stays pending when the scheduler queue is full |
| `38ac98e1` | CODE-001 | One atomic section for the MIDI queue on every threaded port |
| `8ce2d0d3` | GFX-002 | Atomic scheduler claim |
| `74c8eda0` | Q1-A11, SEC-006 | WinHTTP handles released when conversion or response growth raises |
| `e5c81119` | Q1-A08 | Trailing whitespace on a changed line |
| `ed388ea3` | Q1-A09 | `bg_blit` destination clipping preserved after independent review |
| `3aaf2c41` | docs | Revision 4 audit, results and validation documents |
| `dc486fe8` | Q1-A12 | Sequencer and deferred-call slot publication, period snapshot, retired-callback root |
| `82d9dcc6` | GFX-002 | Atomic release and undo for the scheduler-pending words |
| `16cdef98` | Q1-A08 | Skip sprites at or beyond the right edge |
| `345f1c19` | MEM-006 | Single-read CV mapping bytes, ordered `external_map` publication, static VCV `sysex_buffer` |
| `93b839b7` | docs | Revision 5 audit, results and validation documents |
| `16ba8a9b` | Q1-A13 (R-1) | Validate `tulip.tfb_str` position and string length |
| `08cdf67c` | Q1-A14 (R-2) | Validate the `tulip.cv_local` channel; convert before writing |
| `9c4f78ca` | Q1-A15 (R-3) | Bound the web `cv_input_hook` and `tulip.cv_in` |
| see `git log` (docs commit) | docs | Revision 6 audit, results and validation documents |

`90317637` covers four finding identifiers in one file; the hunks could not be split without interactive staging, and the commit message lists each.

The revision 6 documentation commit ID is recorded by `git log` once committed. The three revision 6 corrections were made on `quality/error-handling` only; `quality/simplification` was neither merged nor rebased, so its diff will need to be reconciled with these changes in `modtulip.c` when it is merged (its A-03 and A-05 touch the same file).

## 7. Static verification

Performed (static only; nothing compiled or executed):

- Manual inspection of each modified function and its callers (`win_midi.c` worker and all readers of `running`, `main.c` audio thread and both execution paths, `win_mphal.c` stdin hook, `win_http.c`, `juno_module.c`, `modtulip.c` bindings, `display.c` bounce callback, `amy_connector.c` queue and hooks, `tsequencer.c`).
- Checked the AMY contracts in `amy/src/`: `amy_start` return type (`void`), `MAX_VOICES_PER_INSTRUMENT` (32), `AMY_OSCS` (runtime, `max_oscs`, copied in `global_init`), `TULIP_JUNO_VOICES` (6), `osc_to_voice` allocation and free sites, the `midi_out` length types (`uint16_t` hooks), the `sysex_buffer` allocation and free sites, and the `SYSEX_COPY_SLOTS` guards.
- Checked the helper contracts: `file_size`, `read_file`, `malloc_caps`, `free_caps`, and the vendored `lodepng_decode`/`lodepng_inspect` output and dimension behaviour on error.
- Checked the ESP32 `MICROPY_BEGIN_ATOMIC_SECTION` definition (`mphalport.h`) and the other ports' definitions, and the array sizes behind the sprite and background buffers (`display.h`, `display_init`).
- Checked the native source set in `tulip/windows/Makefile` and `tulip/shared/tulip.mk`, and the `MODULA_NATIVE_LVGL` preprocessor regions of `modtulip.c`, to decide which changes apply to which build.
- `git diff --check` on each code commit and on the cumulative range: clean.
- Resource ownership review of the MEM-007, MEM-003 and Q1-A11 cleanup paths (buffers and handles released on every exception path; `nlr_push`/`nlr_pop`).
- Independent static code reviews of the revision 4, 5 and 6 diffs by a separate reviewer agent (not a compiler). The first found one behaviour regression (`bg_blit`), corrected in `ed388ea3`; the second and third reported no defects. For revision 6 the reviewer confirmed the bounds arithmetic in `tulip_tfb_str`, that valid previous inputs behave identically, and the out-of-range convention (0 / 0.0) on the AMYboard, web and VCV builds.
- Revision 6 contract checks: the `TFB*` allocation sizes and `TFB_ROWS` / `TFB_COLS` definitions (`display.h`, `display_init`), `display_tfb_update(int8_t)` against `TFB_ROWS`, the declarations and definitions of `cv_local_value` / `cv_local_override` on the AMYboard hardware (`amyboard_support.c`), web and VCV builds, AMY's `AMY_MAX_CV_IN` and its call sites of the coef hook (`cv_trigger.c`), and the hardware and VCV `cv_input_hook` guards.

Not performed:

- Compilation of any target (Windows Debug or Release, native Windows Debug or Release, ESP32-S3, VM Windows build). Warnings are therefore unchecked. Availability of `UINT16_MAX`, `MP_ENOENT`, `MP_EIO`, `AMY_OSCS`, `LodePNGState`/`lodepng_inspect`, `vstr_init_len`, `mp_obj_new_bytes_from_vstr` and `__atomic_compare_exchange_n` in the relevant translation units was checked by inspection only.
- Static analysis tools (none run).
- Host-independent tests (none exist for these modules).
- Any runtime or functional test, including fault injection.

## 8. Remaining risks

- Q1-A04 (Medium, confirmed): silent AMY start failure on native startup. Needs an upstream AMY API change.
- Q1-A06 (Medium, not reproduced): a guard violation leaves the module CORRUPT until process restart.
- Scheduler drop policy (CODE-003, AUD-006, GFX-003): lost wake-ups for MIDI, overload, keyboard and touch edges when the queue is full. MIDI-001 and MIDI-002: SysEx single buffer and silent overflow. All need a policy decision (audit report §7).
- AUD-001..005 and BUILD-001: third-party AMY. Present in the pinned revision; to be reported upstream.
- MEM-006 residual: non-Windows `unix_display_init` ignoring `display_init()`. ARCH-002 residual: the ESP32 display-task start wait has no timeout.
- Memory-ordering and interrupt-context claims (release/acquire publication, lock-free `sched_claim` from the vsync callback, the sequencer retired-callback root) rest on code reading and two independent static reviews; they have not been exercised on dual-core ESP32 hardware, where such races actually occur.
- **Outstanding concurrency concerns, restated (audit §3, Revision 6):** (a) CV mapping bytes (`external_map`, `cv_synth_map`, `cv_local_override`) are plain byte accesses between the VM task and the render thread with no fences, and `cv_local_value` plus `cv_local_override` are two separate words (value now stored first, but not with release/acquire); `run_amy` clears the maps with `memset` on a restart; (b) sequencer callback lifetime: the retired-callback root relies on a window believed unreachable and untested under a collect-on-every-allocation build, `tsequencer_init()` clears slots while a hook could run, a remove-then-add into one slot can fire the new callback once at the old period, and `mp_obj_new_int(tick_count)` allocates in the hook after about 144 days. None of these is resolved or validated.
- **Binding sweep is not exhaustive.** Revision 6 exists because the Q1-001 sweep missed three bindings. Other bindings in `modtulip.c` that narrow arguments before use were not all read (audit §7). A complete read of the module is recommended before a release.
- ESP32 behaviour of the changes is unverified: the CODE-001 critical section, the render-hook guards, the sprite callback snapshot (IRAM function, timing under the 28 MHz pixel clock), and the `external_map` reuse. These need hardware runs.
- Short reads: `read_png_file` treats a single short read as `OSError(EIO)`. If a VFS legitimately returns fewer bytes than the file size in one call, large PNG files would now fail instead of failing later in the decoder. Verify with a large file on each target.
- Behaviour changes that raise where scripts previously got a silent result (see §4). Bundled Python apps and examples were not exercised; run them on a VM build before release.
- Q1-A02 behaviour change: a `WAIT_FAILED` in the audio control loop now shuts down the process with exit code 1. Previously it proceeded silently. Confirm this matches the intended native policy.
- Python layer (EXC, LIFE, CODE-004, MIDI-003/004): legacy for native; not reviewed here.

## 9. Known validation limitations

- The Windows and ESP32-S3 build environments were not used. No compilation has been performed.
- AMY headers and sources were read from the initialized `amy/` submodule. The `micropython/` submodule was read only for the atomic-section and scheduler contracts.
- No test has been executed. All items in [Q1_001_VALIDATION.md](./Q1_001_VALIDATION.md) are **NOT EXECUTED**.

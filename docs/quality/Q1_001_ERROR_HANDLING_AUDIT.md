# Q1-001 Error Handling and Robustness Audit

Status: static audit and targeted corrections. No compilation or runtime validation was performed.
Branch: `quality/error-handling` (base `f63664fa`, M1-009C).
Revision 2: scope extended to the native build sources compiled through `tulip.mk`, the existing register (MEM, CODE, AUD, LIFE) reassessed, AMY and Juno contracts verified against `amy/src/`, and Q1-A01, A02, A03, A05 and MEM-004, MEM-005, MEM-007 corrected (see §6 and §7).
Revision 3 (final focused review): readers of the MIDI worker `running` flag reviewed; every `audio_stop_event` wait now checked (Q1-A02); `GetLastError()` capture order fixed in all Windows failure paths (Q1-A01, A02, A03, new Q1-A07); MIDI length and byte-domain checks (MEM-007/MEM-008); MEM-001 re-verified; PNG file and decode failure handling (MEM-003); `external_map` write guarded (MEM-006). Still static verification only.
Revision 4 (extended systematic audit, starting from `be44e515`): `external_map` lifecycle and CV channel domain on all platforms (MEM-006); the full PNG, bitmap and sprite chain (Q1-A08, Q1-A09, Q1-A10, MEM-003); WinHTTP handle leak (Q1-A11, SEC-006); disposition of every remaining entry in `docs/audit/FINDINGS.md` (§7), with CODE-001, EXC-006 and GFX-002 corrected. Still static verification only; nothing compiled or run.
Revision 5 (final concurrency and lifecycle closure review, starting from `3aaf2c41`): synchronization of `external_map` and `cv_synth_map`, the VCV `sysex_buffer`, the sequencer and deferred-call slots (new Q1-A12), `sched_claim`, and sprite descriptors against the display callback; residual Critical and High register entries re-checked. Static verification only.
Revision 6 (final residual memory safety corrections, starting from `93b839b7`): three Python-reachable out-of-bounds defects found by the Q1-002 simplification review, in `modtulip.c`: `tulip_tfb_str` (Q1-A13, Q1-002 R-1), `tulip_cv_local` (Q1-A14, R-2) and `cv_input_hook` with `tulip_cv_in` (Q1-A15, R-3). They show that the Revision 5 statement "no further confirmed Critical or High item with an unambiguous local correction remains in C code" was too strong; see the erratum in §3. The outstanding concurrency concerns are restated in §3 and are not resolved. Static verification only.

## 1. Scope

### 1.1 Reviewed (first-party, native Windows build)

The native Windows build compiles the sources listed in `tulip/windows/Makefile` (`MODULA_NATIVE_LVGL=1`) plus the shared modules. The Makefile includes `tulip/shared/tulip.mk` unconditionally, so `modtulip.c`, `display.c`, `polyfills.c` and `amy_connector.c` are native-compiled. `i2s.c` is ESP32-only. The Python layer (`shared/py/*.py`) is not frozen into the native build, so it is legacy for the native target.

| File | Functions reviewed | Result |
|------|--------------------|--------|
| `tulip/shared/modula/module.c`, `module.h` | state machine, `require_phase`, `check_guards` | finding Q1-A06 |
| `tulip/shared/modula/module_registry.c`, `.h` | registry | no defect |
| `tulip/windows/juno_module.c` | `juno_init`, `juno_has_voices`, activate/deactivate | finding Q1-A05 (unverifiable) |
| `tulip/windows/native_storage.c`, `.h` | data-dir create, self-test | no defect (errno inference noted, §4) |
| `tulip/windows/native_lvgl.c` | LVGL setup, volume control | allocation checks present, no defect |
| `tulip/windows/win_midi.c`, `.h` | `valid`, `short_length`, worker, queues, send | finding Q1-A01; `valid` bounds verified |
| `tulip/windows/win_midi_bridge.c` | route, release notes | lock discipline verified, no defect |
| `tulip/windows/main.c` (startup, `run_native_audio`, `play_test_notes`, shutdown) | lifecycle, wait loops | finding Q1-A02 |
| `tulip/windows/win_http.c` | `tulip_win_http_fetch`, `raise_http_os_error` | handles closed on every path; finding Q1-A07 (error code captured after cleanup) |
| `tulip/windows/win_mphal.c` | `mp_hal_stdin_rx_chr`, atomic mutex | finding Q1-A03 |
| `tulip/windows/win_console.c` | console attach | no defect |
| `tulip/shared/amy_connector.c` (`run_amy` variants, `tulip_midi_read_short`, `tulip_midi_input_hook`, `external_map`) | start path, MIDI hook | finding Q1-A04; CODE-002 and MEM-006 reassessed (§1.2) |
| `tulip/shared/modtulip.c` (native-compiled) | `tulip_bg_scroll`, `tulip_bg_scroll_x_speed`, `tulip_sprite_bitmap`, `midi_list_to_buffer`, `tulip_midi_out`, `tulip_midi_local`, `tulip_bg_png`, `tulip_sprite_png`, `tulip_amy_set_external_channel` | MEM-003, MEM-004, MEM-005, MEM-006 (call site), MEM-007, MEM-008 corrected |
| `tulip/shared/display.c` (native-compiled) | screenshot PNG path, `display_init`, `display_teardown` | MEM-001, MEM-002 corrected; MEM-006 unwinding already present |
| `tulip/shared/desktop/unix_display.c` | `unix_display_init` (display_init call, `frame_bb`) | Windows path checked; non-Windows ignored result deferred (§4) |
| `tulip/shared/tulip_helpers.c` | `file_size`, `read_file`, `write_file` | contracts documented under MEM-003 |
| `tulip/shared/lodepng.c` (vendored, not modified) | `lodepng_decode`, `decodeGeneric`, allocators | output and dimension contract on error documented under MEM-003 |
| `tulip/shared/polyfills.c` (native-compiled) | `calloc_caps`, `free_caps` | MEM-009 corrected |

### 1.2 Register reassessment (`docs/audit/FINDINGS.md`)

No new IDs are created. Status key: **Corrected** (fixed in this branch or already fixed in the tree), **Still present** (open, native-relevant), **Legacy** (only in code not built for native), **ESP32-only** (not built for native; needs the ESP32 review), **Obsolete** (code no longer exists).

| ID | Status | Evidence |
|----|--------|----------|
| MEM-001 | Corrected (pre-existing; re-verified in revision 3) | `display.c` `display_screenshot`: `size_t outsize` is passed to `lodepng_encode(&out, &outsize, ...)`, which takes `size_t*`. Before `write_file` (`uint32_t` length) the code rejects `outsize > UINT32_MAX` and compares the returned count with `outsize`. The `size_t`/`uint32_t` mismatch is not present. The encoded buffer comes from lodepng's allocator, which is `malloc_caps` (`lodepng.c:76`), so `free_caps` is the matching release. |
| MEM-002 | Corrected (pre-existing) | LodePNG state cleanup on error and normal paths in `display.c`. |
| MEM-003 | Corrected in `7796b6a8`, extended in `90317637` | Contracts inspected (see §3, MEM-003 note). File reads go through `read_png_file`; decode failure raises before any image use. Revision 4 added header inspection, size limits and destination checks (Q1-A10). |
| MEM-004 | Corrected in `3f8f0a90` | Line index validated before indexing. |
| MEM-005 | Corrected in `15e35c70` | `sprite_bitmap` read bounds-checked against `SPRITE_RAM_BYTES`. |
| MEM-006 | Corrected for all supported platforms (`567d6d89`, `5a9216c1`; display part pre-existing) | `display_init` returns `bool`, tears down partial allocations through `display_teardown`, and both Windows and ESP32 `main` check it (commit `5aa793da`, pre-existing). `external_map` now carries its allocated size (`external_map_len`), is reused across restarts, is validated in the Python setter and guarded in both render hooks (revision 4, see §3). Residual: non-Windows `unix_display_init` (deferred, §7). |
| MEM-007 | Corrected in `17370e3c`, extended in `9ac2af79` | `midi_list_to_buffer` frees the buffer if element conversion raises; element range now checked. |
| MEM-008 | Corrected in `9ac2af79` | Lengths above `UINT16_MAX` and list elements outside 0-255 now raise `ValueError` before allocation or transmission. |
| MEM-009 | Corrected or obsolete | `polyfills.c` desktop `calloc_caps` now uses `calloc(count, size)`. |
| CODE-001 | Corrected in `38ac98e1` (revision 4) | Copy precedes head advance. The consumer and the producer's overflow head advance now share one `MICROPY_BEGIN_ATOMIC_SECTION` on every threaded port (on ESP32 that is the cross-core `mp_atomic_mux` spinlock, `micropython/ports/esp32/mphalport.h:68`). The web build is single threaded. |
| CODE-002 | Corrected | `tulip_midi_input_hook` rejects `len == 0 || len > MAX_MIDI_BYTES_PER_MESSAGE` before the copy. |
| CODE-003 | Still present (Medium); defer slot case corrected as EXC-006 | `mp_sched_schedule` result ignored at the remaining `amy_connector.c` and `keyscan.c` call sites. Deferred (drop policy not defined, §7). |
| CODE-004 | Legacy | Python `tulip_queue.py`; not in native build. |
| CODE-005 | Corrected | Tracks MEM-006. The listed sites (`amy_connector.c` map allocation, `modtulip.c` MIDI buffers, `display.c` allocation block) are handled. |
| AUD-001..004 | ESP32-only | `i2s.c` is not in the native source list. Needs the ESP32 review. |
| AUD-005 | ESP32-only | Same. |
| AUD-006 | Still present (linked to CODE-003) | Overload notification return ignored; same as CODE-003. |
| LIFE-001..008 | Legacy | Python layer (`ui.py`, `midi.py`, `sequencer.py`, `juno6.py`, `tulip.py`); not frozen into the native build. |

Q1-A findings in §3 are new and do not duplicate these IDs. Overlaps are cross-referenced, not re-filed.

### 1.3 Excluded or partially reviewed

- `lv_binding_micropython_tulip/` (759 files): vendored LVGL and binding. Third-party, excluded.
- `amy/` submodule: initialized in revision 2. `amy_start` (`amy.h:1373`, `api.c:575`) is `void`. `MAX_VOICES_PER_INSTRUMENT` is 32 (`amy.h:296`). `AMY_OSCS` is a runtime value (`amy.h:207`). `TULIP_JUNO_VOICES` is 6 (`amy_connector.h:16`).
- `micropython/` submodule: not reviewed in depth; only the calls into it from the native sources were checked.
- ESP32-S3 port (`tulip/esp32s3/`) and MicroPython VM code: not reviewed in depth. Out of the native-first scope for this pass. Deferred to a follow-up audit.
- `tools/` (2 files): not reviewed.

## 2. Verified safe (no finding)

- `win_midi.c` `valid()` rejects a NULL pointer and any length other than `short_length(status)`, with `short_length` at most 3. `win_midi.h` declares `bytes[3]`, so the copy in `win_midi_send` is bounded.
- `win_midi.c` RX queue blocks on the SRW lock. TX uses `TryAcquire`, so audio-side senders never block and drop on contention (`output_dropped` counts drops).
- `win_midi_bridge.c` takes `tulip_win_amy_control_lock` for control-state changes. The render callback does not take it.
- `win_http.c`: every error path after `WinHttpOpen` closes the handles it owns. `vstr` is cleared before raising. `u8_to_wide` handles a zero-length conversion.
- `native_storage.c`: path and bounds checks look correct.
- `native_lvgl.c`: allocation results are checked.
- Shutdown order in `main.c` (`SetEvent(audio_stop_event)`, `pthread_join`, `win_midi_stop`, `lv_deinit`) is consistent with the start order.

## 3. Findings

Severity uses the brief's scale. Confidence: **Confirmed** = defect visible in the source. **Suspected** = depends on information not available here.

### Q1-A01 — MIDI worker ignores `MsgWaitForMultipleObjectsEx` result

- **File/function:** `tulip/windows/win_midi.c`, `run_midi_worker`, line ~162.
- **Description:** The return value of `MsgWaitForMultipleObjectsEx` is discarded. On `WAIT_FAILED` it returns immediately, so the loop runs without blocking.
- **Trigger:** A Win32 failure of the wait (for example, an invalid handle after a bad teardown). Not normally reachable.
- **Consequence:** CPU spin in the MIDI worker. The loop does not exit, so the session keeps reporting active while it is not servicing MIDI.
- **Severity:** Low. **Confidence:** Confirmed (the code path exists). Triggering it is unlikely.
- **Proposed correction:** Count the failure in `errors` and stop the worker, or leave it as-is. The correct recovery (keep session active or tear it down, and how the caller learns) is undefined.
- **Decision:** **Corrected in `54102435`.** On `WAIT_FAILED` the worker increments `errors`, sets `running=0`, logs to stderr and breaks, so the existing cleanup runs and the loop no longer spins. The session stops; it is not kept alive.
- **Revision 3 review of `running` (all readers):** `push` and `pop` (gate queue access; a cleared flag makes `pop` return empty and `push` refuse), `win_midi_send` (returns false), `start_session` (reads the flag once after `ready` is signalled; a worker that fails its first wait just makes `start_session` call `stop_session`). No reader gates thread joining, handle closing or `clear()`. `stop_session` joins on the `worker` handle and `win_midi_stop` is called unconditionally by `main.c` (shutdown and both early-exit paths), so clearing `running` cannot bypass the join. The worker's own device cleanup (`midiInStop/Reset/Close`, `midiOutReset/Close`) runs after the loop on every exit. The lifecycle SRW lock is not touched by the worker. Because `worker` stays non-NULL after a self-exit, `win_midi_start` refuses a second start until `win_midi_stop`; this is intended. The failure is observable through `driver_errors` in `win_midi_get_stats`, which `main.c` turns into exit code 1. `GetLastError()` is now captured immediately after the failed wait, before the counter updates (commit `3b89e8a8`).
- **Validation:** Fault injection with an invalid wait handle (see VALIDATION checklist). **NOT EXECUTED.**

### Q1-A02 — Audio thread treats wait failure as stop

- **File/function:** `tulip/windows/main.c`, `run_native_audio`, poll loop at line ~157.
- **Description:** `while (WaitForSingleObject(audio_stop_event, wait_ms) == WAIT_TIMEOUT)` exits on `WAIT_FAILED` as if the stop event had fired. The failure is silent. `tulip_win_midi_poll` is not called again, and the thread proceeds to deactivate and unload the module.
- **Trigger:** Invalid or closed `audio_stop_event`. Not normally reachable.
- **Consequence:** The module is unloaded without an error report, and the process continues running with no audio or MIDI processing. This is a silent failure.
- **Severity:** Low. **Confidence:** Confirmed (the code path exists).
- **Proposed correction:** Log the failure outside the audio callback (this is a control thread, not the RT render path), then take the normal shutdown path.
- **Decision:** **Corrected in `ff80b1c1`.** The failure is logged from the control thread (not the render callback), `audio_status` is set to `AUDIO_FAILED`, `shutdown_requested` is set, and the loop breaks into the normal deactivate, unload and `amy_stop` path. The process exits with code 1. Recovery policy: shut down (no retry, no fallback).
- **Revision 3 follow-up (`0f3cc1a2`):** one unchecked wait remained: `WaitForSingleObject(audio_stop_event, INFINITE)` in the `RUN_NATIVE_TEST` path, plus the five waits in `play_test_notes`, where `!= WAIT_TIMEOUT` treated a failure as a stop request. All waits now go through `wait_audio_stop`, which reports a `WAIT_FAILED` once (capturing `GetLastError()` first), sets `AUDIO_FAILED` and `shutdown_requested`, and returns the result. `play_test_notes` returns false after a failure, so the test path does not wait (and log) a second time. Both paths then reach the same deactivate, unload and `amy_stop` sequence, and the existing `AUDIO_FAILED` check sets exit code 1. That check was inside `MODULA_NATIVE_LVGL` only; it now also applies to the VM build, after the VM thread is joined.
- **Validation:** Fault injection. **NOT EXECUTED.**

### Q1-A03 — Console stdin read collapses errors to EOF

- **File/function:** `tulip/windows/win_mphal.c`, `mp_hal_stdin_rx_chr` (lines ~255-265).
- **Description:** `ReadConsoleInput` failure is treated as EOF and returns `CHAR_CTRL_D`. `WaitForSingleObject` returning `WAIT_FAILED` is not distinguished from a timeout. It loops with `MICROPY_EVENT_POLL_HOOK`, which may spin.
- **Consequence:** A transient console error ends the REPL as if the user pressed Ctrl-D. A persistent wait failure can spin.
- **Severity:** Low. **Confidence:** Confirmed (code path). Consequence on real hardware: suspected.
- **Decision:** **Corrected in `ece303cf`.** A failed console wait (`WAIT_FAILED`) now returns `CHAR_CTRL_D`, the same value used for end of input, and logs to stderr. This is a documented policy choice: console loss ends the REPL as EOF instead of spinning. A real `ReadConsoleInput` error path is unchanged.
- **Revision 3 follow-up (`bb5fad91`):** `GetLastError()` was read after `MP_THREAD_GIL_ENTER()`, which can block and run other code. It is now captured immediately after the failed wait, before the GIL is reacquired.
- **Validation:** Run the console REPL with the console handle closed. **NOT EXECUTED.**

### Q1-A04 — TULIP_DESKTOP `run_amy` cannot report AMY start failure

- **File/function:** `tulip/shared/amy_connector.c`, `run_amy` (TULIP_DESKTOP variant, lines ~560-700).
- **Description:** The variant is `void` and calls `amy_start` without checking a status.
- **Consequence:** If AMY fails to start, native startup continues as if it succeeded. Failure is silent.
- **Severity:** Medium (incorrect error propagation). **Confidence:** Confirmed. `amy_start` is `void` (`amy.h:1373`, `api.c:575`), so the failure cannot be reported from `run_amy` without an upstream AMY API change.
- **Decision:** **Deferred.** The AMY start API is `void`. Adding a status would require changing AMY (a third-party submodule, which must not be modified) or inventing a check that cannot fail. No local correction is possible.
- **Validation:** Check the AMY `amy_start` signature with the submodule initialized, then reproduce a failing start. **NOT EXECUTED.**

### Q1-A05 — Juno voice array bounds: verified safe; NULL guard added

- **File/function:** `tulip/windows/juno_module.c`, `juno_has_voices`, lines 13-25.
- **Description:** `instrument_get_num_voices(channel, voices)` writes into `uint16_t voices[MAX_VOICES_PER_INSTRUMENT]`. The loop reads `TULIP_JUNO_VOICES` entries, and `osc_to_voice[AMY_OSCS]` is scanned up to `AMY_OSCS`. `osc_to_voice` is allocated by `patches_init` and freed by `patches_deinit`, so it can be NULL before patch init.
- **Trigger (NULL path):** `juno_has_voices` called before AMY patch init or after deinit.
- **Consequence (NULL path):** NULL dereference.
- **Consequence (bounds, if `TULIP_JUNO_VOICES > MAX_VOICES_PER_INSTRUMENT`):** out-of-bounds read and write on the stack. **Not reachable:** `TULIP_JUNO_VOICES` is 6 (`amy_connector.h:16`) and `MAX_VOICES_PER_INSTRUMENT` is 32 (`amy.h:296`). `instrument_get_num_voices` is bounded by the 32-entry array (`instrument.c:444`).
- **Severity:** Low for the NULL path. The bounds concern is not reproduced. **Confidence:** Confirmed for the NULL path; bounds verified safe.
- **Proposed correction:** NULL guard on `osc_to_voice` before use, matching `amy_connector.c:123,200`.
- **Decision:** **Corrected in `c083db4d`.** A NULL guard was added. No array-size change was needed.
- **Validation:** Call `juno_has_voices` before patch init (NULL guard). **NOT EXECUTED.**


### Q1-A06 — Module state machine: CORRUPT is terminal; failed activate has no defined recovery

- **File/function:** `tulip/shared/modula/module.c`, `require_phase`, `check_guards`, `modula_module_activate`.
- **Description:** `check_guards` moves the slot to CORRUPT, and there is no reset path. If `activate` fails after partial work, the state is not rolled back. The caller's recovery is not defined.
- **Consequence:** After a guard violation, the module cannot be reloaded without restarting the process. A partial activate may leave the instrument registered.
- **Severity:** Medium (incorrect recovery). **Confidence:** Not reproduced as a defect. Static review of `module.c`: a failed activate leaves the phase at INACTIVE, so unload stays allowed. `juno_activate` releases voices only when it created the instrument (skipped for an existing instrument owned by another module).
- **Decision:** **Not changed.** CORRUPT is preserved as the terminal state, as the brief requires unless evidence shows it is wrong. The remaining gap (no reload path after a guard violation) is a lifecycle-policy decision, so it is deferred. It is also part of the native architecture migration.
- **Validation:** Lifecycle tests with a failing `activate`. **NOT EXECUTED.**

### Q1-A07 — WinHTTP error code read after handle cleanup

- **File/function:** `tulip/windows/win_http.c`, `tulip_win_http_fetch` and `raise_http_os_error`.
- **Description:** On the connect and open-request failure paths the handles were closed with `WinHttpCloseHandle` and only then `raise_http_os_error` called `GetLastError()`. A close call can replace the thread's last error, so the reported code could belong to the close, not the failed call.
- **Consequence:** Misleading diagnostics (the OSError text). No memory or resource effect; handles were already released on all paths.
- **Severity:** Low. **Confidence:** Confirmed (ordering visible in source; whether a successful close overwrites the value is API dependent).
- **Decision:** **Corrected in `058891e5`.** `raise_http_os_error` takes the error code as a parameter and the callers capture `GetLastError()` immediately after the failing call, before any cleanup. The final failure path already captured the code before closing.
- **Audit of other sites:** `native_storage.c` reads `GetLastError()` straight after `CreateDirectoryW`; `main.c` reads it as the first call after `native_storage_init` returns, and that function makes no API call after the failure that sets the code. No change needed.
- **Validation:** Connect to an unreachable host through the Python HTTP binding. **NOT EXECUTED.** (`win_http.c` is compiled into both the VM and native Windows builds; it is only reachable from Python.)

### Register items addressed in revision 3

Build-condition note: `modtulip.c` lines 253-416 (including `midi_list_to_buffer`, `tulip_midi_out`, `tulip_midi_local`) are inside `#ifndef MODULA_NATIVE_LVGL`, so MEM-007 and MEM-008 apply to the Windows VM build and the ESP32 build, not to the native LVGL Windows binary. `tulip_amy_set_external_channel` is inside `#if defined(ESP_PLATFORM) || defined(AMYBOARD_VCV)`. `tulip_bg_png` and `tulip_sprite_png` are not excluded by `MODULA_NATIVE_LVGL`.

**MEM-007 / MEM-008 (`9ac2af79`).** Contract check: `tulip_send_midi_out(uint8_t *, uint16_t)` and `midi_local(uint8_t *, uint16_t)` take 16-bit lengths. `tulip_send_midi_out` forwards to `amy_external_midi_output(uint8_t *, uint32_t)` (`amy_midi.h:36`), which calls `midi_out`, whose hooks take `uint16_t` (`amy.h:1083`; `midi_out_external_hook`). The `bytes` path passed `bufinfo.len` (`size_t`) and the list path passed the list length unchecked, so a length of `65536 + n` was silently sent as `n` bytes (a different, shorter message), and the list path allocated before any check. A new `midi_length_checked` raises `ValueError` for lengths above `UINT16_MAX` before allocation or transmission. Valid byte domain: the buffer is `uint8_t` and AMY's parser consumes any byte 0-255 (status bytes 0x80-0xFF, data bytes 0-0x7F, SysEx payload). The list path used `mp_obj_get_int` and let the implicit narrowing wrap (`256` became `0`, `-1` became `255`). It now raises `ValueError` for values outside 0-255, inside the `nlr_push` region so the buffer is still freed. Message-level MIDI validity (for example data bytes above 0x7F in a short message) is not enforced; AMY's parser handles it and the existing API accepts arbitrary bytes. Zero-length input is unchanged.

**MEM-003 (`7796b6a8`).** Contracts inspected:
- `file_size` (`tulip_helpers.c:41`) returns `int32_t`: -1 when `file_exists` is 0, otherwise the `st_size` field; `mp_vfs_stat` may raise.
- `read_file` (`tulip_helpers.c:58`) returns the byte count from `mp_stream_rw` with `MP_STREAM_RW_ONCE` (a single read; an error result is cast to a large `uint32_t`); `mp_vfs_open` may raise. A negative `len` re-calls `file_size`.
- `malloc_caps` (`polyfills.c`, `amy.c:245`) returns NULL on failure and does not abort.
- `lodepng_decode_memory` (`lodepng.c:4977`, `decodeGeneric`) sets `*out = 0` and `*w = *h = 0` first, then `lodepng_inspect` writes the IHDR dimensions. On error `*w`/`*h` can already hold header values, and `*out` can hold an allocated buffer (post-processing and conversion failures return without freeing it). So on error the dimensions must not be trusted and `*out` must be freed. The decoder allocates through `malloc_caps`, so `free_caps` is the matching release; `free_caps(NULL)` is safe.

Defects confirmed in `tulip_bg_png` and `tulip_sprite_png`: (1) a missing file gave `file_size == -1`, stored in `uint32_t` (4 GiB) and passed to `malloc_caps`, which could succeed on a 64-bit host, and `read_file` then raised, leaking the buffer; (2) an allocation failure passed a NULL buffer to `read_file`; (3) `read_file` raising (VFS error) leaked the buffer; (4) a short read fed truncated data to the decoder; (5) after a decode error the code logged and still called `display_set_bg_bitmap_rgba` / `display_load_sprite_rgba` with a NULL or partial image and header dimensions, a NULL dereference. Correction: new static `read_png_file` (raises `OSError(ENOENT)` for a missing file, `RuntimeError` for an empty file, `MemoryError` on allocation failure, `OSError(EIO)` on a short or failed read, and frees the buffer when VFS raises); decode failure now frees the output and raises `RuntimeError("PNG decode failed")` after the existing diagnostic `printf`, and the image is not used. The input buffer is freed before raising. Behaviour for valid files and valid byte strings is unchanged. The vendored `lodepng.c` was not modified.

**MEM-006 (`567d6d89`).** Review result: `display_init` already checks every allocation, tears down through `display_teardown` and returns `false`; `main.c` (Windows) and `esp32s3/main.c` check it (pre-existing, commit `5aa793da`), so no display change was needed. The ESP32 `run_amy` already checks the `external_map` allocation and returns -1 before `amy_start`; its callers (`esp32s3/main.c:341`, `tulip_amyboard_start`) propagate the failure. Confirmed defect: `tulip_amy_set_external_channel` indexed `external_map` with an unvalidated `uint16_t` and no NULL check (the map has `max_oscs` entries and is NULL when `run_amy` failed or has not run). It now raises `RuntimeError` for a NULL map and `ValueError` for `osc >= AMY_OSCS`. Allocation and recovery for the remaining sites are deferred (§4).

### Revision 4 findings

Severity and confidence follow the §3 convention. The four new findings (Q1-A08 to Q1-A11) are **confirmed** by reading the code; none was reproduced at run time.

#### External channel mapping (MEM-006, commit `5a9216c1`)

Lifecycle of `external_map` on every platform, as found:

| Platform | Allocation | Initialisation | Access | Destruction |
|----------|-----------|----------------|--------|-------------|
| ESP32 Tulip / AMYboard | `run_amy` (`amy_connector.c`), `malloc_caps(max_oscs, INTERNAL)` before `amy_start`; NULL returns -1 and callers raise (`esp32s3/main.c:341`, `tulip_amyboard_start`) | `memset` 0 | `external_cv_render` (AMY render task), `tulip_amy_set_external_channel` (VM) | none; a second `run_amy` allocated a new map and leaked the old one while the render task could still read it |
| AMYboard VCV | `run_amy(void)`, plain `malloc` **after** `amy_start`, unchecked | loop, would crash on NULL | `external_cv_render` could run before the map existed | none |
| Windows, Linux, macOS, web | not allocated; render hook not installed; setter not compiled (`ESP_PLATFORM \|\| AMYBOARD_VCV`) | n/a | n/a | n/a |

Size: `global_init` copies the config (`amy.c:610`, `amy_global.config = c`), nothing else assigns `max_oscs` (searched `amy/src`), so `AMY_OSCS` equals the size passed to `malloc_caps`. The previous revision checked `AMY_OSCS`; the check now uses a recorded `external_map_len`, set where the map is allocated, so it holds even if AMY's value changes.

Channel domain (from the render hooks): a stored value of 0 means unmapped and a value `v > 0` selects output channel `v - 1`. AMYboard writes register `0x02` for channel 0 and `0x04` otherwise, and the VCV hook drops `cv_channel > 1`, so 0..2 is valid there. The Tulip CC DAC hook selects among four outputs (`cv_channel` 0..3 picks register and I2C address), so 0..4. These are `TULIP_CV_CHANNELS` (2 or 4) in `amy_connector.h`. Before: `uint8_t ch = mp_obj_get_int(...)` wrapped (`256` became 0, which silently cleared the mapping) and accepted 3..255, which AMYboard routed to CV2 and the VCV hook silently ignored. `tulip_set_cv_synth` had the same narrowing and silently ignored a synth number `>= MAX_CV_SYNTHS`, after narrowing it to `uint8_t` (`256` selected synth 0).

Corrections: osc, channel and synth are validated as `mp_int_t` before narrowing and raise `ValueError`; a NULL map raises `RuntimeError`. `run_amy` (ESP32) reuses an existing map and clears it, and fails with -1 (the existing failure value) if an existing map is smaller than the new `max_oscs`. The VCV `run_amy` allocates before `amy_start`, checks the result and logs a failure; the map is then simply absent (synth-based CV routing still works and the Python setter reports `RuntimeError`). Both render hooks test `external_map != NULL && osc < external_map_len` (two comparisons; no lock, allocation or logging on the render path). The map is never freed, deliberately, because the render task may read it until the process ends. VCV `sysex_buffer` allocation failure is now logged, but AMY's MIDI parser writes into it without a NULL check and `run_amy` is `void`, so no safe continuation exists; residual, see §7.

#### Q1-A08 — Sprite registration and drawing could read and write outside their arrays

- **File/function:** `modtulip.c` `tulip_sprite_register`, `tulip_sprite_bitmap`, `tulip_sprite_on/off/move`; `display.c` `display_bounce_empty` (LCD/SDL bounce callback), `display_load_sprite_rgba/raw`.
- **Description:** `tulip_sprite_register` set `spriteno_activated = spriteno + 1` before checking `spriteno < SPRITES` (and narrowed through `uint16_t`, then through the `uint8_t` counter). The drawing loop trusts the counter and indexes `sprite_vis`, `sprite_x_px/y_px/w_px/h_px` (32 entries each) and writes `collision_bitfield` (128 bytes) with a bit index growing as `s*(s-1)/2`. `sprite_mem`, width and height were stored unchecked, and the loop indexed `sprite_ram[sprite_mem + y*w + x]` (32768 bytes). With three arguments `args[3]` was read past the end of the argument array. Width and x are 16-bit, so `x + w > 65535` makes the `uint16_t` column counter wrap and the loop never end. `display_load_sprite_*` tested `mem_pos + len < SPRITE_RAM_BYTES` (32-bit sum can wrap; an exact fit was refused) and `sprite_bitmap(bytes, ...)` returned the length although nothing was loaded.
- **Trigger:** Python calls such as `tulip.sprite_register(40, 0, 32, 32)`, `sprite_register(0, 32000, 200, 200)`, or `sprite_register(0, 0, 65535, 1)`; also a torn update while the callback runs on another core.
- **Consequence:** out-of-bounds reads (and, through collision bits, writes) in the display callback, or a hang there. Memory corruption or crash.
- **Severity:** Critical. **Confidence:** Confirmed.
- **Correction (`27188e5a`, `90317637`):** `sprite_register` validates sprite number, `mem_pos` and `width * height` against the sprite RAM left (using the existing width and height when only `mem_pos` is given) before changing any state, rejects a 3-argument call, and raises `ValueError`. `sprite_bitmap(bytes)` raises when the load does not fit. `sprite_on/off/move` compare in the wide type so a wrapped value cannot select another sprite; their documented "ignore an invalid sprite or position" behaviour is unchanged. `display_bounce_empty` takes one snapshot of each sprite's fields, skips a sprite whose range does not fit sprite RAM and bounds the loop by `SPRITES`; this also covers torn updates. `display_load_sprite_*` compare `len` to the space left and accept an exact fit. The callback change adds a few integer operations per visible sprite per line and no lock, allocation or logging.
- **Validation:** `sprite_register` with each invalid combination; draw a registered 32x1024 sprite at `mem_pos` 0; stress re-registering while sprites are visible. **NOT EXECUTED.**

#### Q1-A09 — `bg_bitmap` and `bg_blit` argument handling

- **File/function:** `modtulip.c` `tulip_bg_bitmap`, `tulip_bg_blit`; `display.c` `check_dim_xywh`.
- **Description:** (1) the get path built `uint8_t bitmap[w*h*BYTES_PER_PIXEL]` on the stack: `w*h` (up to 65535 each) overflows `int`, and any realistic rectangle (for example 1000x600) exceeds a task stack; the buffer was also returned uninitialised when `check_dim_xywh` rejected the rectangle. (2) The set path read `w*h` bytes from the supplied bytes object without comparing its length (heap over-read). (3) `check_dim_xywh` passed `x+w-1` through a `uint16_t` parameter, so for example `x=10, w=65535` wrapped to 8 and passed. (4) `bg_blit` validated only the source rectangle on its default (non-alpha) path; its `uint16_t` loop counters never terminate when `y1+h` or `x1+w` exceeds 65535. (5) All arguments were narrowed with `uint16_t x = mp_obj_get_int(...)`.
- **Consequence:** stack overflow or crash, over-read of the Python heap, information disclosure (uninitialised stack bytes), an endless loop in the VM task.
- **Severity:** High (stack overflow and over-read), Medium for the hang. **Confidence:** Confirmed.
- **Correction (`27188e5a`, `90317637`, and a follow-up commit after code review):** arguments are converted by `arg_to_u16` (range 0..65535, raising `ValueError`). `bg_bitmap` validates the rectangle with the corrected `check_dim_xywh` (32-bit sum) in the binding; the get path builds the result in a `vstr` on the MicroPython heap (raises `MemoryError` on exhaustion) and the set path requires the buffer to hold the rectangle, so a rectangle not wholly inside the background now raises instead of being skipped silently or returning uninitialised bytes. `bg_blit` keeps the display functions' existing contract (source validated, destination clipped per pixel) and only rejects a destination for which `x1+w` or `y1+h` exceeds 65535, the case that makes the loop counters wrap; an initial version of this change rejected any destination not wholly on screen, which an independent review identified as a behaviour change for partly off-screen blits, so it was narrowed. The non-`bytes` argument case of the set path still returns without drawing; left unchanged and listed in §7.
- **Validation:** `bg_bitmap` get of 1x1, full-width rows and the whole background; set with a short bytes object; `bg_blit` with a partly off-screen destination (expect the visible part drawn, as before) and with `y1+h > 65535` (expect `ValueError`). **NOT EXECUTED.**

#### Q1-A10 — PNG dimensions, allocation limits and destination capacity (extends MEM-003)

- **File/function:** `modtulip.c` `tulip_bg_png`, `tulip_sprite_png`, new `png_decode_checked`.
- **Description:** the decoder allocated for whatever the 13-byte IHDR declared (a small file can request gigabytes, and on a 64-bit host `malloc` may succeed); `width * height * BYTES_PER_PIXEL` was computed in 32-bit `unsigned` (wraps for large images, and the sprite tuple reported the wrapped size); width and height were narrowed to `uint16_t` when drawing, so a 65537-wide image drew as 1 pixel wide with the wrong row stride; `x`, `y` and `mem_pos` were narrowed to `uint16_t` (negative and oversized values wrapped); a decoded sprite larger than the space left in sprite RAM was silently not loaded while the call reported its size.
- **Consequence:** memory exhaustion, wrong drawing, success reported for nothing.
- **Severity:** High. **Confidence:** Confirmed.
- **Correction (`90317637`):** `png_decode_checked` inspects the header (`lodepng_inspect`) before decoding and rejects width or height above `UINT16_MAX`, or more pixels than the destination can use (a bg image: the whole background, 1152x700; a sprite: the sprite RAM left from `mem_pos`), then decodes, re-checks that the decoded size equals the inspected size, and frees both buffers on every failure. Failures raise (`ValueError` for size, `RuntimeError` for decoder errors, with the existing diagnostic print). `bg_png` requires `x`/`y` inside the background (clipping at the right and bottom edges is unchanged); `sprite_png` requires `0 <= mem_pos < SPRITE_RAM_BYTES`.
- **Image chain review, stage by stage:**

| Stage | Result |
|-------|--------|
| File read and partial reads | `read_png_file` (revision 3): missing, empty, short and VFS-raising reads handled |
| Header and dimension limits | new, above |
| `width * height * 4` and `* BYTES_PER_PIXEL` | now 64-bit compare against a destination-derived limit, then at most 32768 |
| Decoder output ownership | caller frees with `free_caps`; error paths free a possibly non-NULL `*out` |
| Background drawing (`display_set_bg_bitmap_rgba`) | writes were already clipped to the 1152x700 buffer; reads follow `w*h*4` of a buffer of exactly that size; unchanged |
| Sprite RAM load | `display_load_sprite_rgba/raw` guarded with overflow-safe comparison; callers check first |
| Sprite drawing | Q1-A08 |
| Raw bitmap APIs | Q1-A09 |
| Screenshot encode (`display_screenshot`) | arguments clamped inside the function, buffers sized `w*h <= H_RES*V_RES`; reviewed, no change |
| Signed-to-unsigned | `arg_to_u16` and wide-type checks at each binding listed above |

- **Validation:** missing, empty, truncated, bit-flipped and oversized-IHDR PNGs; a 1152x700 PNG at (0,0); a 33x1000 sprite at `mem_pos` 0 (exact fit 33000 > 32768, expect error) and 32x1024 (exact fit, expect success); a sprite that fits only at a smaller `mem_pos`. **NOT EXECUTED.**

#### Q1-A11 — WinHTTP handles leaked when a conversion or the response buffer raises

- **File/function:** `win_http.c` `tulip_win_http_fetch`.
- **Description:** the method and header strings were converted (`m_new`) after the session, connection and request handles were open, and the response was grown with `vstr_add_len` inside the read loop; either raises `MemoryError`, skipping the three `WinHttpCloseHandle` calls.
- **Consequence:** handle leak per failed request; a large response on a small heap makes it repeatable.
- **Severity:** High (resource leak). **Confidence:** Confirmed.
- **Correction (`74c8eda0`):** conversions moved before the first handle; the read loop runs under `nlr_push` and closes the handles before the exception continues. The response size remains bounded only by the MicroPython heap (SEC-006, §7).
- **Validation:** fetch a response larger than the heap and confirm `MemoryError` and a stable handle count. **NOT EXECUTED.**

#### CODE-001, EXC-006 and GFX-002 (revision 4 corrections)

- **CODE-001 (`38ac98e1`).** `tulip_midi_read_short` (VM task) and `tulip_midi_input_hook` (AMY MIDI task, or the Windows control thread) both write `midi_queue_head`: the producer advances it when the queue overflows. Only Windows used an atomic section. On ESP32, `MICROPY_BEGIN_ATOMIC_SECTION` is `portENTER_CRITICAL(&mp_atomic_mux)`, a spinlock that also excludes the other core (`micropython/ports/esp32/mphalport.h`), and the Linux and macOS ports provide a mutex-based one. Both sides now use it on all ports except the single-threaded web build. The section covers a copy of at most 3 bytes, not the scheduler call. The hook is not the audio render path.
- **EXC-006 (`029e691d`).** `tulip_amy_sequencer_hook` cleared a defer slot after `mp_sched_schedule` even when the queue was full, losing the one-shot callback. The slot is now cleared only when scheduling succeeds, and is offered again on the next sequencer tick by the loop's existing test. The periodic sequencer path reads the callback once and skips a NULL (the slot is cleared callback-first, so the hook could previously schedule a NULL callable).
- **GFX-002 (`8ce2d0d3`).** `sched_claim` read and stored the pending stamp separately. It is now one `__atomic_compare_exchange_n`; a lost exchange means another core already queued the request.
- **Validation:** sequence-tagged MIDI burst across both cores until overflow; saturate the scheduler and confirm a deferred call runs once the queue drains; concurrent VSYNC and touch producers with a counter of queued requests. **NOT EXECUTED.**

### Revision 5 — concurrency and lifecycle closure review

Execution contexts, as found: the **VM task** (Python bindings), the **AMY render/sequencer thread** (hooks), the **ESP32 LCD vsync callback**, which is interrupt context (`esp_lcd` `on_vsync` -> `display_frame_done` -> `display_frame_done_generic` -> `tulip_frame_isr`), the **LCD bounce callback** (`display_bounce_empty`), the **touch task**, and on Windows the **audio control thread**. On Windows the atomic section is a non-recursive mutex, so no new code nests it around `mp_sched_schedule`.

**1. `external_map` and `cv_synth_map` (commit `345f1c19`).** Writers: `run_amy` (init and restart, clears), the VM setters (single byte stores). Reader: the render hook. Findings:
- *Confirmed (Medium):* both hooks read a mapping byte twice, once for the `> 0` test and once for `- 1`. A concurrent clear between the reads yields channel 255, which AMYboard writes to CV2 (`cv_channel == 0 ? 0x02 : 0x04`). Fixed by reading each byte once; no lock.
- The map pointer and `external_map_len` were published with plain stores after the allocation, and the new map was cleared after it was published. The reader now loads both with acquire; `run_amy` clears the map, then publishes the pointer, then the length, with release stores. The map is never freed or resized, so a reader holding a pointer always has valid memory.
- Repeated initialisation: a restart reuses and clears the map and clears `cv_synth_map` (byte stores, so a concurrent reader sees each byte as old or zero); the VCV variant now clears `cv_synth_map` before `amy_start` as well.
- Setters write single bytes; no multi-byte invariant spans the map and `cv_synth_map`, so a stale read is a one-block routing difference, not unsafe.
- Pre-existing, not changed: the ESP32 render hook performs a blocking `i2c_master_write_to_device` (up to 10 ms timeout) on the render path. That is an existing design constraint of the CV feature, outside this closure; recorded in §7.

**2. VCV `sysex_buffer` (commit `345f1c19`).** *Confirmed (High, conditional):* AMY's parser sets `sysex_flag` on any `0xF0` and writes `sysex_buffer[sysex_len++]` with no NULL check (`amy_midi.c:382-383`), and `parse_sysex` dereferences it; `run_amy(void)` cannot report an allocation failure, so a logged failure still ended in a NULL write on the first SysEx. Options considered: abort (unrecoverable policy for a 16 KiB allocation), skip `amy_start` (the host then renders an unstarted engine), or remove the failure mode. Chosen: static storage of `MAX_SYSEX_BYTES`, assigned before `amy_start`. Verified safe: `stop_midi` is a no-op in this build (`vcvrack/src/amy_stubs.c`, `Makefile.mp` line 98), so AMY never frees it, and the parser bound is `sysex_len < MAX_SYSEX_BYTES - 1`. If a build ever linked AMY's real `linux_midi.c`, which frees it, the static buffer must not be used; noted in the code comment. The ESP32 and Pico `run_midi` in AMY allocate it unchecked (AUD-001 class, third-party).

**3. Sequencer and deferred-call slots (Q1-A12, commit `dc486fe8`).** *Confirmed (High):*
- `sequencer_period[i]` was tested non-zero and then used as the divisor in a second read; `tulip.seq_remove_callback(s)` stores 0 from the VM task, so the AMY thread could divide by zero (a trap on x86 and on ESP32-S3). The hook now takes one acquire snapshot of the period.
- `tulip_defer` stored the callback before the argument and deadline, so the hook could schedule it with a NULL argument and a stale deadline (0 after the previous use). Slots are now published callback-last with a release store, and the hook clears them callback-last (the callback is the "slot is free" flag the VM reads).
- Sequencer add published the callback before the tick and period, and remove cleared the callback before the period. Add now stores tick, callback, then period (release); remove zeroes the period first.
- Callback lifetime: the hook copies a callback pointer from a GC root and passes it to `mp_sched_schedule`; the VM can clear the root and run a collection in between, and the object would be freed before it is queued. Taking the atomic section around read and schedule would nest it (the scheduler takes it internally; the Windows mutex is not recursive) and would add a lock to the sequencer hook. Instead a removed callback stays rooted in a new `sequencer_retired[slot]` array until the slot is next removed. Deferred calls need no retirement: only the hook clears a slot, after the scheduler queue (also a root) holds the callback.
- Slot management moved to `tsequencer_defer/add/remove` so the publication order is in one place; `tulip_seq_add_callback` converts its integer arguments before claiming a slot (`mp_obj_get_int` can raise).
- Remaining, deferred (Low): `mp_obj_new_int(tick_count)` allocates on the MicroPython heap from the hook once the tick count exceeds the small-integer range (about 144 days of uptime at 108 BPM and 48 PPQ). Clamping would change the value Python sees, so the decision is left open.

**4. `sched_claim` (commits `8ce2d0d3`, `82d9dcc6`).** Accesses to the three pending words: claim (compare-exchange), handler release (`= 0`, VM task), and undo after a refused `mp_sched_schedule` (`= 0`, ISR or task). The release and undo were plain stores mixed with the atomic claim, and the undo could erase a newer claim. All accesses now use `__atomic` builtins; `sched_claim` returns the stamp it stored, and `sched_unclaim` compare-exchanges that stamp to 0, so only the caller's own claim is cleared. The handler release stays an unconditional release store by design (it must reopen the word whichever stamp is there). `tulip_touch_isr` now reads the touch callback once. ESP32 interrupt-context compatibility: the builtins compile to lock-free 32-bit operations (`S32C1I` on xtensa), `get_ticks_ms` is `esp_timer_get_time` (interrupt safe), and no FreeRTOS call was added, so the vsync callback path is unchanged in kind. `mp_sched_schedule` already takes `mp_atomic_mux` from that context in the existing design; that is not new and was not changed. The CODE-001 atomic section is on the MIDI input path (a task), not in an interrupt.

**5. Sprite descriptors against the display callback (commit `16cdef98`, with `27188e5a`).** Descriptor fields (`sprite_mem`, `w`, `h`, `x`, `y`, `vis`) are written independently by the VM task, by `display_frame_done_generic` (mouse sprite, interrupt context) and by `display_reset_sprites`, and read by the bounce callback. The callback takes one snapshot per sprite and rejects any snapshot that does not fit sprite RAM (`mem < RAM` and `w*h <= RAM - mem`), so any mix of old and new fields reads inside `sprite_ram`; the loop is clamped to `SPRITES`. New in this revision: a sprite with `x >= H_RES` is skipped. The mouse position is written to `sprite_x_px[0]` without the `check_dim_xy` that Python moves go through, and `x` near 65535 with width up to 32768 wrapped the `uint16_t` column counter, an endless loop in the callback. Remaining visual tearing for one frame during an update is accepted (GFX-005). `enable_mouse_pointer` increments `spriteno_activated` non-atomically from the VM task; the value is only used through the `SPRITES` clamp, so a lost update is not a memory-safety issue.

**6. Remaining Critical and High entries in the register.** Re-read against the code after items 1-5:
- Corrected here or earlier: MEM-001..008, CODE-001, CODE-002, EXC-006, GFX-002, ARCH-002 (task creation), BUILD-001 (unreachable), plus Q1-A08 to Q1-A12.
- Third-party, present in the pinned AMY: AUD-001 to AUD-003 (and AMY's own unchecked `sysex_buffer` allocation in `run_midi` on ESP32 and Pico). Not modifiable here.
- MIDI-001 (SysEx single buffer): evidence reviewed. `tulip_sysex_len` is at most `MAX_SYSEX_BYTES + 2` and the buffer holds `MAX_SYSEX_BYTES + 2` bytes, so an overwrite during `sysex_in` can tear message content but cannot read out of bounds. It is a data-integrity and policy question (overwrite, drop newest, or a ring), and the 16 KiB copy cannot go inside a critical section on ESP32. No memory-safety defect, so the policy decision stays deferred.
- CODE-003, AUD-006, GFX-003, MIDI-002: scheduler and overflow loss policies, deferred as in §7.
- ARCH-002 residual (display start wait without timeout) and the Python-layer P1 entries (EXC, LIFE): unvalidated source observations or arbitrary-timeout decisions; deferred as in §7.
- No further confirmed Critical or High item with an unambiguous local correction remains in C code. **Erratum (Revision 6):** this sentence was wrong. The Q1-002 simplification review found three more Python-reachable out-of-bounds defects of the MEM-004 class in `modtulip.c` that the Q1-001 passes had not covered (Q1-A13 to Q1-A15, corrected in Revision 6). The Q1-001 sweep of the bindings was done by searching for the patterns found, not by reading every binding; the same class may exist in bindings not yet read (the legacy drawing and text bindings keep `uint16_t` narrowing, although their callees check bounds). That residual risk is recorded in §7.

### Revision 6 — residual memory safety corrections

Found by the Q1-002 review (`docs/quality/Q1_002_SIMPLIFICATION_AUDIT.md` §6, R-1 to R-3) and confirmed here by reading the callers and the downstream contracts. Each is a separate commit.

**Q1-A13 (R-1) — `tulip_tfb_str` (High, confirmed, commit `16ba8a9b`).**
- *Defect:* `x` and `y` were narrowed to `uint16_t` and used unchecked to index `TFB`, `TFBf`, `TFBfg` and `TFBbg`, which each hold `TFB_ROWS * TFB_COLS` bytes (`display_init`). The string was written for its whole length, with a `uint16_t` loop index over `strlen`, so a string of 65536 bytes or more also never terminated. The get path read all four tables at an unchecked cell. Python-reachable.
- *Contracts:* `display.c` already treats `x >= TFB_COLS || y >= TFB_ROWS` as invalid in its own helpers (`display_tfb_cursor` and the format helpers). `TFB_COLS` is the row stride of the tables, whatever the font; `display_tfb_update` reads a row up to the visible column count within it. `display_tfb_update` takes an `int8_t` row, which `y < TFB_ROWS` (50, or 30 on T-Deck) fits.
- *Correction:* position validated in the wide type against `TFB_COLS` and `TFB_ROWS`; the string length must fit in the flat table from the starting cell (`len <= TFB_ROWS * TFB_COLS - cell`); loops use `size_t`. A string that crosses the end of a row still continues into the next row's cells, as before; only a write past the end of the table is refused. Invalid input raises `ValueError`. Callers: no first-party Python in `tulip/shared` or `tulip/fs/tulip` calls `tfb_str`.
- *Left as it was:* the format, foreground and background arguments are narrowed to a byte when stored (values above 255 wrap). That is not a memory-safety issue and the valid range is 0 to 255, so it was not changed.
- *Validation:* NOT EXECUTED (see Q1_001_VALIDATION.md).

**Q1-A14 (R-2) — `tulip_cv_local` (High, confirmed, commit `08cdf67c`).**
- *Defect:* `uint8_t channel = mp_obj_get_int(...)` indexed `cv_local_value[2]` and `cv_local_override[2]`. Channels 2 to 255 wrote outside both arrays; 256 wrapped onto channel 0. Present only in the AMYboard hardware, AMYboard web and AMYboard VCV builds; not in the Windows or Tulip ESP32 builds. The function also set the override flag before converting the float argument, so a non-numeric value raised with the flag set and a stale value, and the flag was visible to the audio thread before the value.
- *Contract:* the arrays have two entries on every build (`amyboard_support.c` on hardware; `modtulip.c` on web and VCV). `amyboard.cv_in(channel)` passes its channel straight to `tulip.cv_in`; the AMYboard self-test calls it with a `channel` variable (the values it uses were not checked here).
- *Correction:* channel checked in the wide type against `MP_ARRAY_SIZE(cv_local_value)` (the real declaration) and refused with `ValueError`; the float is converted first, then the value is stored, then the flag. Valid channels 0 and 1 behave as before.

**Q1-A15 (R-3) — `cv_input_hook` and `tulip_cv_in` (Medium, confirmed for the Python path, suspected for the wire path, commit `9c4f78ca`).**
- *Defect:* the AMYboard **web** `cv_input_hook` returned `cv_local_value[channel]` for any `uint16_t` channel. AMY calls the hook on the audio thread with `0..AMY_MAX_CV_IN-1` (default 2, raised at build time with `-DAMY_MAX_CV_IN`) and with `cv_trig->pitch_cv`, a value a cv_trigger names. Whether AMY bounds that value against `AMY_MAX_CV_IN` was not verified here (the header comment says it is "the range a cv_trigger may name"), so the wire path is suspected; the Python path (`tulip.cv_in`) is confirmed. The AMYboard hardware hook (`amyboard_support.c`) and the VCV hook already return 0 for `channel > 1`. `tulip_cv_in` narrowed its argument to `uint8_t`, so 256 read channel 0.
- *Correction:* the web hook compares against the array size and returns 0 (the existing convention; one comparison, no lock, allocation or call on the audio thread). `tulip_cv_in` checks in the wide type and returns 0.0 for a channel outside the inputs, which is what the hardware and VCV hooks already returned for it, so no behaviour changes there for out-of-range values; only the 256 wrap is gone. If a host raises `AMY_MAX_CV_IN` above the array size, channels beyond it read as 0 rather than out of bounds.

**Outstanding Q1-001 concurrency concerns (restated; not resolved and not validated).**

*CV mapping byte accesses.* Revision 5 made the render hooks read each mapping byte once and published `external_map` in order, and Revision 6 stores `cv_local_value` before `cv_local_override`. What remains open:
- `external_map[osc]`, `cv_synth_map[s]` and `cv_local_override[c]` are written by the VM task and read by the AMY render thread with plain byte accesses and no fence. A stale read is believed harmless (one block of old routing), but that rests on code reading, not on a dual-core ESP32 test.
- `cv_local_value` (a `float`) and `cv_local_override` are two separate words. The reader can still see the new flag with the old value on a weakly ordered core, because the value store is not a release store and the hook load is not an acquire load. Only the AMYboard hardware hook uses a double buffer (`cv_pair_buf` with one index store).
- `run_amy` clears `external_map` and `cv_synth_map` with `memset` on a restart while a render thread could still be reading them if AMY had not been stopped first.
- `synth_for_osc` reads `osc_to_voice` and the instrument table from the render hook; whether that is always inside AMY's render lock, which protects those tables from the VM task, was not verified.

*Sequencer callback lifetime.* Revision 5 (Q1-A12) publishes slots in a fixed order and keeps a removed callback rooted in `sequencer_retired` until the slot is removed again. Open:
- The retirement only protects a pointer the hook read before the removal if no second removal of the same slot and a garbage collection both happen before `mp_sched_schedule` queues it. That window is believed unreachable but was not tested with a collector that collects on every allocation.
- `tsequencer_init()` (VM soft reset) clears every slot and the retired array while a hook could still be running on another core.
- A remove followed by an add into the same slot while the hook is mid-iteration can fire the new callback once at the old period.
- `mp_obj_new_int(tick_count)` in the hook allocates on the MicroPython heap once the tick count leaves the small-integer range (about 144 days of uptime).
- The deferred-call path assumes only the hook clears a slot; a VM-side cancel does not exist, so that assumption holds today but is not enforced.

## 4. Items checked and not raised

- `native_storage_test`: `_wfopen` failure is treated as `ENOENT` based on `errno`. This may be correct, but it is not verified. Low, not raised.
- `win_midi.c` worker startup: `ok` gates session start, and failure cleans up through `stop_session`. Verified.
- Deferred residuals of MEM-006 / CODE-005: see §7 (non-Windows `unix_display_init`; VCV `sysex_buffer`).
- `lodepng.c` is vendored third-party code; the error-path ownership behaviour was handled in the callers and the file was not modified.

## 5. Summary by severity

Q1-A findings (this audit):

| Severity | Confirmed | Suspected | Not reproduced | Corrected | Deferred |
|----------|-----------|-----------|----------------|-----------|----------|
| Critical | 1 (Q1-A08) | 0 | 0 | 1 (Q1-A08) | 0 |
| High | 6 (Q1-A09, A10, A11, A12, A13, A14) | 0 | 0 | 6 (Q1-A09, A10, A11, A12, A13, A14) | 0 |
| Medium | 2 (Q1-A04, A15 Python path) | 1 (Q1-A15 wire path) | 1 (Q1-A06) | 1 (Q1-A15) | 1 (Q1-A04) |
| Low | 4 (Q1-A01, A02, A03, A07) | 0 | 1 (Q1-A05 bounds; NULL path is Low and corrected) | 5 (Q1-A01, A02, A03, A05, A07) | 0 |

Q1-A06 is also not a deferral of code: the state machine behaves as designed; only the reload policy is open (§7).

Register entries corrected in this branch (existing IDs, no new IDs): MEM-003 (High), MEM-004 (High), MEM-005 (High), MEM-006 (High, including the revision 5 render-side and VCV changes), MEM-007 (High), MEM-008 (Medium), CODE-001 (High), EXC-006 (High), GFX-002 (High, completed in revision 5), and SEC-006 in part (handle leak only). MEM-001 and MEM-002 were already corrected in the tree; MEM-001 was re-verified in revision 3. CODE-005 is closed with MEM-006. Q1-A12 (sequencer slot races) is new in revision 5. Q1-A13, Q1-A14 and Q1-A15 are new in revision 6 (the Q1-002 findings R-1, R-2 and R-3).

Register entries still open: see §7 (each has a reason and the alternatives that need a decision).

## 6. Code corrections

| Finding | Commit | File and function | Change |
|---------|--------|-------------------|--------|
| Q1-A01 | `54102435` | `tulip/windows/win_midi.c` `run_midi_worker` | Check `MsgWaitForMultipleObjectsEx`; on `WAIT_FAILED` count error, stop worker, log, break to cleanup |
| Q1-A02 | `ff80b1c1` | `tulip/windows/main.c` `run_native_audio` | On `WAIT_FAILED` log from the control thread, set `AUDIO_FAILED` and `shutdown_requested`, follow normal shutdown; exit code 1 |
| Q1-A03 | `ece303cf` | `tulip/windows/win_mphal.c` `mp_hal_stdin_rx_chr` | On `WAIT_FAILED` log and return `CHAR_CTRL_D` (EOF); no spin |
| Q1-A05 | `c083db4d` | `tulip/windows/juno_module.c` `juno_has_voices` | NULL guard on `osc_to_voice` before use |
| MEM-004 | `3f8f0a90` | `tulip/shared/modtulip.c` `tulip_bg_scroll`, `tulip_bg_scroll_x_speed` | Validate line index as `mp_int_t` in `[0, V_RES)` before indexing; raise `ValueError` |
| MEM-005 | `15e35c70` | `tulip/shared/modtulip.c` `tulip_sprite_bitmap` | Validate `mem_pos` and `length` against `SPRITE_RAM_BYTES` (overflow-safe); raise `ValueError` |
| MEM-007 | `17370e3c` | `tulip/shared/modtulip.c` `midi_list_to_buffer` (new static helper) | Convert list under `nlr_push`; free buffer on exception; check `malloc_caps` result |
| Q1-A01 (follow-up) | `3b89e8a8` | `tulip/windows/win_midi.c` `run_midi_worker` | Capture `GetLastError()` right after the failed wait |
| Q1-A02 (follow-up) | `0f3cc1a2` | `tulip/windows/main.c` `wait_audio_stop` (new), `play_test_notes`, `run_native_audio`, exit-code check | Every `audio_stop_event` wait checked through one helper; `AUDIO_FAILED` also maps to exit code 1 in the VM build |
| Q1-A03 (follow-up) | `bb5fad91` | `tulip/windows/win_mphal.c` `mp_hal_stdin_rx_chr` | Capture `GetLastError()` before `MP_THREAD_GIL_ENTER()` |
| Q1-A07 | `058891e5` | `tulip/windows/win_http.c` `raise_http_os_error`, `tulip_win_http_fetch` | Pass the error code captured before handle cleanup |
| MEM-008, MEM-007 | `9ac2af79` | `tulip/shared/modtulip.c` `midi_length_checked` (new), `midi_list_to_buffer`, `tulip_midi_out`, `tulip_midi_local` | Reject lengths above `UINT16_MAX` and list values outside 0-255 with `ValueError`, before allocation or transmission |
| MEM-003 | `7796b6a8` | `tulip/shared/modtulip.c` `read_png_file` (new), `tulip_bg_png`, `tulip_sprite_png` | File and allocation failures raise and free; decode failure frees output and raises instead of using the image |
| MEM-006 | `567d6d89` | `tulip/shared/modtulip.c` `tulip_amy_set_external_channel` | NULL and `osc < AMY_OSCS` checks before writing `external_map` |
| MEM-006 | `5a9216c1` | `amy_connector.c/.h` (`external_map_len`, `run_amy` ESP32 and VCV, render hooks), `modtulip.c` `tulip_amy_set_external_channel`, `tulip_set_cv_synth` | Recorded allocation size, reuse across restart, VCV allocation before start and checked, render hook guards, osc, channel and synth validated before narrowing against the real domain |
| Q1-A08 | `27188e5a` | `display.c` `display_bounce_empty`, `check_dim_xywh`, `display_load_sprite_rgba/raw` | Sprite snapshot and bounds in the callback, loop clamped to `SPRITES`, 32-bit rectangle check, overflow-safe sprite RAM check |
| Q1-A08, Q1-A09, Q1-A10, MEM-003 | `90317637` | `modtulip.c` `tulip_sprite_register`, `tulip_sprite_bitmap`, `tulip_sprite_on/off/move`, `tulip_bg_bitmap`, `tulip_bg_blit`, `png_decode_checked` (new), `arg_to_u16` (new), `tulip_bg_png`, `tulip_sprite_png` | Argument validation before narrowing, destination and size checks, heap-built bitmap result, header-first PNG decode with limits |
| Q1-A08 | `e5c81119` | `modtulip.c` | Trailing whitespace on a changed line |
| Q1-A09 | `ed388ea3` | `modtulip.c` `tulip_bg_blit` | Destination clipping preserved after review; only counter-wrapping destinations rejected |
| EXC-006 | `029e691d` | `tulip/shared/tsequencer.c` `tulip_amy_sequencer_hook` | Defer slot cleared only on successful scheduling; NULL callback guard |
| CODE-001 | `38ac98e1` | `amy_connector.c` `tulip_midi_read_short`, `tulip_midi_input_hook` | Shared atomic section on all threaded ports |
| GFX-002 | `8ce2d0d3` | `modtulip.c` `sched_claim` | Atomic compare-exchange claim |
| Q1-A11, SEC-006 | `74c8eda0` | `tulip/windows/win_http.c` `tulip_win_http_fetch` | Conversions before handles; handles closed when the read loop raises |
| Q1-A13 (R-1) | `16ba8a9b` | `tulip/shared/modtulip.c` `tulip_tfb_str` | Position validated in the wide type against `TFB_COLS` / `TFB_ROWS`; string length checked against the flat table; `size_t` loops; `ValueError` |
| Q1-A14 (R-2) | `08cdf67c` | `tulip/shared/modtulip.c` `tulip_cv_local` | Channel validated against `MP_ARRAY_SIZE(cv_local_value)` before narrowing; float converted before any write; value stored before flag |
| Q1-A15 (R-3) | `9c4f78ca` | `tulip/shared/modtulip.c` web `cv_input_hook`, `tulip_cv_in` | Web hook returns 0 outside the array (existing convention); `cv_in` checks in the wide type and returns 0.0 outside the inputs |
| Q1-A12 | `dc486fe8` | `tsequencer.c/.h` (`tulip_amy_sequencer_hook`, new `tsequencer_defer/add/remove`, `sequencer_retired`), `modtulip.c` (`tulip_defer`, `tulip_seq_*`) | Single period snapshot (no divide by zero), callback-last publication and clearing with release/acquire, retired-callback root, argument conversion before slot claim |
| GFX-002 | `82d9dcc6` | `modtulip.c` `sched_claim`, `sched_release`, `sched_unclaim`, trampolines, ISR entry points | All pending-word accesses atomic; undo clears only the caller's own stamp; touch callback read once |
| Q1-A08 | `16cdef98` | `display.c` `display_bounce_empty` | Skip sprites with `x >= H_RES` so the column counter cannot wrap |
| MEM-006 | `345f1c19` | `amy_connector.c` (`cv_osc_channel`, both `external_cv_render`, ESP32 and VCV `run_amy`) | Mapping bytes read once; ordered publication of `external_map`; VCV `cv_synth_map` cleared before start; VCV `sysex_buffer` static |

Not changed, with reasons: see §7. Q1-A03 policy: a failed console wait is treated as EOF; the alternatives are a retry (rejected: arbitrary retry) or a fatal exit (not in the REPL's current contract).

Regression risk: MEM-004, MEM-005, MEM-006, MEM-007, MEM-008, Q1-A08, Q1-A09, Q1-A10, Q1-A13, Q1-A14 and Q1-A15 introduce `ValueError`, `RuntimeError` or `MemoryError` on inputs that previously read or wrote out of bounds, wrapped silently, were skipped silently, or dereferenced NULL. Valid inputs are unchanged, but Python code that relied on a wrap or a silent skip (a MIDI list element `256` or `-1`; a negative or oversized `bg_png` position; a `bg_bitmap` rectangle partly off the background; a sprite registered with an out-of-range number or past sprite RAM; `set_cv_synth` with a synth number of 32 or more; `tulip.tfb_str` at a position outside the text grid or a string that would run past the end of the grid; `tulip.cv_local` with a channel other than 0 or 1) now raises. `tulip.cv_in` with a channel outside 0 and 1 still returns 0.0 (only the 256-wraps-to-0 case changes). A `tulip.cv_local` call with a non-numeric value now leaves the override unchanged instead of setting the flag first. `check_dim_xywh` now accepts a zero-width or zero-height rectangle that the old test rejected only at `x=0`; nothing is drawn for it. A sprite that exactly fills the remaining sprite RAM is now loaded (it was silently skipped). MEM-003 and Q1-A10 turn a decode failure, missing file or oversized image (previously a crash, leak or garbage draw) into an exception. CODE-001 adds a critical section of at most three bytes on every threaded port. The `display_bounce_empty` change adds a few integer operations per visible sprite per line. Q1-A02 and Q1-A01 change behaviour only when a wait fails. The Q1-A02 exit-code check now also applies to the VM Windows build.

## 7. Disposition of every unresolved entry in `docs/audit/FINDINGS.md`

Status after revision 4. "Third-party" means the code is in the pinned `amy/`, `micropython/` or `lv_binding_micropython_tulip/` submodules, which must not be modified, so the defect is recorded for the upstream owner.

| ID | Disposition | Reason and alternatives |
|----|-------------|-------------------------|
| ARCH-001 | Out of scope | Build-time submodule patching; build provenance, not error handling. |
| ARCH-002 | Corrected (pre-existing, `5aa793da`) | Task creation results are checked in `esp32s3/main.c` (`ESP_ERROR_CHECK` for display and MicroPython tasks, logged for USB and touch). Residual: `ulTaskNotifyTake(pdTRUE, portMAX_DELAY)` waits forever for the display task's start notification; a display task that fails before notifying hangs boot. Needs the ESP32 review of `esp32s3_display.c`; deferred. |
| ASSET-002..011, LIC-001..003 | Out of scope | Licence and provenance release gates; not touched (constraint: no licensing changes). |
| AUD-001..005 | Third-party, deferred | Confirmed still present in the pinned AMY: unchecked `xSemaphoreCreateBinary`/`xSemaphoreCreateMutex`/`xTaskCreatePinnedToCore` (`i2s.c:458-463`, `amy.c:159`), `i2s_channel_read/write` results ignored (`i2s.c:336-340,533-535`), `portMAX_DELAY` waits (`i2s.c:297,312,412,506`). Report upstream; Tulip cannot correct them locally. |
| AUD-006, CODE-003 | Deferred (policy) | `mp_sched_schedule` result ignored for the MIDI notification (`amy_connector.c`), overload notification and keyboard/quit/switch callbacks (`keyscan.c`). The failure means a full scheduler queue; MIDI data is queued regardless, so only the wake-up is lost. Alternatives: (a) drop and count, exposed through a diagnostic; (b) set a pending flag and re-offer it from a periodic hook, as EXC-006 now does for deferred calls; (c) raise `MICROPY_SCHEDULER_DEPTH`. Each changes observable behaviour or adds an interface, so the choice belongs to the architecture owner. |
| BUILD-001 | Third-party, analysed | `amy_midi.c:352` `% SYSEX_COPY_SLOTS` is inside `if (slot)`, and `slot` is NULL whenever `SYSEX_COPY_SLOTS` is 0 (the array is then dimensioned 1 and never allocated), so the zero divisor is not reachable. Compiler diagnostic only; upstream could guard it with `#if SYSEX_COPY_SLOTS > 0`. |
| CODE-001 | Corrected (`38ac98e1`) | See §3. |
| Q1-A12 | Corrected (`dc486fe8`) | Sequencer and deferred-call slot races; see §3, Revision 5, item 3. |
| CODE-002 | Corrected (pre-existing) | See §1.2. |
| CODE-004 | Legacy | Python `tulip_queue.py`; not in the native build; Python-layer review remains open. |
| CODE-005, MEM-001..008, EXC-006, GFX-002 | Corrected | See §1.2 and §3. |
| EXC-001..005, LIFE-001..008, MIDI-003, MIDI-004 | Legacy (Python) | Python modules (`ui.py`, `tulip.py`, `midi.py`, `sequencer.py`, `juno6.py`) are not frozen into the native build. Not reviewed in this C audit; they need runtime tests on a VM build. |
| GFX-001 | Deferred | LVGL runs through the MicroPython scheduler by design; a latency characteristic, not an error path. |
| GFX-003 | Deferred (policy) | `tulip_touch_isr` ignores the scheduler result for finger down/up edges. A latch for lost edges must preserve down/up order (coalescing a lost pair changes meaning). Alternatives as for CODE-003. |
| GFX-004, GFX-006, AUD-005 | Deferred | Execution-time and counter accuracy; need hardware measurement (T-UI, T-AUDIO). Static review cannot decide them. |
| GFX-005 | Deferred | Background writes while the bounce callback scans: tearing, not memory unsafety (writes are bounds-checked, Q1-A08/A09). Ownership needs a design decision (double buffer or vsync-gated writes). |
| MIDI-001 | Deferred (policy; no memory-safety defect) | One SysEx buffer (`tulip_sysex_buffer`) can be overwritten before `sysex_in` reads it. Bounds verified in revision 5: the length is at most `MAX_SYSEX_BYTES + 2` and the buffer holds that many bytes, so an overwrite tears content but cannot read out of bounds. Making the copy atomic would hold a critical section for up to 16 KiB in PSRAM, which can delay I2S interrupts. Alternatives: a ring of slots, or drop the newer message and count it. |
| MIDI-002 | Deferred (policy) | The overflow path drops the oldest message by design (comment "Loss here only affects Python observers"); the Windows native path already recovers held notes on input loss. A counter needs an exposed interface. |
| PERF-001 | Out of scope | Configuration measurement. |
| Q1-A04 | Deferred (third-party API) | `amy_start` is `void`. Checking `amy_global.*` afterwards would not be reliable (`global_init` returns -1 on bus allocation failure but `amy_start` ignores it and continues). Needs an AMY API change. |
| Q1-A06 | Deferred (design) | `CORRUPT` is terminal by design and preserved. Alternatives if a reload is required: an explicit reset call valid only after `unload` fails, or process restart as today. Needs the lifecycle owner. |
| SEC-001..005, SEC-007..009 | Out of scope | Security (TLS, OTA, archives, redirects, credentials); handled by the security campaign, not this robustness audit. Python-layer items need a VM build. |
| SEC-006 | Partly corrected (`74c8eda0`) | Handle leak on exhaustion fixed. The response size is bounded only by the MicroPython heap; an explicit limit is a policy choice. |
| `unix_display_init` (MEM-006 residual) | Deferred | Ignores `display_init()` on Linux, macOS and web (not Windows, not ESP32). Continuing would dereference NULL buffers, but what those `main` loops should do with no display is not defined in this repository. |
| VCV `sysex_buffer` (MEM-006 residual) | Corrected in revision 5 (`345f1c19`) | Static storage assigned before `amy_start`; see §3, Revision 5, item 2. |
| ESP32 CV render hook blocking I2C | Deferred (pre-existing design) | `external_cv_render` calls `i2c_master_write_to_device` with a 10 ms timeout on the render path. Moving the write to a task would be an architectural change to the CV feature. |
| Other `modtulip.c` bindings (class of MEM-004) | Open (residual risk) | The Q1-001 sweep found and fixed the bindings it found by pattern; it was not a line-by-line read of every binding. The legacy drawing bindings (`bg_line`, `bg_rect`, `bg_circle`, `bg_char`, `bg_str`, ...) keep `uint16_t` narrowing of coordinates; their callee `display_set_bg_pixel_pal` checks bounds before writing (observed); the other callees (`bresenham.c`, the text and character drawing) were not traced. A full read is recommended before release. |
| CV mapping byte accesses, sequencer callback lifetime | Open (not validated) | Restated with specifics in §3, Revision 6, "Outstanding Q1-001 concurrency concerns". |
| `tulip_amy_sequencer_hook` `mp_obj_new_int` | Deferred (Low) | Allocates on the MicroPython heap from the hook once the tick count leaves the small-integer range (about 144 days at 108 BPM). Clamping changes the value Python sees. |
| `bg_bitmap` set with a non-`bytes` argument | Deferred (Low) | Silently draws nothing. Raising `TypeError` would be a behaviour change for existing scripts; decision needed. |

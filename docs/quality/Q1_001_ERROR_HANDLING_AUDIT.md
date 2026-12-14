# Q1-001 Error Handling and Robustness Audit

Status: static audit and targeted corrections. No compilation or runtime validation was performed.
Branch: `quality/error-handling` (base `f63664fa`, M1-009C).
Revision 2: scope extended to the native build sources compiled through `tulip.mk`, the existing register (MEM, CODE, AUD, LIFE) reassessed, AMY and Juno contracts verified against `amy/src/`, and Q1-A01, A02, A03, A05 and MEM-004, MEM-005, MEM-007 corrected (see §6 and §7).
Revision 3 (final focused review): readers of the MIDI worker `running` flag reviewed; every `audio_stop_event` wait now checked (Q1-A02); `GetLastError()` capture order fixed in all Windows failure paths (Q1-A01, A02, A03, new Q1-A07); MIDI length and byte-domain checks (MEM-007/MEM-008); MEM-001 re-verified; PNG file and decode failure handling (MEM-003); `external_map` write guarded (MEM-006). Still static verification only.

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
| MEM-003 | Corrected in `7796b6a8` | Contracts inspected (see §3, MEM-003 note). File reads go through `read_png_file`; decode failure raises before any image use. |
| MEM-004 | Corrected in `3f8f0a90` | Line index validated before indexing. |
| MEM-005 | Corrected in `15e35c70` | `sprite_bitmap` read bounds-checked against `SPRITE_RAM_BYTES`. |
| MEM-006 | Corrected for native call sites (`567d6d89`; display part pre-existing) | `display_init` returns `bool`, tears down partial allocations through `display_teardown`, and both Windows and ESP32 `main` check it (commit `5aa793da`, pre-existing). `external_map` is NULL-checked in `run_amy` (ESP32 variant); `tulip_amy_set_external_channel` now checks NULL and `osc < AMY_OSCS`. Residual items deferred (§4): `AMYBOARD_VCV` `run_amy` and non-Windows `unix_display_init`. |
| MEM-007 | Corrected in `17370e3c`, extended in `9ac2af79` | `midi_list_to_buffer` frees the buffer if element conversion raises; element range now checked. |
| MEM-008 | Corrected in `9ac2af79` | Lengths above `UINT16_MAX` and list elements outside 0-255 now raise `ValueError` before allocation or transmission. |
| MEM-009 | Corrected or obsolete | `polyfills.c` desktop `calloc_caps` now uses `calloc(count, size)`. |
| CODE-001 | Partly corrected | Copy precedes head advance; Windows path inside the atomic section. ESP32 atomicity and the producer-side overflow head advance remain open. Deferred. |
| CODE-002 | Corrected | `tulip_midi_input_hook` rejects `len == 0 || len > MAX_MIDI_BYTES_PER_MESSAGE` before the copy. |
| CODE-003 | Still present (Medium) | `mp_sched_schedule` result ignored at `amy_connector.c` call sites. Deferred (drop policy not defined). |
| CODE-004 | Legacy | Python `tulip_queue.py`; not in native build. |
| CODE-005 | Corrected for the listed call sites; residuals deferred | Tracks MEM-006. The listed sites (`amy_connector.c` map allocation, `modtulip.c` MIDI buffers, `display.c` allocation block) are handled; see MEM-006 residuals. |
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

## 4. Items checked and not raised

- `native_storage_test`: `_wfopen` failure is treated as `ENOENT` based on `errno`. This may be correct, but it is not verified. Low, not raised.
- `win_midi.c` worker startup: `ok` gates session start, and failure cleans up through `stop_session`. Verified.
- Deferred residuals of MEM-006 / CODE-005 (recovery policy not defined, so not changed):
  - `AMYBOARD_VCV` `run_amy` (`amy_connector.c`, around line 733): `external_map = malloc(...)` is unchecked, runs after `amy_start` (the render hook can already be installed), and `run_amy` is `void`. A fix needs a caller-visible failure policy for the VCV plugin. The Python entry point is now guarded.
  - `unix_display_init` (`desktop/unix_display.c`) ignores the `bool` from `display_init()` on non-Windows desktop ports (Linux, macOS, web); continuing would dereference NULL buffers. Windows calls `display_init()` from `main` and checks it. The correct behaviour of the other ports' main loops with no display is not defined here.
- `lodepng.c` is vendored third-party code; the error-path ownership behaviour was handled in the callers and the file was not modified.

## 5. Summary by severity

Q1-A findings (this audit):

| Severity | Confirmed | Suspected | Not reproduced | Corrected | Deferred |
|----------|-----------|-----------|----------------|-----------|----------|
| Critical | 0 | 0 | 0 | 0 | 0 |
| High | 0 | 0 | 0 | 0 | 0 |
| Medium | 1 (Q1-A04) | 0 | 1 (Q1-A06) | 0 | 1 (Q1-A04) |
| Low | 4 (Q1-A01, A02, A03, A07) | 0 | 1 (Q1-A05 bounds; NULL path is Low and corrected) | 5 (Q1-A01, A02, A03, A05, A07) | 0 |

Register entries corrected in this branch (existing IDs, no new IDs): MEM-003 (High), MEM-004 (High), MEM-005 (High), MEM-006 (High, native call sites), MEM-007 (High), MEM-008 (Medium). MEM-001 and MEM-002 were already corrected in the tree; MEM-001 was re-verified in revision 3.

Register entries still open (not corrected here): CODE-001 (High, partly corrected; ESP32 atomicity and producer overflow head advance), CODE-003 and AUD-006 (Medium; scheduler drop policy), MEM-006 residuals (`AMYBOARD_VCV` `run_amy`, non-Windows `unix_display_init`), AUD-001..005 (ESP32-only, not reviewed in depth).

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

Not changed, with reasons:

- Q1-A04: `amy_start` is `void` (`amy.h:1373`). No local correction is possible without an upstream AMY change, and AMY must not be modified.
- Q1-A06: CORRUPT preserved (see §3).
- CODE-001 (ESP32 part), CODE-003: deferred. Each needs a policy decision (ESP32 atomicity model, scheduler drop policy). MEM-006 residuals: see §4.
- Q1-A03 policy: a failed console wait is treated as EOF. This is a choice; alternatives are a retry (rejected: arbitrary retry) or a fatal exit (not in the REPL's current contract).

Regression risk: MEM-004, MEM-005, MEM-007, MEM-008 and MEM-006 introduce `ValueError`/`RuntimeError` on inputs that previously read or wrote out of bounds, wrapped silently, or dereferenced NULL. Valid inputs are unchanged, but Python code that relied on a list element wrapping (for example `256` or `-1` in a MIDI list) will now raise. MEM-003 turns a decode failure or missing PNG file (previously a crash, leak or garbage draw) into an exception; callers that never handled this will now see it. Q1-A02 and Q1-A01 change behaviour only when a wait fails. The Q1-A02 exit-code check now also applies to the VM Windows build.

# Q1-001 Error Handling and Robustness Audit

Status: static audit and targeted corrections. No compilation or runtime validation was performed.
Branch: `quality/error-handling` (base `f63664fa`, M1-009C).
Revision 2: scope extended to the native build sources compiled through `tulip.mk`, the existing register (MEM, CODE, AUD, LIFE) reassessed, AMY and Juno contracts verified against `amy/src/`, and Q1-A01, A02, A03, A05 and MEM-004, MEM-005, MEM-007 corrected (see §6 and §7).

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
| `tulip/windows/win_http.c` | `tulip_win_http_fetch` | all WinHTTP handles closed on every path, no defect |
| `tulip/windows/win_mphal.c` | `mp_hal_stdin_rx_chr`, atomic mutex | finding Q1-A03 |
| `tulip/windows/win_console.c` | console attach | no defect |
| `tulip/shared/amy_connector.c` (`run_amy` variants, `tulip_midi_read_short`, `tulip_midi_input_hook`, `external_map`) | start path, MIDI hook | finding Q1-A04; CODE-002 and MEM-006 reassessed (§1.2) |
| `tulip/shared/modtulip.c` (native-compiled) | `tulip_bg_scroll`, `tulip_bg_scroll_x_speed`, `tulip_sprite_bitmap`, `midi_list_to_buffer`, `tulip_midi_out`, `tulip_midi_local` | MEM-004, MEM-005, MEM-007 corrected; MEM-003, MEM-008 open |
| `tulip/shared/display.c` (native-compiled) | screenshot PNG path, scroll allocation block | MEM-001, MEM-002 corrected; MEM-006 unwinding open |
| `tulip/shared/polyfills.c` (native-compiled) | `calloc_caps`, `free_caps` | MEM-009 corrected |

### 1.2 Register reassessment (`docs/audit/FINDINGS.md`)

No new IDs are created. Status key: **Corrected** (fixed in this branch or already fixed in the tree), **Still present** (open, native-relevant), **Legacy** (only in code not built for native), **ESP32-only** (not built for native; needs the ESP32 review), **Obsolete** (code no longer exists).

| ID | Status | Evidence |
|----|--------|----------|
| MEM-001 | Corrected (pre-existing) | `display.c` screenshot path now uses `size_t` for the encoded size. |
| MEM-002 | Corrected (pre-existing) | LodePNG state cleanup on error and normal paths in `display.c`. |
| MEM-003 | Still present | `modtulip.c` `tulip_bg_png`: file size, `malloc_caps` result and `read_file` return unchecked; decode error logged, then image still used. Deferred (read_file/file_size contracts not verified). |
| MEM-004 | Corrected in `3f8f0a90` | Line index validated before indexing. |
| MEM-005 | Corrected in `15e35c70` | `sprite_bitmap` read bounds-checked against `SPRITE_RAM_BYTES`. |
| MEM-006 | Partly corrected | `external_map` NULL check present in `amy_connector.c`. `display.c` allocation unwinding still open. Deferred. |
| MEM-007 | Corrected in `17370e3c` | `midi_list_to_buffer` frees the buffer if element conversion raises. |
| MEM-008 | Still present | `size_t` narrowed to `uint16_t` at `tulip_send_midi_out`. Deferred (API limit not documented). |
| MEM-009 | Corrected or obsolete | `polyfills.c` desktop `calloc_caps` now uses `calloc(count, size)`. |
| CODE-001 | Partly corrected | Copy precedes head advance; Windows path inside the atomic section. ESP32 atomicity and the producer-side overflow head advance remain open. Deferred. |
| CODE-002 | Corrected | `tulip_midi_input_hook` rejects `len == 0 || len > MAX_MIDI_BYTES_PER_MESSAGE` before the copy. |
| CODE-003 | Still present (Medium) | `mp_sched_schedule` result ignored at `amy_connector.c` call sites. Deferred (drop policy not defined). |
| CODE-004 | Legacy | Python `tulip_queue.py`; not in native build. |
| CODE-005 | Partly corrected | Tracks MEM-006. |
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
- **Validation:** Fault injection with an invalid wait handle (see VALIDATION checklist). **NOT EXECUTED.**

### Q1-A02 — Audio thread treats wait failure as stop

- **File/function:** `tulip/windows/main.c`, `run_native_audio`, poll loop at line ~157.
- **Description:** `while (WaitForSingleObject(audio_stop_event, wait_ms) == WAIT_TIMEOUT)` exits on `WAIT_FAILED` as if the stop event had fired. The failure is silent. `tulip_win_midi_poll` is not called again, and the thread proceeds to deactivate and unload the module.
- **Trigger:** Invalid or closed `audio_stop_event`. Not normally reachable.
- **Consequence:** The module is unloaded without an error report, and the process continues running with no audio or MIDI processing. This is a silent failure.
- **Severity:** Low. **Confidence:** Confirmed (the code path exists).
- **Proposed correction:** Log the failure outside the audio callback (this is a control thread, not the RT render path), then take the normal shutdown path.
- **Decision:** **Corrected in `ff80b1c1`.** The failure is logged from the control thread (not the render callback), `audio_status` is set to `AUDIO_FAILED`, `shutdown_requested` is set, and the loop breaks into the normal deactivate, unload and `amy_stop` path. The process exits with code 1. Recovery policy: shut down (no retry, no fallback).
- **Validation:** Fault injection. **NOT EXECUTED.**

### Q1-A03 — Console stdin read collapses errors to EOF

- **File/function:** `tulip/windows/win_mphal.c`, `mp_hal_stdin_rx_chr` (lines ~255-265).
- **Description:** `ReadConsoleInput` failure is treated as EOF and returns `CHAR_CTRL_D`. `WaitForSingleObject` returning `WAIT_FAILED` is not distinguished from a timeout. It loops with `MICROPY_EVENT_POLL_HOOK`, which may spin.
- **Consequence:** A transient console error ends the REPL as if the user pressed Ctrl-D. A persistent wait failure can spin.
- **Severity:** Low. **Confidence:** Confirmed (code path). Consequence on real hardware: suspected.
- **Decision:** **Corrected in `ece303cf`.** A failed console wait (`WAIT_FAILED`) now returns `CHAR_CTRL_D`, the same value used for end of input, and logs to stderr. This is a documented policy choice: console loss ends the REPL as EOF instead of spinning. A real `ReadConsoleInput` error path is unchanged.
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

## 4. Items checked and not raised

- `native_storage_test`: `_wfopen` failure is treated as `ENOENT` based on `errno`. This may be correct, but it is not verified. Low, not raised.
- `win_midi.c` worker startup: `ok` gates session start, and failure cleans up through `stop_session`. Verified.

## 5. Summary by severity

Q1-A findings (this audit):

| Severity | Confirmed | Suspected | Not reproduced | Corrected | Deferred |
|----------|-----------|-----------|----------------|-----------|----------|
| Critical | 0 | 0 | 0 | 0 | 0 |
| High | 0 | 0 | 0 | 0 | 0 |
| Medium | 1 (Q1-A04) | 0 | 1 (Q1-A06) | 0 | 1 (Q1-A04) |
| Low | 3 (Q1-A01, A02, A03) | 0 | 1 (Q1-A05 bounds; NULL path is Low and corrected) | 4 (Q1-A01, A02, A03, A05) | 0 |

Register entries corrected in this branch (existing IDs, no new IDs): MEM-004 (High), MEM-005 (High), MEM-007 (High).

Register entries still open for native (not corrected here): MEM-003 (High, deferred), MEM-006 (High, partly corrected, deferred), CODE-001 (High, partly corrected, deferred), CODE-003 and AUD-006 (Medium, deferred), MEM-008 (Medium, deferred).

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

Not changed, with reasons:

- Q1-A04: `amy_start` is `void` (`amy.h:1373`). No local correction is possible without an upstream AMY change, and AMY must not be modified.
- Q1-A06: CORRUPT preserved (see §3).
- MEM-003, MEM-006, MEM-008, CODE-001 (ESP32 part), CODE-003: deferred. Each needs a contract or policy decision (`read_file`/`file_size` return values, allocator failure policy, API truncation policy, scheduler drop policy).
- Q1-A03 policy: a failed console wait is treated as EOF. This is a choice; alternatives are a retry (rejected: arbitrary retry) or a fatal exit (not in the REPL's current contract).

Regression risk: MEM-004, MEM-005 and MEM-007 introduce `ValueError` on inputs that previously read or wrote out of bounds. Valid inputs are unchanged. Q1-A02 changes behaviour only when `WAIT_FAILED` occurs, which the code previously treated as stop without a report.

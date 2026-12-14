# Q1-001 Error Handling and Robustness Audit

Status: static audit only. No compilation or runtime validation was performed.
Branch: `quality/error-handling` (base `f63664fa`, M1-009C).

## 1. Scope

### 1.1 Reviewed (first-party, native Windows build)

The native Windows build compiles the sources listed in `tulip/windows/Makefile` (lines 83-86 and 154-161) plus the shared modules.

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
| `tulip/shared/amy_connector.c` (`run_amy` variants, `tulip_midi_read_short`) | start path | finding Q1-A04 (TULIP_DESKTOP) |

### 1.2 Reviewed by cross-reference only (existing register entries)

Already tracked in `docs/audit/FINDINGS.md` and `docs/audit/CODE_AUDIT.md`. These are not re-filed here.

- CODE-001: MIDI head race.
- CODE-002: amy_connector MIDI length overflow.
- CODE-003: ignored `mp_sched_schedule` result.
- MEM-001: display.c screenshot `uint32_t` passed as `size_t*`.
- MEM-004: modtulip line index.
- MEM-006: allocation failure unwinding in display.c and amy_connector.
- GFX-003.

### 1.3 Excluded or partially reviewed

- `lv_binding_micropython_tulip/` (759 files): vendored LVGL and binding. Third-party, excluded.
- `amy/` and `micropython/` submodules: not initialized in this checkout. AMY headers (`amy.h`, `MAX_VOICES_PER_INSTRUMENT`, `osc_to_voice`, `AMY_OSCS`, `TULIP_JUNO_VOICES`) are unavailable, so any finding that depends on them is marked suspected.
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
- **Decision:** **Deferred.** Recovery policy is unclear. Documenting instead of inventing one.
- **Validation:** Fault injection with an invalid wait handle (see VALIDATION checklist). **NOT EXECUTED.**

### Q1-A02 — Audio thread treats wait failure as stop

- **File/function:** `tulip/windows/main.c`, `run_native_audio`, poll loop at line ~157.
- **Description:** `while (WaitForSingleObject(audio_stop_event, wait_ms) == WAIT_TIMEOUT)` exits on `WAIT_FAILED` as if the stop event had fired. The failure is silent. `tulip_win_midi_poll` is not called again, and the thread proceeds to deactivate and unload the module.
- **Trigger:** Invalid or closed `audio_stop_event`. Not normally reachable.
- **Consequence:** The module is unloaded without an error report, and the process continues running with no audio or MIDI processing. This is a silent failure.
- **Severity:** Low. **Confidence:** Confirmed (the code path exists).
- **Proposed correction:** Log the failure outside the audio callback (this is a control thread, not the RT render path), then take the normal shutdown path.
- **Decision:** **Deferred.** The correct response (log only, or request shutdown) is a policy choice. It is also a native-architecture item.
- **Validation:** Fault injection. **NOT EXECUTED.**

### Q1-A03 — Console stdin read collapses errors to EOF

- **File/function:** `tulip/windows/win_mphal.c`, `mp_hal_stdin_rx_chr` (lines ~255-265).
- **Description:** `ReadConsoleInput` failure is treated as EOF and returns `CHAR_CTRL_D`. `WaitForSingleObject` returning `WAIT_FAILED` is not distinguished from a timeout. It loops with `MICROPY_EVENT_POLL_HOOK`, which may spin.
- **Consequence:** A transient console error ends the REPL as if the user pressed Ctrl-D. A persistent wait failure can spin.
- **Severity:** Low. **Confidence:** Confirmed (code path). Consequence on real hardware: suspected.
- **Decision:** **Deferred.** The intended EOF behaviour on console loss is undocumented.
- **Validation:** Run the console REPL with the console handle closed. **NOT EXECUTED.**

### Q1-A04 — TULIP_DESKTOP `run_amy` cannot report AMY start failure

- **File/function:** `tulip/shared/amy_connector.c`, `run_amy` (TULIP_DESKTOP variant, lines ~560-700).
- **Description:** The variant is `void` and calls `amy_start` without checking a status.
- **Consequence:** If AMY fails to start, native startup continues as if it succeeded. Failure is silent.
- **Severity:** Medium (incorrect error propagation). **Confidence:** Suspected. Whether `amy_start` returns a status depends on the AMY API, which is in the uninitialized submodule.
- **Decision:** **Deferred.** Cannot be verified statically. Changing the signature would change an API contract.
- **Validation:** Check the AMY `amy_start` signature with the submodule initialized, then reproduce a failing start. **NOT EXECUTED.**

### Q1-A05 — Juno voice array bounds depend on unverified macros

- **File/function:** `tulip/windows/juno_module.c`, `juno_has_voices`, lines 13-23.
- **Description:** `instrument_get_num_voices(channel, voices)` writes into `uint16_t voices[MAX_VOICES_PER_INSTRUMENT]`. The loop then reads `TULIP_JUNO_VOICES` entries. `osc_to_voice[AMY_OSCS]` is read up to `AMY_OSCS`.
- **Consequence if `TULIP_JUNO_VOICES > MAX_VOICES_PER_INSTRUMENT`:** Out-of-bounds read and write on the stack.
- **Severity:** High if confirmed. **Confidence:** Suspected. `TULIP_JUNO_VOICES` is not defined anywhere in the available tree.
- **Decision:** **Deferred.** Not changed. A static compile-time check added without the AMY headers would be speculative. Confirm once the AMY submodule is available.
- **Validation:** Inspect `MAX_VOICES_PER_INSTRUMENT` and `TULIP_JUNO_VOICES` with AMY present, then build with `-Werror=array-bounds` on the native target. **NOT EXECUTED.**

### Q1-A06 — Module state machine: CORRUPT is terminal; failed activate has no defined recovery

- **File/function:** `tulip/shared/modula/module.c`, `require_phase`, `check_guards`, `modula_module_activate`.
- **Description:** `check_guards` moves the slot to CORRUPT, and there is no reset path. If `activate` fails after partial work, the state is not rolled back. The caller's recovery is not defined.
- **Consequence:** After a guard violation, the module cannot be reloaded without restarting the process. A partial activate may leave the instrument registered.
- **Severity:** Medium (incorrect recovery). **Confidence:** Confirmed as a design gap. Practical impact: suspected.
- **Decision:** **Deferred.** Architectural. Changing the recovery policy would change the module lifecycle contract. It is also part of the native-architecture migration, which this task must not interfere with.
- **Validation:** Lifecycle tests with a failing `activate`. **NOT EXECUTED.**

## 4. Items checked and not raised

- `native_storage_test`: `_wfopen` failure is treated as `ENOENT` based on `errno`. This may be correct, but it is not verified. Low, not raised.
- `win_midi.c` worker startup: `ok` gates session start, and failure cleans up through `stop_session`. Verified.

## 5. Summary by severity

| Severity | Confirmed | Suspected | Corrected | Deferred |
|----------|-----------|-----------|-----------|----------|
| Critical | 0 | 0 | 0 | 0 |
| High | 0 | 1 (Q1-A05) | 0 | 1 |
| Medium | 1 design (Q1-A06) | 1 (Q1-A04) | 0 | 2 |
| Low | 3 (Q1-A01, A02, A03) | 0 | 0 | 3 |

Overlaps with the existing register (§1.2) are not counted here.

## 6. Code corrections

No source code was changed. Every confirmed finding is either architecturally significant (Q1-A06), depends on unavailable AMY headers (Q1-A04, Q1-A05), or requires a recovery policy that the brief says must be documented, not invented (Q1-A01, Q1-A02, Q1-A03). The brief allows deferral in these cases.

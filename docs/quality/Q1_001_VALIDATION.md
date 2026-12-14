# Q1-001 Validation Checklist

Purpose: for the engineer who runs the build and functional validation for `quality/error-handling`.

Status key: **NOT EXECUTED** = not run in the static-review pass. No item below has been executed.

Record for each run: Git SHA, dirty state (`git status --short`), target, toolchain, and result.

## 1. Builds

- [ ] Standard Windows Debug build (`tulip/windows/Makefile`, documented Windows build script, no WSL). **NOT EXECUTED**
- [ ] Standard Windows Release build. **NOT EXECUTED**
- [ ] Native Windows Debug build (`MODULA_NATIVE_LVGL=1`, `native.mk`). **NOT EXECUTED**
- [ ] Native Windows Release build (`MODULA_NATIVE_LVGL=1`). **NOT EXECUTED**
- [ ] ESP32-S3 firmware build (documented ESP-IDF path). **NOT EXECUTED**
- [ ] Warning check on the native build for `array-bounds` and `unused-result` (relevant to Q1-A05 and Q1-A01). **NOT EXECUTED**
- [ ] Confirm `TULIP_JUNO_VOICES <= MAX_VOICES_PER_INSTRUMENT` and `AMY_OSCS` sizing (Q1-A05). Static check done in revision 2: 6 <= 32. Re-confirm in the build. **NOT EXECUTED** (build confirmation)
- [ ] Compile the native Windows target with the commits listed in Q1_001_RESULTS §6 (`win_midi.c`, `main.c`, `win_mphal.c`, `juno_module.c`, `modtulip.c`). Confirm no new warnings, especially `unused` or `array-bounds`. **NOT EXECUTED**
- [ ] Compile `modtulip.c` for ESP32-S3 (it is shared). Confirm `py/nlr.h` resolves through the existing includes and the `midi_list_to_buffer` helper compiles. **NOT EXECUTED**

## 2. Smoke and regression

- [ ] Existing native smoke test: window opens, LVGL renders, shutdown returns cleanly. **NOT EXECUTED**
- [ ] Existing regression suite, if present for the native port. **NOT EXECUTED**
- [ ] Native startup with `-c` command execution (`win_exec_cmd` path). **NOT EXECUTED**

## 3. Initialization and shutdown

- [ ] Cold start followed by clean shutdown (`SetEvent`, `pthread_join`, `win_midi_stop`, `lv_deinit`). **NOT EXECUTED**
- [ ] Repeated start and stop cycles, with no handle or thread leak (check with Process Explorer or Windows handle count). **NOT EXECUTED**
- [ ] Shutdown while the audio thread is inside `run_native_audio` poll loop. **NOT EXECUTED**
- [ ] Start with AMY failing to start, to observe Q1-A04 behaviour. **NOT EXECUTED**
- [ ] Module activate failure, then module unload, to observe Q1-A06 behaviour. **NOT EXECUTED**

## 4. Storage failure

- [ ] Data directory not writable: native storage self-test reports failure and does not crash. **NOT EXECUTED**
- [ ] Data directory missing: directory creation path. **NOT EXECUTED**
- [ ] Storage self-test with file-not-found, confirming the `ENOENT` inference in `native_storage_test`. **NOT EXECUTED**

## 5. MIDI error handling

- [ ] Invalid MIDI status bytes (data byte as status, sysex, undefined status): rejected by `valid()`, `output_dropped` or equivalent counter increments. **NOT EXECUTED**
- [ ] Messages with length not matching `short_length(status)`: rejected. **NOT EXECUTED**
- [ ] NULL pointer or zero-length send through `win_midi_send`: rejected, no crash. **NOT EXECUTED**
- [ ] Input device unplugged mid-session: notes released via `tulip_win_midi_release_notes`. **NOT EXECUTED**
- [ ] Output device unavailable: `midiOutOpen` failure, session not marked active. **NOT EXECUTED**
- [ ] MIDI burst exceeding queue capacity (256 entries): drops counted, no deadlock. **NOT EXECUTED**

## 6. Audio real-time regression

- [ ] Audio render callback never takes `tulip_win_amy_control_lock` (code-review check against `amy_connector.c`). **NOT EXECUTED**
- [ ] Audio underrun or glitch measurement under sustained MIDI input, before and after the branch. **NOT EXECUTED**
- [ ] No allocation, logging, or blocking call added on the render path (diff review). **NOT EXECUTED**

## 7. Finding-specific fault injection

- [ ] **Q1-A01:** Force `MsgWaitForMultipleObjectsEx` to return `WAIT_FAILED` (for example, pass an invalid handle in a test harness). Confirm the MIDI worker exits, logs once, and cleans up without CPU spin. **NOT EXECUTED**
- [ ] **Q1-A02:** Close or invalidate `audio_stop_event` during run. Confirm the log message, shutdown, and exit code 1. **NOT EXECUTED**
- [ ] **Q1-A03:** Force `WaitForSingleObject(std_in, 20)` to fail (invalid handle in a test harness). Confirm the REPL ends as EOF and does not spin. **NOT EXECUTED**
- [ ] **Q1-A04:** Confirm AMY `amy_start` is `void` in the pinned revision (static check done). No runtime test is possible without an upstream change. **NOT EXECUTED**
- [ ] **Q1-A05:** Call `juno_has_voices` before patch init (`osc_to_voice == NULL`) and confirm it returns false without a crash. Use AddressSanitizer on a debug build if available. **NOT EXECUTED**
- [ ] **Q1-A06:** Trigger a guard violation (`check_guards`), then attempt load and activate again. Confirm CORRUPT is terminal. **NOT EXECUTED**
- [ ] **MEM-004:** From the REPL call `tulip.bg_scroll(-1, ...)` and `tulip.bg_scroll(V_RES, ...)`. Confirm `ValueError` and no crash. Repeat with valid lines (0 and V_RES-1) and confirm normal scrolling. **NOT EXECUTED**
- [ ] **MEM-005:** Call `sprite_bitmap` with `mem_pos` negative, `mem_pos + length > SPRITE_RAM_BYTES`, and `length` huge. Confirm `ValueError`. Confirm an in-range read returns the expected bytes. **NOT EXECUTED**
- [ ] **MEM-007:** Call `midi_out` and `midi_local` with a list containing a non-integer element (for example, a string) repeatedly (for example, 10,000 times). Confirm `TypeError` or `ValueError` each time, and that heap use does not grow (check `gc.mem_free()` before and after). **NOT EXECUTED**

## 8. Overlapping existing findings

These are tracked in `docs/audit/`. Validation is owned by those entries, not this checklist:

- [ ] CODE-001, CODE-002, CODE-003, MEM-001, MEM-004, MEM-006, GFX-003. **NOT EXECUTED** (for this pass)

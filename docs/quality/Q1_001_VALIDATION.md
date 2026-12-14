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
- [ ] Compile the native Windows target with the commits listed in Q1_001_RESULTS §6 (`win_midi.c`, `main.c`, `win_mphal.c`, `win_http.c`, `juno_module.c`, `modtulip.c`). Confirm no new warnings, especially `unused` or `array-bounds`. **NOT EXECUTED**
- [ ] Compile `modtulip.c` for ESP32-S3 and the VM Windows build (it is shared). Confirm `py/nlr.h` resolves through the existing includes, that `UINT16_MAX`, `MP_ENOENT`, `MP_EIO` and `AMY_OSCS` are visible, and that `midi_list_to_buffer`, `midi_length_checked`, `read_png_file` and `tulip_amy_set_external_channel` compile without new warnings. **NOT EXECUTED**
- [ ] Compile `modtulip.c`, `display.c`, `amy_connector.c`, `tsequencer.c` for ESP32-S3 (Tulip and AMYboard), the VM Windows build, the native LVGL build (`MODULA_NATIVE_LVGL=1`), the VCV build and the web build. Confirm no new warnings and that these resolve: `__atomic_load_n`/`__atomic_store_n`/`__atomic_compare_exchange_n` on `mp_obj_t` array elements, `MP_OBJ_NULL`, `tsequencer_defer/add/remove`, `sequencer_retired` root pointer registration, `static inline cv_osc_channel`, the function-local static `vcv_sysex_storage`, `UINT16_MAX`, `MP_ENOENT`, `MP_EIO`, `LodePNGState`/`lodepng_inspect`, `vstr_init_len`, `mp_obj_new_bytes_from_vstr`, `__atomic_compare_exchange_n`, `TULIP_CV_CHANNELS`, `external_map_len` (declared in `amy_connector.h`), `MAX_CV_SYNTHS` (defined identically in the header and in `amy_connector.c`), and `MICROPY_BEGIN_ATOMIC_SECTION` on every port that builds `amy_connector.c`. **NOT EXECUTED**
- [ ] Run the bundled Python graphics and sprite examples (`tulip/fs/tulip/ex`, `tulip_graphics.py` sprites, `bunny_bounce`, `planet_boing`) on a VM build and confirm they still run, since several calls now raise instead of silently skipping. **NOT EXECUTED**
- [ ] Compile `main.c` in both the VM and `MODULA_NATIVE_LVGL` configurations (the `AUDIO_FAILED` exit-code check moved outside the `#ifdef`; `play_test_notes` now returns `bool`). **NOT EXECUTED**
- [ ] Compile `modtulip.c` for the AMYboard hardware, AMYboard web and AMYboard VCV configurations (`MP_ARRAY_SIZE` applied to `extern float cv_local_value[2]` and to the local arrays, the `size_t`/`mp_int_t` comparisons in `tulip_tfb_str`), and for the Tulip configurations where `TFB_ROWS`/`TFB_COLS` come from `display.h`. Confirm no new warnings. **NOT EXECUTED**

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
- [ ] **MEM-007:** Call `midi_out` and `midi_local` with a list containing a non-integer element (for example, a string) repeatedly (for example, 10,000 times). Confirm `TypeError` or `ValueError` each time, and that heap use does not grow (check `gc.mem_free()` before and after). Applies to the VM Windows and ESP32 builds only (the functions are excluded when `MODULA_NATIVE_LVGL` is defined). **NOT EXECUTED**
- [ ] **MEM-008:** Call `midi_out` and `midi_local` with a bytes object of 65536 and 65541 bytes: confirm `ValueError` and nothing sent (check the MIDI output monitor). Repeat with a list of that length and confirm no large allocation is attempted. Call with a list containing `256`, `-1` and `1000`: confirm `ValueError` and no leak. Confirm lists and bytes of valid size (0, 1, 3 and 16384 bytes, including a SysEx) are sent unchanged. **NOT EXECUTED**
- [ ] **MEM-003:** Call `tulip.bg_png` and `tulip.sprite_png` with: a missing filename (expect `OSError` ENOENT), a zero-byte file and a truncated PNG (expect `RuntimeError`, no crash, no drawing), a file with a corrupt palette or IDAT, a large valid PNG (confirm the single read returns the whole file on each target), and a valid PNG (expect unchanged output and the same sprite tuple). Run under a heap tracer or repeat 1,000 times and confirm no growth, including when the file read raises. Simulate `malloc_caps` returning NULL and confirm `MemoryError`. **NOT EXECUTED**
- [ ] **MEM-006:** On a hardware or VCV build, call `tulip.amy_set_external_channel` with `osc` equal to `AMY_OSCS` (expect `ValueError`), with a valid osc (expect the CV routing to work), and before `run_amy` (expect `RuntimeError`). Simulate a `display_init` allocation failure on Windows and ESP32 and confirm `display_teardown` runs and the process exits cleanly. **NOT EXECUTED**
- [ ] **MEM-001:** Take a screenshot on Windows x64 (Debug and Release) and confirm the PNG is valid and the heap does not grow over repeated screenshots. **NOT EXECUTED**
- [ ] **Q1-A07:** From Python, call the HTTP fetch with an unresolvable host and with a connection-refused port. Confirm the OSError reports a plausible WinHTTP error code and no handle leak. **NOT EXECUTED**
- [ ] **Q1-A01 / Q1-A02 / Q1-A03 diagnostics:** In each fault-injection run above, confirm the logged Windows error code is the code of the failing call (for example `ERROR_INVALID_HANDLE`, 6), not 0 or an unrelated value. **NOT EXECUTED**
- [ ] **Q1-A02 (test path):** Run `--native-midi-test` with `audio_stop_event` invalidated before and during `play_test_notes`. Confirm one log line, exit code 1, and normal deactivate, unload and `amy_stop`. **NOT EXECUTED**
- [ ] **Q1-A02 (VM build):** Confirm the VM Windows build returns exit code 1 when the audio control wait fails, and 0 otherwise. **NOT EXECUTED**
- [ ] **Q1-A01 (join):** After forcing the MIDI worker wait to fail, call `win_midi_stop` and confirm the worker thread joins, WinMM handles are closed, and a later `win_midi_start` succeeds. Confirm `driver_errors` increments and the process exit code is 1. **NOT EXECUTED**
- [ ] **MEM-006 (external_map, revision 4):** On ESP32 hardware or the VCV build: `tulip.amy_set_external_channel` with osc `-1`, `0`, `AMY_OSCS - 1`, `AMY_OSCS`, `65536`, and channel `-1`, `0`, `TULIP_CV_CHANNELS` (2 on AMYboard/VCV, 4 on Tulip CC), `TULIP_CV_CHANNELS + 1`, `256`: expect `ValueError` for out-of-range values and no change to the map. `tulip.set_cv_synth` with synth `-1`, `31`, `32`, `256`. Call `amyboard_start` twice and confirm there is no heap growth and the map is cleared. Inject an allocation failure in `run_amy` (ESP32: expect -1 and `ENOMEM`; VCV: expect the log line, synth-based CV still working, setter `RuntimeError`). Confirm CV output on each channel is unchanged for valid mappings. **NOT EXECUTED**
- [ ] **Q1-A08 (sprites):** `sprite_register` with sprite `-1`, `32`, `65536`; `mem_pos` negative, `32769`; width times height above the RAM left; exactly filling the RAM left; three arguments (expect `TypeError`); two arguments after a sprite with a large size (validated with the stored size). Confirm the sprite loop never reads outside the arrays under AddressSanitizer or a guard-page build. Re-register sprites repeatedly while visible on the ESP32 and Windows display and confirm no crash or hang. Confirm a registered 32x1024 sprite draws correctly, and measure the bounce-callback time against the pre-change build. `sprite_bitmap(bytes, mem_pos)` with an oversized buffer or position: expect `ValueError`. `sprite_move/on/off` with `65536 + n`: expect no effect on sprite `n`. **NOT EXECUTED**
- [ ] **Q1-A09 (bitmaps):** `bg_bitmap` get with `(0,0,1,1)`, `(0,0,H_RES+OFFSCREEN_X_PX,1)`, the whole background, `(10,0,65535,1)` and negative values: expect correct bytes for valid rectangles, `ValueError` otherwise, no stack growth. `bg_bitmap` set with a bytes object shorter than `w*h`: expect `ValueError`. `bg_blit` with a partly off-screen destination (expect the visible part drawn) and `y1+h > 65535` (expect `ValueError`, no hang). **NOT EXECUTED**
- [ ] **Q1-A10 (PNG limits):** a PNG whose IHDR declares 60000x60000 with a tiny body (expect `ValueError` and no large allocation); 1152x700 at (0,0) (accepted); one pixel more than the background; a sprite PNG of 32768 pixels at `mem_pos` 0 (accepted) and of 32769 pixels (expect `ValueError`); `bg_png` with `x`/`y` of `-1`, `65536`, `H_RES + OFFSCREEN_X_PX`; `sprite_png` with `mem_pos` `-1` and `32768`; confirm no heap growth over 1,000 failing calls. **NOT EXECUTED**
- [ ] **Q1-A11 (WinHTTP):** fetch a response larger than the MicroPython heap and confirm `MemoryError` and a stable process handle count; repeat 1,000 times. **NOT EXECUTED**
- [ ] **CODE-001:** sequence-tagged MIDI burst of at least 3,000 messages from the MIDI task while the VM drains slowly, on ESP32 (both cores) and Windows: confirm no duplicated, torn or out-of-order surviving messages and no deadlock; measure interrupt latency while the section is held. **NOT EXECUTED**
- [ ] **EXC-006:** saturate the scheduler queue, register `tulip.defer` calls, release the load and confirm each deferred call runs exactly once; remove a sequencer callback while ticks are running and confirm no crash. **NOT EXECUTED**
- [ ] **GFX-002 / sched_claim (revision 5):** concurrent display vsync callback, touch task and handler with a counter of queued requests: one request per claim period, none lost, the pending word returns to 0 after the handler, and a refused `mp_sched_schedule` (saturated queue) does not erase a newer claim. Confirm no FreeRTOS assertion fires from the vsync callback on ESP32. **NOT EXECUTED**
- [ ] **Q1-A12 (sequencer and defer slots):** with the AMY sequencer running at a short period on ESP32 (both cores) and Windows, call `tulip.seq_add_callback` and `seq_remove_callback(s)` in a tight loop from the VM and confirm no crash, divide fault or call with a stale slot; run under a GC stress build (collect after every allocation) while removing callbacks. Call `tulip.defer` at 32 slots in a loop and confirm each call runs once with its own argument and none receives `None`/NULL; saturate the scheduler and confirm deferred calls survive. Add with a non-integer `tick` or `period` and confirm no slot is consumed. **NOT EXECUTED**
- [ ] **MEM-006 (render hooks, revision 5):** on ESP32 AMYboard and the VCV build, toggle `set_cv_synth` and `amy_set_external_channel` from Python while a mapped oscillator renders; confirm CV2 is never written spuriously when only CV1 is mapped or cleared. Call `amyboard_start` repeatedly while rendering. **NOT EXECUTED**
- [ ] **VCV `sysex_buffer`:** in the VCV build send a SysEx message through `convert_midi_bytes_to_messages` (the `test/sysex_smoke.c` harness) after `run_amy` and after an `amy_stop`/`run_amy` cycle, with a payload of exactly `MAX_SYSEX_BYTES - 1` and one byte longer; confirm no crash and no heap error. Confirm the build links `vcvrack/src/amy_stubs.c` (no-op `stop_midi`). **NOT EXECUTED**
- [ ] **Sprite descriptors (revision 5):** register, move and clear sprites from the VM while the mouse pointer moves to the extreme right edge on ESP32; confirm the bounce callback never hangs or reads outside sprite RAM (guard-page or AddressSanitizer build on the desktop port). **NOT EXECUTED**
- [ ] **GFX-002:** concurrent display ISR and touch task claims with a counter of queued requests: confirm one request is queued per claim period. **NOT EXECUTED**
- [ ] **Q1-A13 (`tulip.tfb_str`):** with an AddressSanitizer or guard-page desktop build and on hardware: set with `(0, 0, "x")`, `(TFB_COLS-1, TFB_ROWS-1, "x")` (accepted), `(TFB_COLS-1, TFB_ROWS-1, "xy")`, `(TFB_COLS, 0, "x")`, `(0, TFB_ROWS, "x")`, `(-1, 0, "x")`, `(0, -1, "x")`, `(65536, 0, "x")`, `(0, 65536, "x")` (all but the first two raise `ValueError`, no write); a string of exactly the table size from `(0, 0)` (accepted) and one byte longer; a string longer than a row from `(0, 0)` (continues into the next row as before); a string of 65536 and 70000 bytes (raises, no hang). Get at the same positions: valid positions return the 5-tuple, invalid raise. Confirm the text grid renders unchanged for ordinary calls with format, foreground and background arguments, on each font (`tfb_font` 0, 1, 2), and on the T-Deck grid (`TFB_COLS`/`TFB_ROWS` differ). **NOT EXECUTED**
- [ ] **Q1-A14 (`tulip.cv_local`):** on AMYboard hardware, the web build and the VCV build: channel `0` and `1` with a value (override on, `cv_in` returns the value), channel `0`/`1` with no value (override off), channels `-1`, `2`, `255`, `256`, `65536` (all raise `ValueError`, arrays unchanged, checked under AddressSanitizer on the desktop-hosted VCV build); a non-numeric value on channel 0 (raises, override flag unchanged). Confirm `hwci`'s `no_cv` run, which overrides both channels, still stops the ADC traffic. **NOT EXECUTED**
- [ ] **Q1-A15 (`cv_input_hook`, `tulip.cv_in`):** web build: AMY coef hook with channels 0 and 1 (unchanged) and with 2 and 65535 (returns 0, no read outside the array); a `cv_trigger` naming an out-of-range `pitch_cv` (confirm AMY's own bound, which was not verified in this audit). `tulip.cv_in` with `0`, `1`, `2`, `256`, `-1` on each of the three builds: `0` and `1` unchanged, others return `0.0`. Build with `-DAMY_MAX_CV_IN=3` and confirm channel 2 reads `0` rather than past the array. **NOT EXECUTED**
- [ ] **Outstanding concurrency concerns (restated, not resolved):** (a) toggle `tulip.cv_local` override and value from Python while the AMYboard coef hook runs on the audio thread, on dual-core ESP32 hardware, and confirm the audio thread never uses a flag with a stale value; toggle `amy_set_external_channel` and `set_cv_synth` while a mapped oscillator renders; restart `run_amy` while rendering. (b) Sequencer callback lifetime: run `seq_add_callback`/`seq_remove_callback` and `defer` loops under a build that collects on every allocation, with a short sequencer period and a hook on the other core; soft-reset the VM while the hook runs; remove and re-add into one slot while ticks fire. **NOT EXECUTED**
- [ ] **Binding sweep:** read every remaining binding in `modtulip.c` that narrows an argument before indexing or sizing (legacy drawing and text bindings in particular), and run each with out-of-range, negative and `65536 + n` arguments under AddressSanitizer on a desktop build. **NOT EXECUTED**

## 8. Overlapping existing findings

These are tracked in `docs/audit/`. Validation is owned by those entries, not this checklist:

- [ ] CODE-001, CODE-002, CODE-003, MEM-001, MEM-004, MEM-006, GFX-003. **NOT EXECUTED** (for this pass)

# Q1-002 Validation Checklist

Purpose: for the engineer who builds and tests `quality/simplification`. Every item below is **NOT EXECUTED**. No build or test was run for this branch.

Record for each run: Git SHA, dirty state (`git status --short`), target, toolchain, result. Compare against the same run on `quality/error-handling` at `93b839b7`, since the changes are meant to be behaviour preserving.

## 1. Builds

- [ ] Standard Windows Debug build (`tulip/windows/Makefile`, documented Windows build script, no WSL). Confirm no new warnings in `amy_connector.c`, `display.c`, `modtulip.c`, `main.c`. **NOT EXECUTED**
- [ ] Standard Windows Release build. **NOT EXECUTED**
- [ ] Native Windows Debug build (`MODULA_NATIVE_LVGL=1`). `display.c` and `main.c` are compiled; `amy_connector.c` and `modtulip.c` partly. **NOT EXECUTED**
- [ ] Native Windows Release build. **NOT EXECUTED**
- [ ] ESP32-S3 firmware build, Tulip (non-AMYBOARD) configuration: `amyboard_cv_write` must not be defined (`AMYBOARD` unset) and no unused-function warning may appear. **NOT EXECUTED**
- [ ] ESP32-S3 firmware build, AMYboard configuration: `amyboard_cv_write` is defined and used twice. **NOT EXECUTED**
- [ ] AMYboard VCV build (`AMYBOARD_VCV`): `cv_synth_map`, `synth_for_osc` and `MAX_CV_SYNTHS` resolve once; `vcvrack/test/*.c` still link. **NOT EXECUTED**
- [ ] Web (`__EMSCRIPTEN__`) build: `midi_send_arg` with `midi_local` and `tulip_send_midi_out` (declared in `amy_connector.h`) compiles. **NOT EXECUTED**
- [ ] Linux and macOS desktop builds, if still maintained (they compile `modtulip.c` and `display.c`). **NOT EXECUTED**

## 2. A-01 CV routing (`amy_connector.c`)

- [ ] AMYboard hardware: map an oscillator with `tulip.amy_set_external_channel(osc, 1)` and `(osc, 2)`; confirm the DAC output is identical to the baseline for both channels and a full-scale input. **NOT EXECUTED**
- [ ] AMYboard hardware: `amyboard.set_cv_out(channel, synth)` for both channels; confirm the synth-based path is unchanged. **NOT EXECUTED**
- [ ] Tulip CC hardware: per-oscillator CV on channels 1 to 4 (register and address selection unchanged). **NOT EXECUTED**
- [ ] VCV: per-oscillator and synth-based routing reach `amyboard_vcv_cv_out[0..1]`. **NOT EXECUTED**
- [ ] Render-path timing on ESP32: measure the render hook before and after; confirm no new call or delay. **NOT EXECUTED**
- [ ] Repeat the Q1-001 checks that the hooks read each mapping byte once while Python toggles the mapping (CV2 never written when only CV1 is mapped). **NOT EXECUTED**

## 3. A-02 Background bitmap code (`display.c`)

- [ ] Compare `tulip.bg_bitmap` get and set, `bg_blit` (plain and alpha), `bg_png`, `display_invert_bg`, `bg_pixel` get and set, byte for byte against the baseline over several rectangles, including partly off-screen destinations and the last row and column of the background. **NOT EXECUTED**
- [ ] Screenshot (`display_screenshot`) still produces an identical PNG. **NOT EXECUTED**
- [ ] LVGL flush (`lv_flush_cb_8b`) and the Windows native LVGL screen render unchanged. **NOT EXECUTED**

## 4. A-03 MIDI send (`modtulip.c`; VM Windows and ESP32 builds, not native LVGL)

- [ ] `tulip.midi_out` and `tulip.midi_local` with: bytes of length 0, 1, 3 and 16384 (including a SysEx); a list of valid ints; a list with an out-of-range value and a non-integer; a list or bytes of 65536 bytes. Same results as the Q1-001 validation (`ValueError` where specified, no leak over 10,000 repetitions). **NOT EXECUTED**
- [ ] MIDI out reaches the output device and MIDI local reaches AMY on each target. **NOT EXECUTED**

## 5. A-04 Windows main

- [ ] Start and clean shutdown in `--native-midi`, `--native-midi-test`, and the VM mode; exit code 0. **NOT EXECUTED**
- [ ] Force an audio start failure and an audio control wait failure; exit code 1 in both the native and VM builds (the Q1-001 behaviour). **NOT EXECUTED**

## 6. A-05 Scroll bindings

- [ ] `tulip.bg_scroll(line, ...)`, `bg_scroll_x_speed`, `bg_scroll_y_speed`, `bg_scroll_x_offset`, `bg_scroll_y_offset` with line `-1`, `0`, `V_RES - 1`, `V_RES`, `65536`: `ValueError` for the out-of-range values, normal scrolling for the valid ones, no write outside the tables under AddressSanitizer or a guard-page build. **NOT EXECUTED**
- [ ] Bundled examples that scroll the background still run. **NOT EXECUTED**

## 7. Regression suite and Q1-001 items

- [ ] Existing smoke and regression tests on each target. **NOT EXECUTED**
- [ ] Re-run the Q1-001 validation checklist items for MEM-004, MEM-007, MEM-008, MEM-006 and Q1-A08/A09, since A-01, A-03 and A-05 touch their code. **NOT EXECUTED**
- [ ] Concurrency items from Q1-001 (sequencer and defer slots, `sched_claim`, MIDI queue, sprite descriptors) remain **NOT EXECUTED** and are unaffected by this branch; they still need hardware runs. **NOT EXECUTED**

## 8. Findings outside this branch (for a Q1-001 follow-up)

- [ ] R-1 `tulip.tfb_str` with `x`, `y` and string lengths beyond `TFB_COLS`/`TFB_ROWS`: currently writes out of bounds; reproduce under AddressSanitizer before fixing. **NOT EXECUTED**
- [ ] R-2 and R-3 `tulip.cv_local` and `cv_in` with channel `2` and `255` on AMYboard, web and VCV builds. **NOT EXECUTED**

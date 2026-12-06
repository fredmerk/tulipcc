# Code audit

Status: planned. Prioritize audio and MIDI paths, scheduler, display, lifecycle and memory. Review bounds, integer arithmetic, error handling, allocation ownership, synchronization, ISR safety and portability. Evaluate compiler warnings, Cppcheck/clang-tidy and desktop sanitizers with documented configurations. Record false positives and coverage limitations. Do not change application code during review.

## Initial manual review — 2026-12-06
Scope: selected Tulip C/Python sources, not exhaustive; no runtime reproduction or static analyzer run. Priorities provisional.

| ID | Evidence | Risk / validation |
|---|---|---|
| CODE-001 | shared/modtulip.c:277-283 advances MIDI head before copying; shared/amy_connector.c:246-250 producer also advances head on overflow | High: possible concurrent overwrite/race. Trace producers, locks and core contexts; stress wraparound with sequence-tagged messages. |
| CODE-002 | shared/amy_connector.c:57,239-245 copies at most MAX_MIDI_BYTES_PER_MESSAGE but stores original length into uint8_t; modtulip.c:282-283 reads stored length | High: potential out-of-bounds read if oversized non-SysEx message reaches hook. Trace caller bounds and test boundary lengths on host. |
| CODE-003 | shared/amy_connector.c:67,237,254 ignores mp_sched_schedule result | Medium: dropped notification on scheduler saturation. Measure queue full events and callback recovery; distinguish notification loss from MIDI data loss. |
| CODE-004 | shared/py/tulip_queue.py:59-65 get advances head without clearing slot; deletion also leaves stale references | Medium: bounded object retention, not unbounded leak. Test object lifetime, wraparound and remove behavior. |
| CODE-005 | shared/amy_connector.c:538-539, shared/modtulip.c:314-318,337-341, shared/display.c:1166 onward | Medium pending allocator contract: local allocation checks absent at selected sites. Trace malloc_caps/calloc_caps and inject allocation failures. |

Also inspected MIDI Python callback references and GT911 source screening; no comprehensive conclusion. Existing BUILD-001 compiler warning remains separate. No code fixes or dependency changes. Next inspect allocator implementation, MIDI producer contexts, display/UI ownership and Python app lifecycle; run host tests and static analysis after tool license review.

## Graphics, LVGL and touch review — 2026-12-06
Manual source review, no runtime measurements. ESP32 GT911 task polls with 10/portTICK_PERIOD_MS delay and I2C transaction overhead; held timeout 150 ms (gt911_touchscreen.c:134-187). LVGL input timer configured to 5 ms (display.c:1125-1130), not a guaranteed service period. VSYNC calls display_frame_done_generic (esp32s3_display.c:23-29; display.c:183-203), which schedules LVGL through MicroPython. Touch edges also schedule LVGL (ui.c). LVGL partial RGB332 flush copies into scanout background (display.c:1016-1027); GDMA bounce callback composes background, text and sprites (233-285).

| ID | Evidence | Risk and validation |
|---|---|---|
| GFX-001 | modtulip.c:1190-1252 LVGL runs via MP scheduler; comments document historical saturation | High: variable GUI latency under Python load; measure enqueue-to-run, render duration and GC correlation. |
| GFX-002 | modtulip.c:1205-1210 volatile check/set without atomic claim | High conditional: concurrent VSYNC/touch producers can duplicate claims; trace cores and critical sections. |
| GFX-003 | modtulip.c:1255-1259 ignores scheduling result despite must-never-drop comment; ui.c single pending down latch, display.c:1043-1073 consumes it | High conditional: lost Python edge callbacks or coalesced rapid taps; stress test with scheduler saturation and multiple taps. LVGL latch is separate from Python callbacks. |
| GFX-004 | display.c:183-203,233-285 and esp32s3_display.c LCD callbacks | High investigation: per-line composition and per-frame scrolling in LCD callback contexts; measure worst-case execution, deadlines and IRAM/cache safety, not just averages. |
| GFX-005 | display.c:1016-1027 writes background concurrently scanned by bounce callback | Medium: potential tearing; confirm ownership and synchronization elsewhere before asserting race. |
| GFX-006 | esp32s3_display.c:197-221 ignores notification timeout result; display.c:230-231,284-285 updates shared counters | Medium: FPS and utilization may be inaccurate; count actual VSYNC and snapshot counters safely. |

Positive design features: partial LVGL render, RGB332 storage, DMA bounce buffers, touch coordinate clamping, held timeout, down latch and coalescing of repeated scheduler requests. No evidence yet that these mechanisms cause observed latency. Proposed measurement stages: GT911 read completion, touch publication, scheduler enqueue/start, LVGL input processing, flush completion, physical display response; p50/p95/p99/max, dropped edges, queue occupancy, audio underruns, idle and stressed conditions. Compare Windows and ESP32 without treating desktop timings as hardware evidence. No code changes. Do not move LVGL to another task without resolving MicroPython callback/GC ownership and LVGL thread safety.

## AMY / FreeRTOS manual review — 2026-12-06
Pinned AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471. Reviewed src/i2s.c:290-469, 529-541, src/amy.c:152-200,248-254, src/amy.h block and task defaults, Tulip shared/amy_connector.c. Default 256 samples / 44100 Hz = 5.805 ms; actual target overrides and enabled multicore configuration not yet verified. Core 0 worker and core 1 fill task defaults. Render mutex covers execute deltas, parallel render, mix; released before I2S write. Dedicated completion semaphore avoids unrelated notification interference. Priority inheritance and overload handling are positive features.

| ID | Evidence | Risk / validation |
|---|---|---|
| AUD-001 | i2s.c:458-463 semaphore and task creation results not checked locally; amy.c:159-161 mutex creation unchecked | High conditional: failed initialization under memory pressure; inject failures and verify startup recovery. |
| AUD-002 | i2s.c:312 waits indefinitely for worker completion; amy.c:160 mutex wait indefinite | High investigation: stalled worker or long lock owner can block audio; trace lock ordering, patch load duration and watchdog recovery. |
| AUD-003 | i2s.c:336-344,533-541 I2S calls ignore esp_err_t, check byte counts and print from audio path | Medium/high: incomplete error recovery, logging jitter; inject driver errors and count partial transfers. Byte count is not hardware underrun measurement. |
| AUD-004 | i2s.c:533 signed int32_t left shift of potentially negative sample in I2S_32BIT path | Medium conditional: undefined behavior under C language rules; verify target macro and UBSan host equivalent. |
| AUD-005 | i2s.c:419-431 overload yield when busy >= block budget and blocked <150 us | Medium investigation: tick delay may exceed block budget; measure overload recovery, DMA depth, actual tick rate and starvation. Existing mitigation is intentional, not proven defect. |
| AUD-006 | Tulip amy_connector.c:65-67 overload notification ignores scheduler return | Medium: UI notification may be lost; separate from engine recovery; overlaps CODE-003. |

Measurement plan: per-block elapsed and lock wait distributions, worker imbalance, I2S return codes/partial transfers, actual DMA underruns, task stack high-water marks, heap and overload recovery under polyphony, patch changes, MIDI bursts, UI interaction and WiFi. Verify task priorities/affinities and build macros from local compile commands before tuning. No code changes, no runtime tests, no dependency updates. Do not lower audio priority or split render lock without evidence. Existing BUILD-001 MIDI diagnostic remains open.

## Python application lifecycle and resource ownership — 2026-12-06
Manual review of shared/py/ui.py, tulip.py, midi.py, sequencer.py, synth.py, juno6.py, drums.py, voices.py and _boot.py. No runtime tests. Paths below relative to tulip/shared/py.

| ID | Evidence | Risk / validation |
|---|---|---|
| LIFE-001 | ui.py:94-95,118 creates screen and keyboard group; 188-213 and 285-290 delete children but not explicitly screen/group | High conditional native resource retention; inspect LVGL binding ownership/finalizers and keypad detachment, count native objects across cycles. |
| LIFE-002 | ui.py:188-213 invokes deactivate and quit callbacks before cleanup without finally | High: callback exception aborts subsequent cleanup; inject exceptions at each stage. |
| LIFE-003 | sequencer.py:116-129 monotonic SEQUENCE_TAG; 169-172 clear removes events but does not recycle tag; comment explicitly documents 256 default limit | High: finite tag exhaustion with repeated sequence construction in same module lifetime; verify actual config and AMY out-of-range behavior; test 300+ creations and independent sequences. |
| LIFE-004 | midi.py:284-314 global callback set; juno6.py:642-643 unregisters on quit, 663 registers | High conditional: failed/missing teardown retains callback and referenced state; test callback counts and exceptions. |
| LIFE-005 | ui.py:121 registry keyed by name, 209 deletes by name; tulip.py:344-355 reload removes sys.modules entry only | Medium: duplicate names and retained module/global references; trace launcher and import ownership before claiming leak. |
| LIFE-006 | ui.py:212 gc.collect before repl_screen.present | Medium: synchronous GC may delay UI and cannot reclaim still-rooted/native resources; measure duration and heap after quiescence. |
| LIFE-007 | midi.py:308-314 drains until empty and invokes callbacks without local exception isolation | Medium: sustained producer or failing callback can delay scheduler and other consumers; test burst load and callback failure. |
| LIFE-008 | midi.py:70-73 sets self.arpeggiator_per_channel.synth = None rather than indexed entry | Medium: apparent attribute assignment on mapping; verify mapping type and exercise removal. |

Positive: explicit app callbacks, child deletion, Juno MIDI unregister, drums clears both sequences (drums.py:267-270), synth.release sends num_voices=0 (synth.py:137-143). Background audio and inactive apps may intentionally persist; distinguish ownership from leaks. Proposed lifecycle resource registry, idempotent close and exception-safe rollback, bounded reusable tag allocation, callback ownership and generation checks; design only, no fixes. Test 1000 launch/switch/close cycles, 300+ sequence creations, duplicate app names, injected exceptions, pending callbacks and active notes. Track Python heap after GC, native heap/PSRAM largest free block, LVGL screen/group counts, callback/sequence counts, AMY voices and audio deadlines. No claim of measured leak or stability. Update central findings in later triage.

## Native memory review — 2026-12-06
Selected source review of display.c, modtulip.c and amy_connector.c. No runtime tests or allocator fault injection. Priorities provisional.

| ID | Evidence | Risk / validation |
|---|---|---|
| MEM-001 | display.c:656-659 uint32_t outsize passed as size_t* to lodepng_encode | Critical candidate on Windows x64: 8-byte output through 4-byte object; verify signature and test screenshot with ASan; use correct size_t and check write_file conversion. |
| MEM-002 | display.c:622-631 initializes LodePNGState and adds palettes; 658-667 no state cleanup | High: likely per-screenshot palette allocation retention; verify vendored LodePNG implementation and heap trace. |
| MEM-003 | modtulip.c:1017-1042,1335-1360 logs PNG decode error but proceeds to image use; file allocation/read unchecked locally | High: invalid image/dimensions, allocation failure; verify decoder contract and test malformed/truncated PNG, allocation failure, file errors. |
| MEM-004 | modtulip.c:1059 onward indexes scrolling arrays with unchecked converted line_no; display.c:1191-1194 allocates V_RES elements | High: out-of-bounds write for invalid input; validate signed input before narrowing and indexing. |
| MEM-005 | modtulip.c:1376-1378 creates bytes from sprite_ram+mem_pos with unchecked length | High: out-of-bounds read; validate against SPRITE_RAM_BYTES with overflow-safe subtraction. |
| MEM-006 | display.c:1166-1196 allocates 21 buffers then calls resets; amy_connector.c:539 external_map allocation then writes | High conditional: allocator failure contract unresolved; check wrappers, fail safely and unwind partial initialization. Persistent boot allocations are not inherently leaks. |
| MEM-007 | modtulip.c:314-319,337-342 allocates native MIDI buffer then mp_obj_get_int can raise before free_caps | High conditional: exception bypasses native cleanup; verify allocator and MicroPython exception semantics, test invalid list elements repeatedly. |
| MEM-008 | modtulip.c:303-342 size_t lengths narrowed to uint16_t at send boundary and loop | Medium: silent truncation and oversized allocation; validate API limits and element ranges before conversion. |

Additional review candidates: display.c:533-555 uses mem_pos+len bounds expression and strict less-than (overflow and exact-end behavior); screenshot region and last partial scanline bounds (611-652); verify display_stop synchronizes callbacks before shared-buffer use. Do not claim confirmed use-after-free or fragmentation. Allocator wrappers, LodePNG internals, AMY allocation lifecycle, LVGL finalizers and actual PSRAM/heap configuration remain to inspect. Measure heap_caps_get_free_size, heap_caps_get_largest_free_block, heap_caps_get_minimum_free_size separately for internal 8-bit, DMA-capable internal and PSRAM (overlapping capabilities, do not sum); heap integrity and tracing in opt-in debug build, host ASan/UBSan after tool license review. No production changes. Add malformed input, repeated screenshot, allocation failure and 1000 lifecycle cycles to regression plan.

## MIDI and Python exception follow-up
Manual review, no runtime tests. CODE-001 through CODE-004 remain open. amy_connector.c:217-254 and modtulip.c:275-283 confirm shared head modification, unchecked stored length and ignored scheduling return. MIDI-001: single SysEx buffer can overwrite unread message; verify producer contexts and consumer synchronization. MIDI-002: overflow drops oldest silently; add counters and assess note-off recovery. MIDI-003: midi.py:311-312 iterates mutable callback set; test callback self-removal. MIDI-004: midi.py:238-262 permits two-byte note-on with None velocity; verify parser reachability. EXC-001: ui.py:245-274 sets active before activation completes, no local rollback. EXC-002: deferred activation at 274 lacks local lifetime guard; inspect defer implementation. EXC-003: tulip.py:344-355 removes module before import, no rollback. EXC-004: tulip.py:358-365 bare except masks failures. EXC-005: midi.py:290-291 set.remove raises for missing callback. LIFE-002 and LIFE-007 remain open. Test overflow, wraparound, callback mutation, malformed messages, injected activation/cleanup failures and close-before-deferred-activation. No production changes. Manual follow-up complete for selected paths, not exhaustive.

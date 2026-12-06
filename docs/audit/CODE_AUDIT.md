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

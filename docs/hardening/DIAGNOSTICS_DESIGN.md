# H4 — diagnostics and footprint design

Status: initial specification, no firmware instrumentation implemented. Scope: TULIP4_R11 ESP32-S3 and native Windows Desktop. Separate compile-time footprint (host-only, see [footprint history](footprint/README.md)) from runtime telemetry (opt-in). No GUI required for first phase.

## Runtime metric contract

| Group | Proposed metrics / units | Collection points and constraints |
|---|---|---|
| Time | uptime, monotonic timestamp in us | Existing clock adapter; validate wrap and target precision |
| Heap | free/minimum free/largest free block bytes by internal 8-bit, DMA, PSRAM capability; MP heap used/free | Sample in safe task; capabilities overlap, do not sum; distinguish native vs GC heap |
| Scheduler | attempts, rejected enqueue, high-water pending callbacks, enqueue-to-run latency us | Existing mp_sched_schedule call sites, actual scheduler ownership; full depth requires approved MicroPython access; unavailable metrics explicit |
| MIDI | messages received/delivered, overwritten/dropped, queue high-water, SysEx ownership | amy_connector.c and modtulip.c; trace producer/consumer first; distinguish notification from data loss |
| Display/touch | real VSYNC count, flush time, touch publication-to-visible latency | display.c, esp32s3_display.c, gt911_touchscreen.c; physical latency requires hardware evidence |
| Audio | actual block budget us, render/lock timing, missed deadlines, I2S errors and partial writes | AMY pinned paths subject to separate approval; actual DMA underruns only if observable; do not infer from error counts |
| Lifecycle | app opens/closes, outstanding screen/group/callback/sequence resources, GC pause us | UI/lifecycle hooks; count resources with known ownership only |
| Stack/CPU | stack high-water bytes (convert verified API units), per-core/task utilization | FreeRTOS runtime stats when supported; desktop analog distinct |

## Implementation proposal

D0 host ledger (initial script and historical baseline in footprint/). D1 inspect existing counters and clocks; define a versioned snapshot with metric validity, units, target, diagnostic mode, uptime and collection interval. D2 opt-in compile switch (name proposed TULIP_DIAGNOSTICS, disabled by default); fixed-size counters, no dynamic allocation in ISR or render path, no synchronous logs, no new blocking locks. Inspect actual writer contexts before choosing per-producer counters, atomic operations or critical sections; verify lock-free/ISR suitability, overflow behavior and snapshot consistency, no data races. Use low-frequency task-context snapshots; no reset of live counters by default, compute deltas with overflow/epoch handling. D3 expose read-only task-context API from MicroPython and local JSON export. D4 test measurement accuracy, disabled build equivalence, memory/CPU/latency overhead and workload repeatability before integration. A GUI is optional after validation.

## Acceptance and evidence

- Capture compile footprint for diagnostics off/on separately and record static section changes. Disabled build must not retain unused instrumentation state/code; verify map and actual binary metrics, not just macro setting.
- Validate counters under synthetic controlled workloads with known event counts and errors. Missing support must be explicit, not zero. Check concurrent snapshots and wraparound.
- Measure timing overhead and audio/touch distributions against baseline with fixed workload. Set numeric CPU/RAM budget only after initial measurements; no arbitrary promise of zero runtime overhead.
- Retain real measurements at each integrated milestone, with exact revision, build profile, test seed, hardware, duration and evidence. Follow TEST_PLAN.md, PERFORMANCE_BASELINE.md and AGENTS.md. No dependency or production changes implied by this design.

## D1 follow-up

See [source map and proposed snapshot contract](DIAGNOSTICS_CONTRACT.md). Reuse verified existing counters where safe; actual context, synchronization, disabled-build equivalence and measurement overhead still need implementation and tests. [Local queue](LOCAL_VALIDATION.md) records target prerequisites.

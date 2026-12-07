# H4 D1 — source map and snapshot contract

Status: source review and interface design only. No instrumentation installed. Reference tulip-hardening 150cb8c9cb3b002fd27590cde87c798039484b0e, unchanged production source. Review exact call-site context before implementing; findings below refine existing audit concerns, do not claim new runtime failures.

## Reuse and limitations

| Source | Current capability | Decision |
|---|---|---|
| shared/polyfills.c:79–101 | 64-bit monotonic microseconds / milliseconds, esp_timer on device, desktop lazy static base_us | Reuse after checking desktop initialization/thread ownership and ISR safety; no clock changes in H4 D1 |
| shared/display.c:20,201,234,284,1205 | vsync_count, bounce duration and counters | Treat existing counters as legacy; initialization/reset and cross-context read/write need review; count actual VSYNC callbacks, not display loop iterations |
| esp32s3/esp32s3_display.c:23–29,197–221 | LCD ISR notification and FPS based on notification wait loop | Distinguish timeout from frame; GFX-006 already covers inaccurate accounting; no unreviewed reads from callback context |
| esp32s3/main.c:140–210 | compute_cpu_usage uses task runtime stats, temporary allocation and named task mapping | Task-context only. Existing function allocates and has fixed-name mapping/denominator concerns; do not call it from render/ISR or treat desktop stub as real CPU data |
| shared/amy_connector.c:67,237,254,434; shared/tsequencer.c:24,33 | scheduler enqueue call sites | Count actual attempts/rejects at reviewed call sites, keep origin categories separate. No claim of global scheduler coverage or queue depth without MP instrumentation approval |
| shared/modtulip.c:1244,1251,1258,1265 | LVGL/frame/touch scheduling and some pending flag recovery | Distinguish deliberate coalescing from rejection; do not count already-pending as scheduler failure |
| shared/amy_connector.c:36,59–60,236–254; shared/modtulip.c:277–294 | native MIDI ring and single SysEx buffer | Coordinate metrics with H2 ownership fix. Do not sample unsynchronized head/tail as a reliable gauge; separate normal messages, SysEx, overwrite, delivery and notification |
| shared/py/ui.py:212 | explicit GC on close | Measure this path first, distinguish explicit close GC from all VM GC pauses |
| ESP-IDF and MP heap APIs | existing runtime allocator statistics | Collect at safe low-frequency task context; verify units and capability overlap |
| pinned AMY i2s.c | render timing and I2S paths | Source/design only pending separate approval for submodule changes; do not manufacture DMA underrun numbers |

## Proposed v1 interface (not implemented)

One read-only task-context snapshot API, e.g. tulip.diagnostics_snapshot(), with version, boot/session identity, monotonically increasing sample sequence, monotonic timestamp_us, interval_us and target/build/diagnostics metadata. Return only supported metric values, plus explicit unavailable reason for others. A zero value means a measured zero, not unsupported. No polling in ISR/render callbacks. Serialize Python dictionary/JSON outside critical sections; do not claim this is allocation-free. Host exports record build revision, profile, workload and exact diagnostic mode.

Keep target-local native snapshot representation separate from serialization. Suggested fixed fields: uint32_t version, validity bitmask words, uint64_t session/timestamp_us (read only after safe publication), uint32_t cumulative event counters and high-water gauges; define byte units for memory and microseconds for durations. Do not export raw C struct binary across platforms (padding/endianness). No assumption that 64-bit atomics are lock-free on ESP32-S3. Native field types and exact storage budget remain subject to compiler and execution-context validation.

Metric definitions: scheduler_attempt_total / scheduler_reject_total per reviewed origin; scheduler_coalesced_total distinct; midi_rx_total / midi_delivered_total / midi_overwrite_total distinct; vsync_total actual callback count; heap_free_bytes / heap_min_free_bytes / heap_largest_block_bytes per capability; MP used/free bytes; explicit_gc_duration_us; audio deadline and error metrics only if observable. Runtime sample counters not equivalent to compile footprint.

## Synchronization and cost

Before adding hooks, map all writers, task cores, callback/ISR contexts and read paths. Prefer producer-owned bounded counters with safe publication; if multiple writers, require a proven appropriate primitive and lock-free/ISR guarantee on actual build, or defer the metric. Volatile is not synchronization. No invented C atomic support or blanket critical section. No per-event allocations, logging, UI updates, blocking operations or unbounded retry in audio/ISR. Snapshot consistency per group must be explicit, not falsely globally atomic. Counter wrap: unsigned modulo difference only within same session/epoch with at most one wrap guaranteed by rate/interval; otherwise invalid interval. Never clear live counters just to get a delta. Gauges sampled in task context, validity and age explicit. Measure actual overhead; disabled instrumentation must compile out. Keep one stable sampling configuration across comparisons.

## Order and next deliverables

D1 source map and interface contract here; D2 standalone native counter/snapshot prototype and host tests after choosing proven writer model; D3 platform-specific integration behind default-off compile switch, target validation required; D4 MicroPython snapshot/export, then optional UI. Defer metrics needing unavailable ownership/config proof, especially global MP scheduler and AMY internals. No change to production source in this step. Local validation queue: LOCAL_VALIDATION.md. Tests for wrap, session reset, missing values, contention, counter accuracy, disabled build equivalence and overhead to be implemented with native prototype.

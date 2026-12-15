# Performance baseline

Status: no measurements recorded. Proposed tests (targets subject to review): 72-hour soak, 100 boots, 1000 application transitions, heap trend, audio underruns, MIDI loss, touch-to-visible-response p50/p95/p99 (provisional p95 target 50 ms), scheduler queue occupancy and callback delay. Define nominal workload, measurement method, clock, board, firmware hash, desktop configuration and instrumentation overhead before testing. Record raw logs and distinguish desktop from hardware results. Zero observed errors is not proof of absence.

## P1-001 display feasibility

The source study (`b5d4e985`, baseline `36514384`) used code, configuration and
calculations only. It produced no hardware measurements or implementation.
The Tulip4 R11 RGB path already uses RGB332 end to end and GDMA with two
internal bounce buffers. The LCD interrupt composes each band from PSRAM
background and text data and internal sprite RAM. PSRAM contention is a
plausible cost, and long callbacks can reduce audio headroom.

The study's estimates assume a 28 MHz pixel clock and 1280 × 645 total
timing. They give roughly 34 frames/s, 50 callbacks per frame with 12 rows per
callback, 440 µs of active pixel time per band and a 590 µs frame-averaged
callback interval. Background copies alone are estimated at about 21 MB/s of
PSRAM reads, with up to another 21 MB/s for full text coverage. The actual
callback deadlines, maximum execution time and effective PSRAM bandwidth
remain unmeasured. The T-Deck estimate of 15.4 ms of SPI wire time per frame
assumes 320 × 240 RGB565 pixels at 80 MHz and excludes overhead.

The study found insufficient evidence to justify an optimization. The
proposed baseline measures callback maxima and distributions, effective PSRAM
bandwidth under contention, and display jitter and audio underruns together
on ESP32-S3. Existing mean-only counters and SDL timings cannot establish
hardware headroom. LVGL render-band placement and size are the first
candidates if measurements identify a bottleneck. PIE use in the interrupt
requires verification of ESP-IDF context safety and row alignment. Enabling
bounce-cache invalidation carries a concurrent-writer risk.

Compared with `main` at `d73d2895`, the only source-specific commits after
excluding `df47e218` and `2eea2a17` were the study (`b5d4e985`) and the
handover (`7ad3f082)). The inherited `modtulip.c` corrections for display
bounds, MIDI and CV handling, scheduler claims and deferred calls are covered
by the Q1 integration. The periodic sequencer lifetime issue remains tracked
in the [findings register](FINDINGS.md#q1-error-handling-integration).

The verified local bundle `.idf/p1-001/display-feasibility.bundle` preserves
both original commits and their documents. Its base `36514384` is reachable
from `archive/quality-error-handling`. The branch can be retired after review.

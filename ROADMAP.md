# Modula roadmap

One product, one permanent branch (main), short-lived task branches and reviewed merges. Windows native first; ESP32-S3 is the hardware target. Small, testable changes. Preserve audit evidence and all license obligations.

## M0 — Windows foundation (accepted 2026-12-11)

Native Windows build, simulator, audio/MIDI/UI smoke tests and revision identification. [Results](docs/M0_RESULTS.md) and [contributor setup](docs/WINDOWS.md). Windows engineering acceptance passed with KeyStep input and Discrete 4 playback; ESP32-S3 build passed. Baseline tag `tulip-windows-baseline` remains pending explicit approval.

## M1 — Native migration (current)

- Completed steps recorded: [M1-001 runtime C compilation removal](docs/M1_001_RESULTS.md), [M1-002 application trimming](docs/M1_002_RESULTS.md), [M1-003 ULab removal](docs/M1_003_RESULTS.md).
- [M1-004A dependency audit](docs/audit/M1_004A_ARCHITECTURE.md) records the Windows and ESP32-S3 lifecycle and dependency evidence.
- [M1-005 native audio and MIDI results](docs/M1_005_RESULTS.md) records native instrument startup, MIDI delivery, and playback validation.
- [M1-006 native LVGL results](docs/M1_006_RESULTS.md) records Windows widget rendering, mouse-controlled AMY volume, and shutdown during native MIDI playback. The Python simulator smoke tests and `TULIP4_R11` firmware build passed.
- [M1-007 native storage and boot results](docs/M1_007_RESULTS.md) records native Windows data directory initialization, storage regression coverage, and the deferred ESP32-S3 mount and AMY file-hook migration.
- [M1-008A native module foundation](docs/M1_008A_RESULTS.md) defines the static instrument registry and guarded state slot, with focused Windows Debug validation.
- [M1-008B single native instrument](docs/M1_008B_RESULTS.md) registers the existing Juno-6 and runs its lifecycle during Windows native startup and shutdown.
- [M1-008C module architecture review and final validation](docs/M1_008C_RESULTS.md) covers M1-008D, including the Windows and ESP32-S3 regression matrix. The static registry can describe multiple instruments. The initial runtime uses one registered instrument and one active instance, with instrument selection and concurrent instances deferred.
- [M1-009A residual MicroPython dependencies](docs/M1_009A_RESULTS.md) records the native Windows runtime, linker and build dependencies.
- [M1-009B native AMY and MIDI isolation](docs/M1_009B_RESULTS.md) separates the native connector and Juno from Python observers and formatting.
- [M1-009C native Windows entry point and console](docs/M1_009C_RESULTS.md) isolates console attachment and the native entry from Python HAL calls.
- [M1-009D native Windows display isolation](docs/M1_009D_RESULTS.md) removes display-mediated MicroPython headers from the native entry and isolates Python screenshot, keyboard and LVGL scheduling glue.
- [M1-010A standalone native Windows build](docs/M1_010A_RESULTS.md) separates the native C source list and Make rules from MicroPython. Fresh Debug and Release builds, native smoke tests, dependency inspection and the standard Windows Debug regression build passed.
- [M1-010B independent native Windows validation](docs/M1_010B_RESULTS.md) passed fresh Debug and Release builds with MicroPython uninitialized, dependency inspection and eight smoke executions. Four audio-dependent executions were blocked by playback device initialization.
- [M1-011A Windows legacy cleanup](docs/M1_011A_RESULTS.md) makes the standalone C build the sole Windows target, removes the obsolete Windows VM infrastructure and retires Python-only Windows tests. Native Debug, all seven smoke cases, dependency inspection and the ESP32-S3 regression build passed.
- [M1-011B shared instrument module](docs/M1_011B_RESULTS.md) moves Juno-6 into the shared native module sources. Windows Debug, all seven native smoke cases, the module foundation and MIDI queue tests, and the TULIP4_R11 firmware build passed. The three module sources compile into the ESP32-S3 main archive; native module activation and final image retention remain deferred while the existing firmware instrument initialization runs. Pending human review.
- [M1-011C ESP32-S3 native storage foundation](docs/M1_011C_RESULTS.md) reuses pinned LittleFS with version-preserving mounts, bounded native file handles and explicit failure handling. Disposable image tests passed for disk formats 2.0 and 2.1, including mount failure without writes or erases. The isolated native archive and TULIP4_R11 regression firmware built successfully. Native linkage, exclusive runtime ownership and hardware validation remain deferred. Pending human review.
- [M1-011D native ESP32 AMY file hooks](docs/M1_011D_RESULTS.md) prepares the five AMY callbacks using the existing eight native storage handles and an exclusive non-render control task. Storage and hook tests, isolated ESP32-S3 compilation and the TULIP4_R11 regression firmware passed. Native activation, file-backed PCM, transfer and dump paths remain deferred pending execution-context ownership and error recovery. Pending human review.
- [M1-011E native ESP32-S3 platform services](docs/M1_011E_RESULTS.md) prepares PSRAM/NVS/event-loop readiness, explicit service checks and OTA confirmation gated on complete native startup. All 31 mock scenarios, isolated ESP32-S3 compilation and the TULIP4_R11 regression firmware passed. Native startup and hardware OTA validation remain deferred. Pending human review.
- [M1-011F1 native ESP32-S3 LVGL foundation](docs/M1_011F1_RESULTS.md) reuses the native LVGL configuration with a PSRAM capability allocator. All 285 engine sources, the allocator and six display sources compiled without MicroPython prerequisites or runtime references. The TULIP4_R11 regression firmware built successfully. Native firmware linkage, memory and lifecycle validation, touch, UI scheduling and hardware audio/display timing remain deferred. Pending human review.
- [M1-011F2 native ESP32-S3 LVGL execution and touch](docs/M1_011F2_RESULTS.md) prepares one display-task owner with deadline/notification waits, ordered GT911 pointer samples, explicit readiness and shutdown, and a native fail-stop allocation assertion. All 13 host lifecycle/notification scenarios and the assertion test passed. Isolated ESP32-S3 compilation and the existing TULIP4_R11 firmware build passed. Native linkage, hardware startup, memory, touch and audio/display timing validation remain deferred. Pending human review.
- [M1-011G native ESP32-S3 AMY probe](docs/M1_011G_RESULTS.md) compiles the pinned AMY engine without MicroPython prerequisites or runtime references. Per-source `TULIP` definitions preserve the existing R11 memory caps, oscillator distribution and section placement. Both compilation profiles and the existing TULIP4_R11 firmware regression build passed. Native firmware linkage, host hooks and runtime hardware validation remain deferred. Pending human review.
- [M1-012A standalone native ESP32-S3 build and linkage](docs/M1_012A_RESULTS.md) links the prepared AMY, LittleFS, platform, LVGL/display, GT911 and shared instrument components in a native TULIP4_R11 image using the existing pins and hardware profile. The native image fits with 68% application partition headroom. Linker and compiler dependency inspection, the legacy firmware build and Windows native regression checks passed. Native service startup, USB host integration, hardware validation and deferred AMY file operations remain pending. Pending human review.
- [M1-012B1 platform and storage startup](docs/M1_012B1_RESULTS.md): initialize the native platform, mount both existing LittleFS volumes, report readiness and unwind partial startup failures. The native owner remains alive and the complete readiness/OTA gate stays closed. Pending human review.
- [M1-012B2 LVGL and touch activation](docs/M1_012B2_RESULTS.md): start the existing native display and GT911 tasks after platform/storage readiness, bound startup waits, report display/touch readiness and retain shared buffers until shutdown and quiescence are confirmed. Native and legacy builds and focused host lifecycle regressions passed. Pending human review; hardware validation remains in M1-012C.
- [M1-012B3 AMY, I2S and instrument activation](docs/M1_012B3_RESULTS.md): blocked by the pinned AMY ESP32-S3 initialization and shutdown contract. Allocation, I2S and render-task failures are not propagated, and teardown can release resources while the fill task is still using them. Native audio/Juno activation remains deferred until a reviewed engine lifecycle fix provides checked startup and confirmed render quiescence. Pending human review.
- [M1-012B3A checked AMY core initialization](docs/M1_012B3A_RESULTS.md) introduces a versioned build-local patch at the existing AMY pin. Checked allocation and mutex acquisition, partial cleanup, offline restart, and shared Juno six-voice allocation and rollback are validated on Windows. Pending human review.
- [M1-012B3B checked I2S startup and cooperative shutdown](docs/M1_012B3B_RESULTS.md) implements checked AMY backend acquisition, first-block submission readiness, bounded stop acknowledgements and retention after timeout using the existing two audio tasks. Concurrent host fault injection and both R11 firmware builds passed. Pinned ESP-IDF internal allocation failure paths require review and target fault validation before activation. Independent engineering review accepted on 2026-12-22 (conditional go for offline B3C-1); its findings are addressed in M1-012B3C-1a.
- [M1-012B3B1 targeted ESP-IDF I2S backports](docs/M1_012B3B1_RESULTS.md) applies the verified upstream DMA allocation and cleanup and PM lock failure corrections to a build-local v5.4.1 component. Focused host tests and the AMY backend regression suite passed. ESP32-S3 fault-injection validation is recorded in M1-012B3B2. Independent engineering review accepted on 2026-12-22.
- [M1-012B3B2 reversible hardware validation](docs/M1_012B3B2_RESULTS.md): passed on TULIP4_R11 on 2026-12-21, based on the operator report. The DMA allocation and PM lock fault cases passed and the complete flash was restored and verified. Raw evidence remains on another workstation, has not been independently inspected and is pending reconciliation.
- M1-012B3C: integrate the checked audio backend and single shared Juno-6 instrument with native startup in two stages. Keep external MIDI, file operations and OTA confirmation inactive in both. B3C is complete only after both stages.
  - M1-012B3C-1: after human review of B3B and B3B1, implement the integration offline with native audio startup disabled by default. Host tests and firmware builds only; no flashing.
    - [M1-012B3C-1a audio lifecycle review findings](docs/M1_012B3C1A_RESULTS.md) adds silent DMA output after a backend stop, bounded instrument render-lock acquisition with an ESP core pin, and a one-shot audio-task fault notification. It also prepares the bounded native audio owner service for B3C-1b, not called at startup. Backend, core, module and Windows smoke tests and both R11 firmware builds passed. Pending human review.
    - M1-012B3C-1b: connect the prepared owner service to native startup and shutdown, with native audio still disabled by default.
  - M1-012B3C-2: before enabling native audio, reconcile and review the B3B2 raw hardware evidence and pass target fault-injection validation of the backend and SDK corrections, including startup readiness, task scheduling, heap capabilities, I2S timing and acknowledged stop. Then enable audio and validate the integrated firmware on hardware. Flashing requires explicit approval.
- M1-012B4: USB and MIDI ownership. Blocked until B3C is fully validated (both B3C-1 and B3C-2).
- M1-012B5: complete startup and failure handling. Preserve service task affinities and keep AMY file operations deferred against the technical debt prerequisites.
- M1-012C: hardware validation. Flashing requires explicit approval.
- Replace Python boot, launcher and bindings progressively with native C; remove embedded MicroPython when replacements work. Host Python tools may remain.
- Retain only necessary components. Keep Windows audio, MIDI, UI and ESP32 build working at each merge.

## M2 — Simple architecture and robustness

- [M2-001A execution model](docs/architecture/EXECUTION_MODEL.md) maps Windows and ESP32-S3 contexts, queues and deadlines and proposes a minimal model with AMY and one active instrument. Analysis only.
- [M2-001B Windows MIDI baseline](docs/M2_001B_RESULTS.md) completed with synthetic RX/TX and real WinMM TX runs, queue losses, latency and polling wake counts. Control polling measured with a harness stand-in. Physical RX traffic and render deadlines remain unmeasured. Native Debug and MIDI queue tests passed.
- [M2-001C event-driven Windows MIDI RX](docs/M2_001C_RESULTS.md) completed. Shared notification and drain protocol, loss recovery, shutdown priority and failure fallback validated. Idle control wakes and synthetic RX latency decreased. Native Debug and Release, all seven smoke cases in each configuration, and MIDI queue tests passed.
- [M2-001D event-driven Windows MIDI TX](docs/M2_001D_RESULTS.md) completed. TX work notifications, bounded worker fairness, nonblocking producer contention and failure recovery validated. Idle worker wakes and real WinMM submission latency decreased. Producer notification cost measured. Native Debug and Release, all seven smoke cases in each configuration, real-port idle shutdown and MIDI queue tests passed.
- M2-001E: review lifecycle failure handling and measure UI waits before changing frame scheduling.
- M2-001F: validate ESP32-S3 MIDI ingress ownership and partial-message/loss handling before native migration.
- M2-001G: validate ESP32-S3 MIDI TX ownership, driver completion and bounded queue behavior.
- M2-001H: validate ESP32-S3 native lifecycle and UI notification integration. Measure audio and scanout on hardware before changing task placement or timing.
- Clear module ownership and one-way dependencies: applications -> services -> core/platform interfaces -> hardware implementations. No circular dependencies; keep only boundaries with a real purpose.
- Consistent error reporting, propagation and recovery; explicit resource ownership and cleanup. No blocking, allocation or logging in time-critical audio paths unless measured and justified.
- Define and measure audio deadlines, sustained throughput, MIDI queues, display responsiveness and memory budgets under representative and stress workloads. Record underruns, overruns, queue losses and worst observed times. Guarantee required throughput within a defined operating envelope; do not claim guarantees from averages alone.
- Reuse and re-triage existing audit findings for retained code. Fix relevant defects; avoid unrelated rewrites.
- [Technical debt register](docs/TECHNICAL_DEBT.md) records deferred native activation prerequisites and links the detailed milestone and audit evidence.
- Review the native MIDI CC double dispatch on channels with a mapping and no instrument. Both AMY and the connector fallback currently dispatch those mappings. [M1-009B mapping evidence](docs/M1_009B_RESULTS.md#validation)

## M3 — Measured optimization (after M1 and M2)

- MATH-001: profile retained audio and graphics code; identify expensive repeated operations, mathematical simplifications and block/SIMD candidates. Assess ESP-DSP and ESP32-S3 PIE/FPU and existing AMY/LVGL routines.
- Only implement portable primitives and target-specific variants where measured gains justify them. Preserve numeric format, precision, saturation and audio quality; validate against reference C and measure worst observed execution time. Check licenses before introducing dependencies.
- Keep this task deferred until native migration and error handling are complete. Optional accelerations do not block 1.0.0 if throughput requirements are met. Hardware-specific work requires hardware measurements.

## M4 — Modula 1.0.0 (Windows prototype)

Minimal static module API, first playable subtractive instrument, responsive UI, audio/MIDI and basic presets. Reproducible build and revision identity; no unresolved critical defects or licensing blockers affecting distribution. Human approval before setting VERSION to 1.0.0 and tagging v1.0.0. Not a claim of hardware readiness.

After Modula 1.0.0 stabilization, evaluate migration to ESP-IDF 6.1 for API and firmware compatibility, task/audio/display timing, flash and RAM consumption, and retirement of the I2S backports. Any dependency migration requires human approval after validation.

## M5 — Ambient machine

Validate ESP32-S3 hardware. Add FM, string machine, sampler, granular, MIDI controller and local web interface progressively. Common parameters and presets, slow modulation and effects; extend the module API only when required.

## Working rules

One task, one clear objective, a small change and evidence of validation. Prefer simple C and existing interfaces. No premature abstractions or optimizations. Audit and hardening documents are evidence, not competing plans. Preserve attribution, notices and dependency provenance. No automatic upstream release or deployment.

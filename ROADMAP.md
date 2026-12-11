# Modula roadmap

One permanent branch: main. Short-lived task branches, reviewed merges. No parallel Tulip product. Retain the validated original baseline as an immutable Git tag.

## M0 — Windows foundation (accepted 2026-12-11)
- Complete reproducible native Windows build and simulator integration.
- Validate startup, audio, MIDI, UI and clean shutdown; record exact toolchain and dependency revisions.
- Implement build revision identification: VERSION, Git SHA, dirty state, target and configuration.
- Tag the validated Tulip reference as tulip-windows-baseline. No Modula release yet.

M0 implementation and measured Windows results: [docs/M0_RESULTS.md](docs/M0_RESULTS.md).
Contributor setup: [docs/WINDOWS.md](docs/WINDOWS.md). Engineering acceptance
passed on the Windows simulator with KeyStep input and Discrete 4 playback.
The ESP32-S3 build passed. The baseline tag remains pending explicit approval.

## M1 — Native migration
- Reuse audit evidence; prioritize retained AMY, LVGL, drivers, memory, audio, MIDI, concurrency and license obligations.
- M1-001 removes runtime C compilation and its dedicated examples. See [the implementation record](docs/M1_001_RESULTS.md).
- M1-002 trims the bundled environment to musical apps and system tools. See [the validation record](docs/M1_002_RESULTS.md).
- M1-003 removes embedded ULab. See [the validation record](docs/M1_003_RESULTS.md).
- M1-004A evidence is available in the [retained architecture audit](docs/audit/M1_004A_ARCHITECTURE.md).
- M1-004A — Dependency audit: map actual include, compile, link, manifest and runtime dependencies of retained AMY, LVGL, platform services, Python bindings and applications on Windows and ESP32-S3. Record cycles, callbacks, shared state, ownership, initialization/teardown and execution contexts; distinguish verified evidence from hypotheses and host tools from runtime. Produce concise Markdown and a reproducible edge table or graph. No refactoring or pin changes in A; review evidence before B.
- M1-004B — Architecture and interfaces: agree on the smallest useful C boundaries, reuse existing APIs, and define ownership, real-time constraints and error conventions with M1-004D. Avoid speculative abstractions. Review design before C.
- M1-004C — Incremental decoupling: implement only justified changes, with small reversible steps and regression tests on both main targets. Lightweight dependency checks initially report warnings; document justified exceptions. Do not remove MicroPython yet.
- M1-004D — Error handling and recovery: define the convention during B, apply it throughout C, then validate systematically. Use simple explicit C status returns and cleanup paths; adapt existing library errors at boundaries rather than rewriting third-party code. Separate error code from severity. Release acquired resources in reverse order, preserve consistent state on failure, and propagate errors to an appropriate owner. Prefer local recovery or service isolation/restart; system reset only for unrecoverable unsafe states, with bounded retries and reboot-loop protection. Handle corruption without unsafe cleanup, and brownout via platform protection without unsafe flash writes. No blocking diagnostics, allocation or reset from audio callbacks/ISRs. Use a minimal diagnostic/recovery interface only if justified. Compiler/static-analysis checks should report non-blocking warnings for ignored results and resource defects; known critical defects still block engineering acceptance. Test failure injection (allocation, I/O, initialization, timeout, device failure), cleanup, partial initialization, recovery and reset policy on Windows and ESP32 where feasible; distinguish simulated from physical validation.
- M1-005 — Native launcher and minimum playable native instrument; validate replacements before removing Python.
- M1-006 — Remove MicroPython runtime after native services and launcher are validated.
- Architecture and error rules exist to reduce complexity, not introduce it. Prefer the simplest working solution; no new dependencies, frameworks or generic layers without a demonstrated need. Preserve licensing, dependency pins, VERSION and historical evidence. Review each task before merge; no tags or releases without approval.
- Progressively remove unused Python applications and bindings, then the MicroPython runtime after native replacements work. Host Python build/test utilities may remain.
- Keep each change small, reversible and validated. No requirement to preserve Tulip application compatibility.

## M2 — Modula 1.0.0
First functional native Windows prototype: responsive UI, audio, MIDI, playable initial instrument, basic presets and static modules. Reproducible build and revision identity; no unresolved critical defects or licensing blockers affecting distribution. Human approval before setting VERSION to 1.0.0 and tagging v1.0.0. Not a claim of hardware readiness.

## M3 — Ambient machine
Validate ESP32-S3 hardware; develop subtractive synthesis, FM, string machine, sampler, granular, MIDI controller and local web interface. Common parameters, presets and evolving textures.

Existing audit and hardening documents are technical evidence, not competing plans. Preserve findings and candidate patches; validate before applying. No automatic upstream release or deployment.

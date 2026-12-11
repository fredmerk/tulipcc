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
- Progressively remove unused Python applications and bindings, then the MicroPython runtime after native replacements work. Host Python build/test utilities may remain.
- Keep each change small, reversible and validated. No requirement to preserve Tulip application compatibility.

## M2 — Modula 1.0.0
First functional native Windows prototype: responsive UI, audio, MIDI, playable initial instrument, basic presets and static modules. Reproducible build and revision identity; no unresolved critical defects or licensing blockers affecting distribution. Human approval before setting VERSION to 1.0.0 and tagging v1.0.0. Not a claim of hardware readiness.

## M3 — Ambient machine
Validate ESP32-S3 hardware; develop subtractive synthesis, FM, string machine, sampler, granular, MIDI controller and local web interface. Common parameters, presets and evolving textures.

Existing audit and hardening documents are technical evidence, not competing plans. Preserve findings and candidate patches; validate before applying. No automatic upstream release or deployment.

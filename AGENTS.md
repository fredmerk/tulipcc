# Modula engineering rules

ROADMAP.md is the sole active plan. Native Windows first, ESP32-S3 hardware target. One permanent main branch, temporary task branches. No parallel legacy Tulip product. Gradually remove embedded MicroPython and TinyCC; static C plugins initially. Preserve audit evidence, exact dependency pins, attribution, notices and all applicable licenses. Review third-party provenance before introduction or distribution. No release, hardware flash, upstream deployment, dependency update or merge without explicit approval. Keep builds reproducible, report actual test results and blockers, prioritize memory safety, concurrency and audio deadlines. Record version, Git SHA, dirty state and target. Use documented Windows build scripts, no WSL or global configuration changes. Do not reset local/submodule changes. Existing historical audit and hardening plans do not override ROADMAP.md. Do not use upstream release/deployment workflows or credentials.

## Reuse first

Before developing a feature or instrument, inspect the established Modula libraries, public interfaces, architecture documents and tests. Reuse synthesis, presets, MIDI, storage, module lifecycle and parameter validation. Prefer appropriate standard C functions and bounded memory. Keep blocking I/O and unbounded allocation out of audio paths. Avoid duplicate implementations and never access private AMY structures from an instrument. Extend a shared interface only for a concrete unmet requirement and document and test the change.

Use NOJU as a reference. Each instrument defines its own musical design and layout. See the [instrument developer guide](docs/INSTRUMENTS.md).

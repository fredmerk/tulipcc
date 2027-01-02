# Modula engineering rules

ROADMAP.md is the sole active plan. TULIP4_R11 is the product and real-time reference. Native Windows x86-64 is both a supported release target and a rapid simulator. Both require acceptance. One permanent main branch, temporary task branches. No parallel legacy Tulip product. Keep native boot independent of embedded MicroPython and TinyCC. Preserve host CPython tools and static C instruments. Preserve audit evidence, exact dependency pins, attribution, notices and all applicable licenses. Review third-party provenance before introduction or distribution. No release, hardware flash, upstream deployment, dependency update or merge without explicit approval. Keep builds reproducible, report actual test results and blockers, prioritize memory safety, concurrency and audio deadlines. Record version, Git SHA, dirty state and target. Use documented Windows build scripts, no WSL or global configuration changes. Do not reset local/submodule changes. Existing historical audit and hardening plans do not override ROADMAP.md. Do not use upstream release/deployment workflows or credentials.

## Proportionate checks

Modula is a personal open source project. Scale engineering, documentation and
[license checks](docs/audit/LICENSE_POLICY.md) to actual risk and the diff.
Reuse decisions and evidence while content, version, use, scope and obligations
match. Investigate only a concrete question that can change an engineering or
redistribution decision. Distinguish gaps in records from incompatible terms or
missing permission. Keep checks simple and reproducible. Continue independent
work when a concern is isolated. Exhaustive audits, batches of issues, broad
qualification and routine rebuilds need specific justification. Obtain maintainer
agreement before any substantial new series of investigations.

## Reuse first

Before developing a feature or instrument, inspect the established Modula libraries, public interfaces, architecture documents and tests. Reuse synthesis, presets, MIDI, storage, module lifecycle and parameter validation. Prefer appropriate standard C functions and bounded memory. Keep blocking I/O and unbounded allocation out of audio paths. Avoid duplicate implementations and never access private AMY structures from an instrument. Extend a shared interface only for a concrete unmet requirement and document and test the change.

Use NOJU as a reference. Each instrument defines its own musical design and layout. See the [instrument developer guide](docs/INSTRUMENTS.md). Start independent module experiments from the [SDK and NO-TP template](instruments/README.md). Reuse the host services and keep each target build separate.

Give generic controls to Modula by default. Follow the [platform and panel ownership rules](docs/INSTRUMENTS.md#common-modula-header).

## Delivery

Use [the release contract](ROADMAP.md#release-contract-and-remaining-work) for scope and dependencies. Issues describe execution. Work on one coherent task per temporary branch from accepted main. Apply the [validation selection rule](docs/WINDOWS.md#validation-profiles) before execution. Obtain Fred's approval before extending instrument work into the platform or running Full. Explain failures, skips and unmeasured hardware paths. Stop for explicit integration approval. Flashing, runtime activation and distribution each need separate authorization.

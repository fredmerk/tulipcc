# Contributing to Modula

Follow the [roadmap](ROADMAP.md) for scope, the assigned issue for execution and [engineering rules](AGENTS.md) for review. Use one temporary branch from accepted main. Validate the relevant changes autonomously and link applicable existing evidence. Report target, version, revision, dirty state, failures, skips and outstanding physical tests. Obtain explicit approval before integration. See [validation profiles](docs/WINDOWS.md#validation-profiles) and [instrument development](docs/INSTRUMENTS.md).

## Preset contributions

Modula develops original sounds and an independent instrument identity on the
Tulip and AMY foundation. Keep upstream attribution and license notices.

For each preset, provide editable sound parameters, an original display name,
the author, the source and an explicit license permitting redistribution and
modification. Identify any samples or other third-party materials and include
permission and attribution evidence for them. Factory dumps, transcriptions
and recreated factory patches are outside the scope of the built-in bank.
Review provenance before accepting data into a distributable catalog.

Keep preset data limited to sound parameters and metadata. Runtime voice and
oscillator assignments, pointers and synchronization state belong to the
engine. The [shared per-instrument bank](docs/PRESET_001_RESULTS.md) provides 64 read-only factory slots and 64 writable user slots. Import is deferred. Keep MIDI assignments outside the sound schema.

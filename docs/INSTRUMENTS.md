# Adding a native instrument

For independent modules in #26, follow the [product SDK, template and installation workflow](../instruments/README.md). Adding a compatible package needs no host registry change. The steps below describe the static 1.0.0 reference.

Start with the [execution model](architecture/EXECUTION_MODEL.md) and [NOJU boundary](NOJU_ARCH_001_RESULTS.md). Follow the [static lifecycle and failure rules](MODULA_MODULES.md). Design for R11 timing and bounded memory using standard C and existing services. Both native targets require product acceptance. Keep musical policy in the instrument and voice allocation and all private synthesis state inside AMY.

The instrument sets the low-pass type and positive smoothing times in its static
`amy_voice_layout`. Use the same `lowpass` for the patch and live bypass. Cutoff
and Q use `filter_smooth_ms`, while other ramps use `smooth_ms`. Keep waveform
and filter wire IDs in the shared interface. `AMY_WIRE_NOISE` is for a dedicated
patch oscillator and cannot be selected by the live waveform crossfade.

1. Define stable parameter IDs, units, ranges, defaults and edit rules together. See [NOJU IDs](../tulip/shared/modula/noju_parameters.h) and [controls, noju_sound, encode and decode](../tulip/shared/modula/noju_module.c). Include hidden musical values such as base tuning. Keep transient voices and pointers out of saved data.
2. Register a unique bank identity, schema version and fixed byte size with the [preset API](../tulip/shared/modula/preset.h). Supply factory, validation and apply callbacks. Bind the platform store before activation. Follow the [save contract](PRESET_001_RESULTS.md) and [input and recovery rules](ROBUSTNESS_001_RESULTS.md). Pass NULL to preset_restore unless the schema can safely repair a local copy during startup. The library revalidates that copy before apply. For live persistence open a [preset session](PRESET_ASYNC_001_RESULTS.md) after restoration. Use cached reads and send detached jobs to the sole writer. Drain before deactivation.
3. Implement the [module lifecycle](../tulip/shared/modula/module.h). Use the [AMY voice interface](../tulip/shared/amy_voice_control.h) for open, apply, recall and close. Generate trusted patches from validated values. Preserve the single active layout and retain ownership on close failure.
4. Justify shared registry, build or engine changes and obtain Fred's agreement before implementation. Register the descriptor in the [static registry](../tulip/shared/modula/module_registry.c). Include sources in the [Windows build](../tulip/windows/Makefile) and [R11 build](../tulip/esp32s3/native.cmake). Check the explicit startup selection in [Windows main](../tulip/windows/main.c) and [R11 audio](../tulip/esp32s3/native_audio.c). Adding a registry entry alone does not activate it.
5. Route requests through the serialized [control owner example](../tulip/windows/win_noju.c). Publish acknowledged values to the UI. For affected behavior, check schema boundaries, failed edits, recovery and PCM with the [bank](../tools/test_preset.c), [core](../tools/test_amy_core.c) and [UI](../tools/test_noju_controls.c) harnesses. Select checks and reuse evidence under the [validation selection rule](WINDOWS.md#validation-profiles).

Keep slot numbers distinct from instrument IDs and labels. NOJU currently translates factory IDs 1 through 16 to slots 0 through 15. Its user IDs match slots 64 through 127. Route Program Change directly by zero-based slot through the validated bank and serialized owner. The shared view alone converts slots to 001–128 for display. Validate numeric input before subtracting one. Keep MIDI preferences separate. See the [release checks](../ROADMAP.md#playable-behavior-required-on-both-targets).

## Live recall and record evolution

See [NOJU-LIVE-001](NOJU_LIVE_001_RESULTS.md). Keep a complete validated target, including latent values, tuning and explicit topology. For a compatible two-lane voice layout, supply a startup wire patch and complete engine-unit targets to amy_voice_recall. The engine owns onset and release history. The control owner serializes slot selection and publishes acknowledged values. Keep file access outside rendering. The bank accepts a checksummed legacy record through the upgrade callback and an optional exact prefix schema through zero extension. The prefix must have its own fixed size and all appended fields must default to zero. NOJU uses v1 (52 bytes), v2 (64, including the name) and v3 (65, adding Noise). Preserve the catalog header and write new-format records only on explicit Save.

## Common Modula header

Every instrument, including one with a custom panel, uses the [platform header](../tulip/shared/modula_ui/header.c). NOJU is the visual and functional reference. The platform draws the instrument mark and provides selection from that mark in Modular, MIDI input and channel, the MIDI activity LED and its diagnostic, MASTER with its acknowledged percentage and reset, PANIC, and the common MIDI and maintenance actions. Keep these controls visible and in their reference positions. The panel owns the musical surface and the preset controls under the existing preset contract. Reserve the platform controls' space and use the host's actions for common functions.

### Header identity

For an independent package, set its display mark and accent through the [SDK build options](../instruments/README.md#build-or-update-an-instrument-independently). The Modular host uses the last two display-name characters for the suffix. The existing NOJU package invokes the same platform component through the widget table. For a static instrument, use the registry descriptor's `mark` member, following [NOJU_MARK](../tulip/shared/modula/noju_presets.h). The suffix is two uppercase ASCII letters or digits, and the accent is 24-bit RGB. Use an accent that contrasts with the warm backing after RGB332 conversion at low brightness.

NO-DX (DX7), NO-NA (string machine) and NO-55 (DR-55) illustrate naming only. The mark has no role in instrument IDs, versioning, bank paths, slot numbers or historical attribution. Keep the instrument independent of transport fences and emergency stop details.

# Adding a native instrument

## Independent instruments

Start with the smallest example that fits the instrument. Use the [Modular SDK build and installation workflow](../instruments/README.md) to package it independently for Windows x86-64 and TULIP4_R11. A compatible package needs no change to the host registry.

| Example | Use it for |
| --- | --- |
| [Template / NO-TP](../instruments/template/README.md) | A working sine voice and one parameter with Modula's default controls |
| [NOJU](../instruments/noju/README.md) | A conventional synth, shared synthesis and preset services, named sounds and MIDI |
| [NO-YU](../instruments/noyu/README.md) | Original sound design, a custom panel, XY and assignable touch controls |

1. Choose a unique package ID, a display mark and a version. Keep the ID stable through updates. Define stable one-based parameter IDs, ranges, defaults and a preset schema. Put only persistent musical values in the record. Preserve the existing slot convention and validate legacy records before applying them.
2. Implement the [module entry contract](../instruments/sdk/module_v1.h). `PROBE` declares the state size. The host owns the state storage and service tables. `START` opens resources, `DESCRIBE` and `DETAIL` supply the bank, optional panel and parameter metadata, and `STOP` releases the resources before the loader can reclaim code or state. A failed stop retains the module. `BANK` also supports maintenance with no active voice. Keep note, parameter and preset operations on the serialized control owner and use the [public services](../instruments/sdk/services.h).
3. Let the host route MIDI and own the live CC mappings. `PARAMETER` and `READ` are the entry points for typed values. For a custom panel, `take` produces requests, `apply` runs on the control owner, and `read` and `sync` publish the accepted state back to LVGL. MIDI and touch converge on the same validated sound state. Retain a local preview only while an edit is pending or a gesture owns the control.
4. Keep rendering independent of files, UI callbacks and unbounded allocation. Supply the factory records and validated capture and apply operations. The host uses the preset cache and storage worker. Close drivers and voices through their owners. Keep panel objects and callbacks under the supplied root. A borrowed pointer or callback must not outlive module activation. See the [panel contract](../instruments/sdk/panel.h) and [platform responsibilities](#common-modula-header).
5. Build each target separately and install the package through maintenance. Verify the digest from the trusted build against the instrument's display. Select checks with [the Git-based profile rule](WINDOWS.md#validation-profiles). A panel or asset change needs its own build and rendering checks. Reuse earlier sound and lifecycle evidence when those inputs match.

## Static 1.0.0 reference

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

Modula provides the common interface automatically. The [product screen](../instruments/sdk/screen.c) creates and drives the instrument mark and selector, MIDI input, channel, activity and diagnostics, MASTER with percentage and reset, PANIC, MIDI Learn and maintenance. The [preset view](../instruments/sdk/preset_view.c) supplies the drop-down, previous and next, search, revert, Save and overwrite confirmation. It sends actions to the serialized control owner. [Shared widgets and styles](../tulip/shared/modula_ui/header.c) define the typography, colors and on-screen keyboard.

An instrument supplies its identity, parameters and MIDI-assignable controls, DSP, factory records, and its own musical layout and gestures if needed. Without a panel, Modula builds the parameter controls from the existing descriptions as in [NO-TP](../instruments/template/README.md). A custom panel receives a root in 1024 × 600 screen coordinates. The host-managed viewport clips rows 0–63 for the header. Keep custom widgets in rows 64–599 and leave the common footer controls at their reference positions. Any sound-specific pop-up belongs to that root. The host owns the window stack and destroys the module subtree before unload.

The [preset cache](../tulip/shared/modula/preset.h) supplies slot availability and the existing capture and apply operations supply the musical data. Displayed slots are 001–128. Save writes 065–128, and an occupied slot requires confirmation. The NOJU and NO‑YU schema adapters use their existing names and support search and Save As. Other ABI v1 banks use numbered slots because the record is opaque to the host. A generic name field for arbitrary schemas would need an approved capability in the module contract.

Existing NOJU packages that bind the old header keep that interface when loaded. The standalone static NOJU control owner also keeps its preset workflow and uses the shared style and keyboard. New Modular examples leave the common controls to the host.

### Header identity

For an independent package, set its display mark and accent through the [SDK build options](../instruments/README.md#build-or-update-an-instrument-independently). The Modular host uses the last two display-name characters for the suffix. For a static instrument, use the registry descriptor's `mark` member, following [NOJU_MARK](../tulip/shared/modula/noju_presets.h). The suffix is two uppercase ASCII letters or digits, and the accent is 24-bit RGB. Use an accent that contrasts with the warm backing after RGB332 conversion at low brightness.

NO-DX (DX7), NO-NA (string machine) and NO-55 (DR-55) illustrate naming only. The mark has no role in instrument IDs, versioning, bank paths, slot numbers or historical attribution. Keep the instrument independent of transport fences and emergency stop details.

## Optional graphical resources

The [Modula Segment subsets](../instruments/resources/fonts/README.md) provide an optional numeric font and a short alphanumeric font. Include them only in instruments that use them. Bind the decoder through an existing `fmt_txt` font in the widget table and keep the descriptors alive with the panel. Use the regular font for missing glyphs and the platform font for the common header. Keep the font's provenance and license with the resource and limit new subsets to the labels and sizes they need.

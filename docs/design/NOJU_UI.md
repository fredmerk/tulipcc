# NOJU graphic identity

NOJU is the provisional public name of Modula's first native instrument.
This design reference covers native Windows and the ESP32-S3 TULIP4_R11
at its 1024 × 600 viewport.

## Visual principles

- Develop an original retro-computing identity. Take cues from the economy
  of Atari interfaces, Game Boy homebrew, Nintendo DS and 1980s
  instruments. Use Modula's own layout, artwork and markings.
- Use charcoal for the working surface, warm cream for labels and values,
  and amber for emphasis and active controls. Review the palette after
  RGB332 quantization. Keep text, focus, selection and control boundaries
  readable at low brightness. Give important states a visible cue in
  addition to color.
- Use fine slider tracks, slightly rounded controls and a compact layout.
  Give thin controls comfortable touch hit areas and enough spacing to
  avoid accidental adjustments to adjacent parameters. Group related
  controls by function and keep decoration to a minimum.
- Keep the current MIDI port and channel visible and configurable on
  supported routes. Show availability in the interface. R11 MIDI and USB
  activation remain subject to the existing qualification gates.

## Shared header

[MODULA-HEADER-001 preview](../MODULA_HEADER_001_RESULTS.md) supersedes the earlier header and footer mockups. Modula draws NO-JU with black family letters, a short muted separator and amber suffix on a cream tile. Preserve NOJU in the registry and sound files. Use the [descriptor fields](../INSTRUMENTS.md#header-identity) for other marks.

Keep global actions in the top 64 pixels. The disk is dim until the acknowledged sound is edited or recovered. The input name shortens with an ellipsis and the lamp opens session totals with explicit review. The arrow beside master restores volume. Separate the red PANIC button from that arrow and keep it above modal surfaces without taking keyboard focus. PANIC is silent until played again and never saves or reverts a sound.

## Rendering and interaction

- Use native LVGL widgets, styles and drawing primitives. Preserve the
  existing display architecture, RGB332 rendering and partial screen updates.
- Use simple fills, borders and geometry. Avoid full-screen bitmap
  backgrounds, sprite composition, gradients, complex shadows and
  unnecessary animations. Let parameter changes invalidate the affected
  widgets. Keep routine interaction responsive without adding work to the
  audio render path or consuming memory needed by audio.
- Review touch comfort and legibility at the native R11 viewport and check
  the same hierarchy with mouse input on Windows. Prioritize audio
  performance, memory and response time when assessing future changes.

## Live preset workflow

The [NOJU-LIVE-001 implementation](../NOJU_LIVE_001_RESULTS.md) uses one amber selector with a bold acknowledged number and name. Keep the trailing edit star and recovery indication independent of pending actions. Adjacent minus and plus move one numbered slot and wrap at 001 and 128. Keep all 128 rows, including EMPTY and INVALID. Show the selected position and EMPTY or INVALID in the header, apply original Init and preserve the startup reference. During LOADING discard repeated navigation. Return to READY on matching acknowledgement and require release before rearming. The search panel belongs to the dropdown. Keep the list scrollable during lookup. Accept decimal 1–128 including leading zeroes, match numbers exactly and names by case-insensitive substring, with Next for multiple matches. Only a confirmed selection can recall a sound. Place the disk beside plus. Revert to saved belongs to the search panel outside the 128 numbered positions. The footer only reports state. The Save overlay identifies the destination, its occupancy and name, and requires a separate overwrite action. Use the existing LVGL symbol and keyboard.

Keep all 24 controls editable. Show LPF or Bypass explicitly for each tone. Width is latent on sine and triangle. Latent changes never enable a filter, select a wave or raise the level. The curves and values follow the owner snapshot while the instrument can still be converging.

## Typography

Prefer one freely licensed font family and use a consistent hierarchy for
group labels, control labels and values. Evaluate IBM Plex Mono alongside
the approved LVGL fonts already available to the project. Compare legibility,
digit alignment and the compiled size of the required glyphs. Use only the
glyphs and sizes the interface needs. Any later font adoption requires
verification of the exact revision and license, with applicable notices and
attribution preserved.

## Architecture and reference asset

Instrument parameters must remain independent of graphical interfaces and
physical MIDI controllers. Controller profiles belong to the controller,
not the instrument. Configurable mappings between controllers and instrument
parameters belong to the control layer. Presets describe sound, not
hardware assignments.

LVGL renders the current state and uses the existing control path for changes. Reuse the
palette, typography and control treatment across future instruments through
ordinary LVGL styles as needs become clear. Preserve the existing display
and audio ownership model.

The [NOJU v2 PNG](noju-ui-v2.png) is a documentation reference for layout
and visual treatment. Its 1637 × 960 canvas is separate from the R11
viewport. Keep the PNG out of runtime assets and firmware build inputs.
The verified image bytes match both the original design commit
`17be3d93a4f6863731aea14ba89a7eea52d046a3` and preserved reference commit
`8fdf9b82c20af2509edff26e879bd6d9feca8ac8`. SHA-256
`491ddb4a0c0cf92418b38ebf4bb6e4349dd11f23a58c907234338765b46b2264`.

NOJU-UI-001 established the visual direction. The [Windows view](../../tulip/shared/modula_ui/noju_view.c) now shows acknowledged controls, edits, bank actions and recovery feedback. The [MIDI popup](../../tulip/shared/modula_ui/midi_input_view.c) distinguishes pending changes from active input. Keep future preferences separate. On R11 the validation screen still needs the playable workflow and physical touch acceptance. See [dual-target checks](../../ROADMAP.md#playable-behavior-required-on-both-targets).

The project owner approved this original Modula visual, created with ChatGPT, for redistribution under MIT and declared no third-party material. See the [owner review](https://github.com/fredmerk/tulipcc/issues/15) and [asset inventory](../audit/ASSET_INVENTORY.csv). The [previous inventory failure](../ROBUSTNESS_001_RESULTS.md#final-verification-and-acceptance) records the state before this entry was added.

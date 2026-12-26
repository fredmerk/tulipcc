# NOJU-001D1 native layout review

Modula `0.0.0-dev`, native Windows x86-64, GCC 15.2.0, dirty
`modula/noju-001d1` checkout based on accepted C4
`832eb41bf9736a692abe4ad0995e879c7bb9bfaf`.

The 1024 × 600 view places both tones on screen at once. Each has
oscillator, mix/filter and envelope groups, with all 24 controls visible.
The header reserves preset and MIDI In/channel fields and retains the
existing Windows master-volume and reset behavior. The tone controls
and their readouts are LVGL-local, including the envelope previews.
The preset and MIDI fields show layout placeholders.

The [design reference](design/NOJU_UI.md) informed the amber accents,
cream text and charcoal surface. The [C4 contract](NOJU_001C4_RESULTS.md)
informed the control ranges and initial readouts. The screen uses the
already-enabled Montserrat fonts, native LVGL sliders and dropdowns,
and LVGL lines for the envelopes. The shared view depends on LVGL only.
Windows attaches its existing master-volume callbacks outside the view.

## Windows checks

- Debug and Release built with `Build-Desktop.ps1`. Both passed five
  Windows smoke cases with two playback cases skipped because the agent
  session lacked a usable audio device. The unskipped Release run failed
  the playback pair at audio startup. C4's operator acceptance covers C4.
- A device-free probe linked each build's native LVGL objects and exercised
  the 24 tone widgets, pointer hit area, waveform dropdown, envelope
  updates and the existing master-volume and reset callbacks. Tone edits
  produced zero AMY events. A detune edit flushed 5,559 pixels through
  the existing partial-redraw path, under 1% of the viewport. The probe
  confirmed both the 1024 × 600 resolution and RGB332 color format.
- The C4 AMY/NOJU checked-core suite passed against the D1 Debug build.

The initial native-resolution Release PNG is archived as
`tulip/windows/build-standard/native/noju-001d1/noju-initial-release.png`.
It was captured from the actual RGB332 framebuffer with the production
pixel-expansion routine. Build logs, the device-free probe and its
measurements are in the same ignored build directory.

## Size relative to C4 Windows

| Measurement | C4 | D1 | Increase |
| --- | ---: | ---: | ---: |
| Debug executable | 11,036,314 B | 11,108,743 B | 72,429 B |
| Release executable | 11,617,908 B | 11,696,384 B | 78,476 B |
| Debug linked data and BSS | 47,296 B | 47,488 B | 192 B |
| Release linked data and BSS | 42,992 B | 43,184 B | 192 B |
| Live requested LVGL heap after first frame, both builds | 10,181 B | 44,148 B | 33,967 B |
| Peak requested LVGL heap through first frame, both builds | 10,867 B | 45,478 B | 34,611 B |

The probe tracked heap requests from LVGL startup through the first frame,
after allocating the existing display buffers. Both builds returned the
tracked heap to zero on LVGL teardown. These figures exclude allocator
overhead, SDL/OS allocations and audio buffers. The display buffer sizes
and RGB332 partial-render configuration are unchanged.

R11 builds and physical touch validation are deferred while the Xtensa
tooling incidents remain open. D1 uses the Windows entry point. The
existing [R11 qualification requirements](NOJU_001C4_RESULTS.md#remaining-r11-qualification)
still apply.

## Visual refinement

The operator accepted the final warm amber palette, retro typography,
refined sliders and the existing layout and ADSR representation. No
further cosmetic changes were requested. The refinement keeps
the two tone rows, all 24 controls, the envelope curves, and the preset,
MIDI and master areas. Tone slider travel increased from 91 to 98 px and
master travel from 70 to 76 px. The visible handles went from 16 to 12 px
while slider touch targets stayed 40 px high. The smaller, letter-spaced
tone identifiers use the existing Montserrat 12 font. Section and
parameter text retain their existing fonts. The right-aligned readout
column is 84 px wide to fit values such as `5000 ms`.

| Role | Requested | LVGL input | Captured RGB332 expanded to RGB |
| --- | --- | --- | --- |
| Background | `#12100E` | `#12100E` | `#000000` |
| Panels | `#302B25` | `#402B25` | `#492400` |
| Borders and inactive tracks | `#796047` | `#796047` | `#6D6D55` |
| Active controls | `#FFB65C` | `#FFB65C` | `#FFB655` |
| Primary text | `#F5D9B1` | `#F5D9B1` | `#FFDBAA` |

The exact panel input captured as olive (`#242400`). One red step in
RGB332 restores a warm brown. Solid primary text on that panel measures
about 10.4:1 contrast and solid amber on the panel about 7.9:1.

Both native Windows builds passed, and the Debug and Release RGB332
captures are pixel-identical. The updated 1024 × 600 PNG is
`tulip/windows/build-standard/native/noju-001d1/noju-refined-release.png`.
The device-free probe checked all 24 tone controls, both endpoints of
every tone slider, waveform selection, and master-volume/reset. The
tone controls emitted zero AMY events. A detune edit flushed 5,360
pixels, under 1% of the viewport. Each build passed five smoke cases
with the two device-playback cases skipped in the agent session.

| Measurement | Initial D1 | Refined D1 | Change |
| --- | ---: | ---: | ---: |
| Live requested LVGL heap after first frame, both builds | 44,148 B | 44,274 B | +126 B |
| Peak requested LVGL heap through first frame, both builds | 45,478 B | 45,598 B | +120 B |
| Debug linked data and BSS | 47,488 B | 47,488 B | 0 B |
| Release linked data and BSS | 43,184 B | 43,184 B | 0 B |
| Debug executable | 11,108,743 B | 11,108,743 B | 0 B |
| Release executable | 11,696,384 B | 11,696,896 B | +512 B |

The same heap probe measured both variants. All tracked allocations
were released at LVGL teardown.

## Final integration review

The checked AMY/NOJU core and the 15 native Windows display and shutdown
scenarios passed. The WinMM regression passed, including the isolated
failed-close retention and late-RX cases. Debug and Release captures
still match. The review found no changes to the NOJU instrument sources
or the pinned AMY checkout.

D1 is accepted for development. The operator confirmed final visual
acceptance and passed both Windows Release playback cases,
`test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note`.
The mouse case covers the relocated master-volume slider and reset button
while a note plays and closing the window during the note. The agent
session passed the five device-free cases and could not open playback.

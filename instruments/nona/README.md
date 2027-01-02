# NONA / NO-NA

Instrument preparation for [NONA-001](https://github.com/fredmerk/tulipcc/issues/58).
The [accepted panel mock-up](https://github.com/fredmerk/tulipcc/blob/2f828bc8683d0d7deedf8f1a01c96ba778adb1ba/docs/references/NO-NA-design.jpg)
is the layout reference. Use the [instrument guide](../../docs/INSTRUMENTS.md#common-modula-header)
for the header, numbered presets, MIDI, MASTER, PANIC and maintenance.

## Panel layout

| Screen area at 1024 × 600 | NONA controls |
| --- | --- |
| Left group below the header | LOWER with yellow PERC and BASS faders and red CELLO, VIOLA and VIOLIN faders |
| Centre group | UPPER with blue CELLO, VIOLA and VIOLIN faders |
| Right column | LOWER and UPPER, each with an ATTACK and a SUSTAIN knob |
| Bottom of the instrument surface, above the Modula footer | Ivory STRINGS, ACCORDION, SOLO, ORCHESTRA and ORGAN buttons, one illuminated mode indicator, and the PITCH minus and plus buttons with amber cents |

Use an anthracite face, cream labels and narrow wood-coloured edges. The
faders increase toward the top. SUSTAIN is the release time after a key is
lifted. Use Modula Segment 7 for the pitch digits and the common text font
for the sign and cents label. Keep the 64-pixel header and the footer
controls available to Modula. The playing surface has no permanent keyboard.

The [Windows LVGL preview](https://github.com/fredmerk/tulipcc/blob/bcf721b2a21c0ae81ea388d3082f0cc732915362/docs/references/NONA-Windows-layout-preview.png) shows the layout at product resolution.
Its example positions are visual references for the controls.

## Transfer gate

The laboratory has a divide-down and ensemble audition with three shared
register levels. The selected model and portable transfer package are
pending. The audition presets coexist with a single synthesis topology.
They do not specify the five hardware-style modes.

The transfer needs the selected sound, authorized C/H with provenance,
its reference render, and the parameter units, ranges, defaults and
smoothing. It must identify the intended zone split, independent register
and envelope behaviour, PERC and BASS behaviour, mode differences and pitch.
The panel layout does not set those sound values.

The current audition writes samples in an AMY bus callback. The
[v1 module entry](../sdk/module_v1.h) and [voice services](../sdk/services.h)
provide no way for a loadable module to register that callback. Assess the
portable export against the existing services first. If the selected sound
requires custom rendering, agree on the host boundary and unloading fence
before implementing it. The recorded lab results are audition evidence.
They do not establish Windows product or R11 behaviour.

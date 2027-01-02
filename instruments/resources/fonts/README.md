# Optional Modula Segment fonts

These LVGL bitmap subsets derive from Keshikan's [DSEG v0.46 release](https://github.com/keshikan/DSEG/releases/tag/v0.46). The derivative names use `modula_segment` because the upstream license reserves `DSEG`. The font data remain under SIL OFL 1.1. Keep the [upstream copyright notice and license](DSEG-LICENSE.txt) with the fonts. The binding helper is separate MIT-licensed code.

| Optional font | Upstream file | Glyphs |
| --- | --- | --- |
| `modula_segment7_18` | `DSEG7Classic-Regular.ttf` | Digits 0–9 at 18 px |
| `modula_segment14_15` | `DSEG14Classic-Regular.ttf` | Space, asterisk, hyphen, dot, digits and Latin letters at 15 px |

Include only the table the panel needs. At panel creation, call
`modula_segment_font_bind` with a supplied LVGL `fmt_txt` font such as the
SDK's Montserrat 18. Use the resulting descriptor for instrument-owned
labels. Montserrat covers glyphs outside the subset. The module owns the
font descriptor and data until its panel is destroyed. The common Modula
header and other packages keep their existing fonts. Both tables use
uncompressed 2 bpp glyphs and the host's existing decoder.

## Reproduce the tables

Extract the two original TTFs and license from `fonts-DSEG_v046.zip` in the
official release. The archive SHA-256 is
`a6c2f43520971ca8067262e78d49025e605f749bf716ec5394bad9a0ee1c238c`.
The generator pins the SHA-256 of each input TTF and uses the existing
[LVGL converter lock](../../../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/package-lock.json)
with `lv_font_conv` 1.5.3. Run it from the root after installing the locked
tool as described in the [LVGL font evidence](../../../docs/LICENSE_LVGL_001.md).

```powershell
python -B tools/generate_modula_segment_fonts.py <font-directory> <path-to-lv_font_conv.js>
```

Add `--write` to regenerate the checked-in tables. Ordinary module builds
read the tables directly and require neither Node nor the original TTFs.

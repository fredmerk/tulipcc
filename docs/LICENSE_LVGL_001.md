# LICENSE-LVGL-001 | Modula font review

[Issue #47](https://github.com/fredmerk/tulipcc/issues/47) builds on
[#46](RELEASE_LICENSE_003.md) at 00f2deaf66c4c55b10089d5facb8c6505e2b8aa0.
Candidate **f98bee9e6cf09bee2f9f505be262f5e2502b5a39**, clean, 0.0.0-dev,
AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471 unchanged. This report
postdates the tested tree. Distribution remains suspended.

## What ships

LVGL 9.1.1 in [lvgl.h](../lv_binding_micropython_tulip/lvgl/lvgl.h).
Both targets share [lv_conf.h](../lv_binding_micropython_tulip/lv_conf.h).
Both compile 22 Montserrat translation units plus two Unscii units.
Configuration enables 8/12/18/24/36 and both Unscii sizes. The default
is 12. Only **12, 18, 24, 36** survive in both Release and Writes symbol
tables before and after (nm and xtensa-esp-elf-nm on the EXE and ELF).
Each supplies ASCII 32-126, degree, bullet and 60 symbols. NOJU and the
shared header use these directly or through LVGL styles and widgets.
Keep the upstream 14 default available. All 21 even sizes 8-48 remain
1 bpp as in the fork, versus upstream 4 bpp. Optional compressed 28
remains 4 bpp. No font conversion, dynamic font engine or new runtime
dependency enters native builds. Windows bitmap cells remain independent.

| Family | Decision and cost |
|---|---|
| SimSun (e7c7f8bf) | Disabled CJK conversion. Name ID 13 gave no sufficient permission. Removed WOFF, table and related options individually. No native consumer or final symbol. |
| DejaVu (cc851aaa) | Disabled Persian/Hebrew conversion. Keeping would require tracing Bitstream and additional glyph terms for an unused input. Removed TTF, table and options separately. |
| Unscii (f98bee9e) | Preserve 8/16, Kconfig minimal default and historical juno6.py. Replace the old LVGL input (SHA-256 1be7ca5552beb67f6bf1bed4a0db92a53835f1c07cb0f643063d82ffb0dccba0) with external Viznut Unscii-8. Both inputs reproduce the same 96 codepoints, descriptors, line metrics and pixels at each size. Bitmap sizes 486 and 1727 bytes. |
| Montserrat and symbols (d533fa25) | Replace the local TTF and merged WOFF with private pinned originals. Replace the old generator helper and batch recipe with one offline command and an original return outline. Rebuild all variants to avoid retaining undocumented glyphs in disabled tables. |

SimSun and DejaVu existed as build units with inactive guards in the
product. Their example and development configurations were active outside
Modula. Those upstream options are no longer offered in this fork.
Updated templates, devcontainer, Kconfig, generated configuration headers,
declarations and README examples together. Check those files on any
future LVGL import. No changes to text shaping, language handling or
the keyboard. The [prior path ledger](audit/RELEASE_LICENSE_003.csv)
retains all five removed file identities.

## Provenance and reproduction

[Prior contour evidence](RELEASE_LICENSE_002.md#shared-font-evidence)
matched 97 Montserrat glyphs including six renumbered composites and
57 Solid plus two Brands (F287/F293). The [LVGL merge](https://github.com/lvgl/lvgl/commit/a7bfaabfad513ab17a80b062f0c68a9284c928b7)
and [keyboard discussion](https://github.com/lvgl/lvgl/issues/1929)
document the combined font without establishing the newline artist.
None of its 69 unmatched entries are needed as inputs now.
[return.cjs](../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/return.cjs)
draws a new square elbow with a triangular head in a 512-unit em.
The 515-unit advance preserves all four native advances. U+F8A2 stays
LV_SYMBOL_NEW_LINE. The lower and uppercase keyboard maps and READY
handling in [lv_keyboard.c](../lv_binding_micropython_tulip/lvgl/src/widgets/keyboard/lv_keyboard.c)
remain unchanged.

Use the following official inputs in a new private directory. The
generator rejects any different SHA-256 before conversion.

| Local name | Source | SHA-256 |
|---|---|---|
| mont.ttf | [The Montserrat Project Authors, Medium 7.200](https://github.com/JulietaUla/Montserrat/blob/v7.200/fonts/ttf/Montserrat-Medium.ttf) | 33a453554324e9e5a8379283af655641f3e7f9eec5d2bf61954bb611a425cda7 |
| solid-900.ttf | [Font Awesome Free 5.9.0 Solid](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/webfonts/fa-solid-900.ttf) | 0ec51a8ea5dea019f06ec193771fcf5f0245d9ba3c6b64c838b4d5bb147cc4f7 |
| brands-400.ttf | [Font Awesome Free 5.9.0 Brands](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/webfonts/fa-brands-400.ttf) | a3b93ee87b914e78f0c5b153a61367ff23e5d7ad78ef762ce11da6eb9dc9beb6 |
| unscii-8.ttf | [Viznut Unscii-8](https://viznut.fi/unscii/unscii-8.ttf), internal version 1.0 | 97a4eea8cfede2b57b3ce0f3fa111335edde58bc8b07b8670737351468a2c587 |

[Notices](../THIRD_PARTY_NOTICES.md) cover the modified font data.
Preserve the 2011 Montserrat and Font Awesome credits, [full OFL 1.1](../LICENSES/Montserrat-OFL.txt)
and [Fonticons terms](../LICENSES/FontAwesome-5.9.0.txt). The sources
are TTFs. OFL applies to the combined conversion including the new mark.
Keep font derivatives under OFL, avoid standalone sale, endorsement
or implying upstream authorship. No explicit reserved names were found
in the supplied grants. API identifiers remain unchanged.
[Viznut's statement](https://viznut.fi/unscii/) distinguishes public-domain
Unscii-8 from GPL unscii-16-full. Both sizes use only the former.
The original LVGL license and component credits remain.

Use Node 26.13.0, npm 11.20.0 and Python 3.11 as tested. From the root,
place the four TTFs under the private path shown and run

~~~powershell
$f = 'lv_binding_micropython_tulip/lvgl/scripts/built_in_font'
$p = '.idf/artifacts/font-inputs'
Copy-Item "$f/package*.json" $p
npm.cmd ci --prefix $p --ignore-scripts --no-audit --no-fund --cache "$p/cache" --registry=https://registry.npmjs.org
python -B "$f/generate_all.py" $p
~~~

Use a dedicated directory since npm ci replaces its local node_modules.
Conversion itself is offline. Add --offline to npm ci with a populated
cache. Use --write on the Python command only to update the tables.
[lv_font_conv 1.5.3](https://www.npmjs.com/package/lv_font_conv/v/1.5.3)
is MIT. The [lock](../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/package-lock.json)
pins the single npm tarball and its ten bundled dependencies including
opentype.js 1.3.4 (MIT), argparse (Python-2.0), make-error (ISC) and
other MIT components. No installation scripts, global changes or tool
payloads in Git. npm verifies the pinned SHA-512 on installation.
Generation assumes the resulting local installation is trusted.

[Generator](../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/generate_all.py)
uses explicit ranges and fast class kerning. Two separate installs
including offline ci and two fresh temporary generations matched all
24 C files. SHA-256 of sorted output lines (hash, one space, filename,
LF) 2115cec19b3549bf146605f0903a74337043554e6b778c7f28df2b36678d7fbb.
Missing and altered TTFs both failed. Checked-in tables keep normal
builds independent of these tools.

| px | Bitmap bytes before / after | SHA-256 of generated C (LF) |
|---|---|---|
| 12 | 1500 / 1500 | 035f85751d52741e85768ed41a7a0790b3ef65b5c0f6bcf7c281844a4aa9b42e |
| 18 | 3228 / 3228 | 17ff762182563729d749f80012412a7be87ea6e8e3f86ab987b8c82615ce99ba |
| 24 | 5654 / 5654 | b829275873feefb7795ce7cc00f0c7fe19c2ecb5ef046c7f8b86de5d3666c3ff |
| 36 | 12530 / 12526 | b8f24bcc080df1d216d334a669f01569c3f498dd420713b1d506a1262fc711ae |

Compared glyph records, bitmaps by offset, character lists, kerning
tables, line height, baseline and underline with 00f2deaf. All 157
codepoints, advances and kerning preserved at each native size. All
97 text glyphs unchanged. In size order 3, 5, 7 and 7 glyph bitmaps
differ including F8A2. Other changes are confined to F052, F071,
F095, F0E7, F124 and F304 across sizes. F071 at 36 changes width
42 to 41 and x offset -1 to 0. F8A2 y offsets change from 1 to 0 at
12 and 1 to 2 at 24. Checked the arrow raster at all four sizes.

## Technical acceptance

- Windows Debug and Release passed via .vscode/Build-Desktop.ps1.
  Debug tools/test_amy_core.py with fault injection and Release
  tools/test_noju_controls.py release passed. Includes menu dismissal,
  keyboard navigation, preset save and recall, 25 widgets, MIDI failure
  cases, six held voices, PANIC and RGB332. Unchanged audio sources,
  banks and AMY pin support reuse of #45/#46's 48 comparisons for audio
  only. No new sound campaign or hardware claims.
- Compared the #46 and candidate Windows ZIPs on isolated empty profiles
  at 1024 x 600 with SDL software rendering and client-only PrintWindow.
  Open build info, close, set Noise to 3%, open Waveform, choose Triangle,
  edit pitch, open preset finder, type b, press Return. Seven paired
  captures remain private under .idf/artifacts/license-lvgl-001 with
  comparaison.html. The initial NOJU, Waveform, edit and resulting 002
  Bass screens match pixel for pixel. Presets and query each change
  exactly 45 pixels within the arrow (x 950-967, y 349-359). Modula
  changes 746 pixels in the Git ID only. No observed functional or
  alignment regression. The owner still needs to review the new mark.
- Offline .vscode/Build-Tulip.ps1 -Playable Writes passed. Existing
  XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND warnings. Checked image
  checksums and digest, ELF binding, partition table, both slots and
  oversize rejection. Rounded application ends at 0xdc000 and 0x46c000.
  No flash, hardware, Full or deployment.
- Checked diff, Git pin, inventory, references, 11/11 release checker
  tests and development license gate. No changes to policy, protected
  baselines, dependency logic or approval records. LVGL pending inputs
  **5 to 0**, total pending **24 to 19** of 27 remaining assets.
  Manual review of generated C remains separate from inventory status.

| Bytes | #46 | #47 |
|---|---:|---:|
| Windows EXE | 7879857 | 7878343 |
| Windows text / data / BSS | 1066080 / 68512 / 3072 | 1066332 / 68256 / 3072 |
| R11 app | 831808 | 831808 |
| Flash text / rodata | 551224 / 197392 | 551224 / 197472 |
| IRAM text | 70147 | 70147 |
| DRAM data / BSS | 11612 / 36976 | 11532 / 36976 |
| source.zip | 46833090 | 41142504 |
| source.tar.gz | 45863342 | 40165182 |
| Windows.zip | 3802246 | 3801954 |
| R11.zip | 630708 | 630762 |

The converter emits const descriptors for LVGL 9. Four 20-byte font_dsc
records now reside in R11 rodata. Static section changes cannot establish
peak RAM usage. No measured change to audio or drawing deadlines claimed.

## Private artifact verification

[Pack recipe](audit/RELEASE_LICENSE_002_PACK.md) with the clean build SHA,
cached TLSF header and new .idf/artifacts/license-lvgl-001/final directory.
Used git -c core.autocrlf=false archive with zip and tar.gz. Matched
1876 blobs and the AMY gitlink without submodule content. Native ZIPs
have 19 and 20 files. Checked extracted contents, CRC, manifests, build
identity and byte equality of both license texts and updated notices.
No input fonts, npm installation or private captures in the packages.

~~~text
45e36eb50c4f25095fd7b83663e7e50ef17ba27b4ba5283779181549b50a4555  source.zip
bd9c6fb391a7780a1ce32669817920ca8094179513faafda609414ffd3bef39a  source.tar.gz
4e67e9a11e0359cfe4efee2d988912c131b83e6548040905caea25cf6b27c2cc  Windows.zip
00daac9c33ec366f4cde838a4ce8d717b86c5d5e6eae819e636a828d8979edac  R11.zip
f85a192a3cea8acf687a9d740fccb3f05a7e824ccce85485fa474aa157b9a106  tulip.exe
1139d38965d47c11cb305e9ac6dfec8df94742ae3f127be901b3649228e8ec15  modula.bin
~~~

Real python -B tools/audit/check_licenses.py --release --artifacts
.idf/artifacts/license-lvgl-001/final/lots returned **1** after passing
composition. Sources blocked on 19 other assets, AMY and exact review.
Windows and R11 each blocked on AMY and exact review. Outstanding
runtime questions from #46 remain outside this task.

Recommend accepting the new glyph, the two optional removals and the
pinned inputs after owner review, then considering a separate fast-forward
decision. No general permission to redistribute follows from integration.

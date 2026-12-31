# RELEASE-LICENSE-002 | Distribution review

**Hold all three scopes.** [Mandate #45](https://github.com/fredmerk/tulipcc/issues/45)
follows [accepted #44](RELEASE_LICENSE_001.md). Base 967f03f66eda66daf7f103cb4fe01ca95ee38beb.
All four reviewed archives use clean [19f6e7d2b7aaf3aae3bd9b098289c3b23f13f379](https://github.com/fredmerk/tulipcc/commit/19f6e7d2b7aaf3aae3bd9b098289c3b23f13f379),
Modula 0.0.0-dev. This report and its indexes follow the build.
All #44 private checksums were rechecked against the previous report.

| Scope | #44 | #45 | Blockers before archive approval |
|---|---:|---:|---|
| Main-tree asset ledger | 86 files, 78 pending | 32 files, 24 pending | Retained source rights, generated data, AMY review |
| Git ZIP | 81,118,972 B | 46,815,653 B | Source |
| Git tar.gz | 80,157,140 B | 45,846,222 B | Source |
| Windows x86-64 Release ZIP | 17 files, 3,798,465 B | 19 files, 3,801,604 B | AMY, LVGL merge, runtime review, visual acceptance |
| TULIP4_R11 Writes ZIP | 17 files, 624,474 B | 20 files, 630,043 B | AMY, LVGL merge and component review |

## Historical content

The [78-row ledger](audit/RELEASE_LICENSE_002.csv) matches every pending
base path and Git blob. For detailed consumers join by path with the
[#44 inventory](audit/RELEASE_LICENSE_001.csv). Eight existing reviewed
entries, immutable baselines, hardware documents and test evidence are
unchanged. No VERIFIED status was issued.

| Family | Before | Kept | Decision |
|---|---:|---:|---|
| SITE-USED | 42 | 2 | Retire local promotions, social marks and favicons. DX7-DIAGRAM and BOOT-GUIDE still have functional consumers. |
| FA6 | 8 | 0 | Remove both copies of the stylesheet and replace static and dynamically emitted icons with labels and disclosure triangles. Retain Fonticons attribution and original history. |
| INTER12 | 6 | 0 | Remove all four pages' local font dependencies, use browser fallback. |
| PCB | 6 | 6 | Board artwork and schematics remain hardware references. Confirm author and logo rights. |
| HWCI | 6 | 6 | Preserve regression recordings and screenshot, including dynamically selected references. Establish recording and image rights. |
| EXAMPLES | 4 | 4 | Sketches and examples still refer to Methodical.MID and the three recordings. Obtain sequence and recording permissions or retire the consumers separately. |
| VCV | 1 | 1 | AmyBoard.cpp loads its panel. Identify the artwork owner. |
| LV-USED | 2 | 2 | Keep both inputs for native conversions below. |
| LV-TOOLS | 3 | 3 | Preserve generator options and trace their C derivatives separately. |

54 of 56 site assets removed (35,191,381 Git bytes), plus two CSS files.
The 40 retired image paths include marketing photography and navigation
art. [Editor DX7](../tulip/amyboardweb/static/editor_dx7.js#L525) loads
the algorithm diagram dynamically. The [legacy boot guide](../tulip/amyboardweb/static/esptool/index.html#L56)
uses the reset photo. Both need separate image rights. Neither is a
native instrument asset. Retained inline interface SVG and upstream web
code remain within source review. Historical credits remain in page text,
[notices](../THIRD_PARTY_NOTICES.md) and the base tree.

Checked four pages and both spss.js files. All 28 new archive links
resolve to retired files at the base commit. Anchor targets, form
actions and click handlers preserved. Only the obsolete photo lightbox
and stylesheet IDs disappeared from the ID comparison. CSS braces,
local references and both Node syntax checks passed. Historical photos
now require archive access. Icons, spacing and typography change on
legacy pages. No upstream deployment, browser session or WASM build.

Both local exports match 1,876 Git blobs including symlink data.
AMY is the only gitlink. Git archive excludes its files. A recursive
checkout includes original third-party banks and other files outside
these exports. Never infer recursive clearance from native exclusions.
After an authorized tag compare both actual GitHub downloads with the
tagged tree, including wrappers, symlinks, export rules, gitlinks,
additional documentation and new hashes.

## Windows bitmap decision and visual comparison

[12x16 candidate](https://github.com/idispatch/raster-fonts),
[Portfolio candidate](https://int10h.org/oldschool-pc-fonts/readme/)
and the [scanline discussion](https://github.com/shorepine/tulipcc/discussions/49)
do not establish exact grants for all three legacy arrays. The Portfolio
remake's attribution and share-alike terms cannot be transferred to
the separate 8x12 array by association. Replaced all three on this branch.

[Viznut's public-domain Unscii](https://viznut.fi/unscii/) supplies only
8, 8-thin and 16, never the GPL full variant. The [generator](../tools/bitmap_fonts.py)
pins all three official HEX SHA-256 values, performs MSB-first conversion
and contains the original small additions. No font engine or allocation
is added at runtime. The legacy symbol names and storage widths remain.

| Cell | Original | Replacement and observed difference |
|---|---|---|
| 12x16 | Terminal-style | Unscii-16 stretched to 12 columns. More vertical breathing room and different diagonal strokes. |
| 6x8 | Portfolio-style | Thin six-column Latin-1 cells, selected five-column redraws for spacing. Narrower capitals. Code 127 retains the house. C1 placeholders display a question mark. |
| 8x12 | Earlier reversed bitmap | Unscii-8 centered vertically with continuous box edges. Shorter ink height. |

[Visual check](../tools/audit/compare_bitmap_fonts.py) renders three
pairs from the actual C tables, old above new, in the order above.
Local review image `.idf/artifacts/release-license-002/compare.png`
(SHA-256 `3ea794c6c3fcd81bf60d786145acda3cd7d16f03dad9c01b33d864ea01d0d8aa`).
Inspected labels, upper/lowercase, punctuation, digits, I/l/1 and O/0
at 2x nearest-neighbour scale. Fixed the initial 6x8 house substitution
before the final builds. All 736 cell slots preserve empty/nonempty
coverage, widths and bounds. All 95 printable ASCII characters have
distinct patterns per size. This is a scanline comparison, not a claim
of pixel equivalence or a live user session. The private image includes
legacy pixels and is deliberately absent from GitHub.

In the EXE all three new tables occur once and the old ones zero times.
Neither set occurs in the R11 BIN. Storage stays 8,192 + 1,792 + 3,072
bytes. PE .text, .data, .pdata, .xdata, .idata, .tls and .reloc match
#44 exactly. .rdata, identity/checksum and debug records differ. The
EXE remains 7,879,857 B. The 831,808 B firmware differs at 80 bytes
only in build time, ELF digest, revision and checksum/digest trailer.

## Shared font evidence

Compared with [LVGL v9.1.0 generator inputs](https://github.com/lvgl/lvgl/tree/v9.1.0/scripts/built_in_font).
Both native font files match those upstream bytes. Local generated
C from fork 0ea57114 uses **1 bpp** instead of upstream 4 bpp. Installed
source headers record ranges, arguments, sizes and fast kerning.
Both final symbol tables contain exactly Montserrat 12/18/24/36 among
the families reviewed here. Each C table lists the same 157 codepoints.

- [Montserrat Medium v7.200](https://github.com/JulietaUla/Montserrat/tree/v7.200/fonts/ttf)
  by The Montserrat Project Authors, 2011. Upstream SHA-256
  `33a453554324e9e5a8379283af655641f3e7f9eec5d2bf61954bb611a425cda7`,
  local `421f26b23e2be6b98373d32acd3cb2897b154d4bf0a77d26534ce476e4cbed53`.
  The 97 selected TrueType glyph records match after resolving composite
  component IDs recursively and ignoring trailing zero padding. Six
  composite records use different component numbers. The distributed
  [OFL text](../LICENSES/Montserrat-OFL.txt) matches the
  [versioned text](https://github.com/JulietaUla/Montserrat/blob/v7.200/OFL.txt)
  after one trailing space is removed.
- [LVGL merge a7bfaabfad](https://github.com/lvgl/lvgl/commit/a7bfaabfad513ab17a80b062f0c68a9284c928b7)
  adds WOFF blob 791b4101398bdd5b8ff606d2628c38a0876727eb, SHA-256
  `f4e42f6cd69e5dbdcccc0f2f5be136cebde0e427641e45403bf9173a92da95f4`.
  Compared decompressed cmap format 4 and simple glyf contours (ordered
  endpoints, coordinates and on-curve flags, ignoring bounding-box and
  hint differences) at 512 units/em against the
  [three 5.9.0 TTFs](https://github.com/FortAwesome/Font-Awesome/tree/5.9.0/webfonts).
  Of 60 native symbols, **57 match Solid, 2 match Brands** (F287
  and F293), none require Regular. F8A2 is
  [LV_SYMBOL_NEW_LINE](../lv_binding_micropython_tulip/lvgl/src/font/lv_symbol_def.h#L271),
  absent from those inputs and the previous LVGL TTF. Its authorship
  is unresolved. Across the whole source WOFF the comparison matched
  918 Solid and 426 Brands out of 1,413 entries. The remaining 69
  need review, including the newline. A difference is not proof of
  a different license. Independent bit-for-bit rerasterization is
  unproven. No pinned lv_font_conv executable was available.
  Reference TTF SHA-256 values for Solid, Brands and Regular respectively
  are `0ec51a8ea5dea019f06ec193771fcf5f0245d9ba3c6b64c838b4d5bb147cc4f7`,
  `a3b93ee87b914e78f0c5b153a61367ff23e5d7ad78ef762ce11da6eb9dc9beb6`,
  `b294751aecb125a37077d81a47e70536b7513646e15ef80c4a9264351d43ff21`.
- [Fonticons 5.9.0 terms](../LICENSES/FontAwesome-5.9.0.txt) match
  the [official file](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/LICENSE.txt).
  Fonts are OFL 1.1. Retain copyright and full OFL for derivatives,
  identify modified conversions, avoid standalone sale and endorsement,
  and preserve mark restrictions. No explicit reserved font name was
  found in the two supplied license headers. Do not present the merged
  data as a new official upstream face. Both private lots contain both texts.
- [Generator](../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/generate_all.py)
  and LVGL Kconfig still support optional faces. SimSun's name record
  13 does not establish permission for source redistribution or the
  CJK C table (blob d7910589148f2b9b493703be05e248cf2cf6e49e).
  DejaVuSans carries Bitstream and additional glyph terms, including
  the Persian/Hebrew conversion (02a95735e00ea36ab0c6e2c0d66148fb4a08ad77).
  Both options are disabled. Unscii-8.ttf matches LVGL v9.1.0,
  not the current Viznut TTF. Trace the older variant separately
  with lv_font_unscii_8.c and lv_font_unscii_16.c. Those options are
  enabled but no such final symbols were observed. Retire disabled
  generators and corresponding outputs together only if Fred accepts
  the upstream feature and maintenance impact.

## AMY and the Iowa recordings

[AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471](https://github.com/shorepine/amy/tree/a3bd14b6c6594ac01ee075e30e07c511bb89c471)
remains clean and unchanged. Retain the MIT credit to Brian Whitman
and Daniel PW Ellis. Credit Lawrence Fritts and the University of Iowa
Electronic Music Studios for the [collection and use statement](https://theremin.music.uiowa.edu/MIS.html).
The [analysis notebook](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/experiments/piano_heterodyne.ipynb)
identifies Iowa piano recordings, WAV conversion and the pp C1 pitch
correction (1375-1381). Lines 1884-1997 derive pitch and level envelopes.
The pinned JSON has 21 notes, 3 velocities, 1,760 harmonics, 20 magnitude
samples per harmonic. [headers.py](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/amy/headers.py#L1126-L1157)
flattens these data to C. Exact Git blobs in order are
`87aa6bf194acbceb81f8c3bd29ae098eba72fcaf`,
`e1515700b244522dadeae3000922d62f57ec12e6` and
`cc4114b249663e659d03ef45471e10591ee9665c`.
#44's six regenerated tables and exact programs 256/257 apply to these
unchanged inputs. The original recording hashes and independent
recording-to-JSON reproduction are unavailable. No recordings were
retrieved. Keep the piano and all synthesis paths. The public statement
and notebook support attribution without authenticating each input.

## Runtime review

### Xtensa HAL

The [ESP-IDF 5.4.1 object](https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/components/xtensa/esp32s3/libxt_hal.a)
has SHA-256 `4823e6c657199a6726f3163f15e1222edb85a8a33eeaafd2aad0cc06150cc4ec`.
Its Git blob c4554e93e872304ca5d9ac01e26533760791182c is exactly
the file from [Espressif 3ce1fa70aa](https://github.com/espressif/esp-idf/commit/3ce1fa70aa952afd78c0b7790fc50a2f9b55e5aa).
That record specifies GCC 8.4.0 esp-2021r1, configure flags, make,
debug stripping and [source b014610](https://github.com/foss-xtensa/xtensa-hal/tree/b014610edd0096a0fbba4adbbbe124aa0d4a9158/src/hal).
It supplies a direct source attribution for the binary. No independent
rebuild of the old HAL is claimed.

| Archive member family | Source | Nonzero mapped contribution |
|---|---|---|
| windowspill_asm | windowspill_asm.S | yes |
| interrupts--intlevel | interrupts.c | yes |
| state_asm--restore_extra_nw, state_asm--save_extra_nw | state_asm.S | both |
| int_asm--set_intclear | int_asm.S | selected, text discarded |

The [root grant](https://github.com/foss-xtensa/xtensa-hal/blob/b014610edd0096a0fbba4adbbbe124aa0d4a9158/LICENSE)
and the four source grants are MIT. Preserve copyright, permission and
disclaimer with substantial copies. The [collected notices](../LICENSES/Xtensa-HAL.txt)
include Cadence, Tommie Gannert and the four Tensilica notices. No source
offer under those grants. Recommend accepting this attribution. Keep the
separate Cadence RTOS port notice in IDF.txt.

### Actual linker inputs

Count distinct archive/member names before section collection. Count
mapped contributions separately from nonzero map rows in product address
ranges. Object counts are evidence of linkage, not blanket grants.
To fingerprint the list, take unique archive basenames with member names
as `libname.a(member)` from the map inclusion list before discarded
sections, sort by (archive, member), join with LF without final LF
and hash UTF-8.

- Windows map from relinking the exact response file with -Wl,-Map.
  Result byte-identical to the packaged EXE. 318 pairs from 10 archives,
  316 with mapped contributions. List SHA-256
  `998bb9fe5fb2693ef5cf0b10142e9899e0a2656cc110b43cab98041c6b22cb76`.
  MinGW-w64 13.0.0 contributes mingw32 (19/20), mingwex (26/26),
  winpthreads (9/9), crt2 and GCC startup objects. Keep the composite
  MinGW and winpthreads text. Reviewed [x86 math](https://github.com/mingw-w64/mingw-w64/tree/v13.0.0/mingw-w64-crt/math/x86)
  public-domain headers, [powi ZPL 2.1](https://github.com/mingw-w64/mingw-w64/blob/v13.0.0/mingw-w64-crt/math/powi.c)
  and [gdtoa Lucent notices](https://github.com/mingw-w64/mingw-w64/tree/v13.0.0/mingw-w64-crt/gdtoa).
  Preserve conditions, no endorsement and modification notices where
  applicable. The composite mentions Cephes uncertainty. The selected
  math names reviewed do not by themselves establish a Cephes import.
  No other runtime DLL supplied beside SDL 2.30.9 (Zlib). Miniaudio
  0.11.21 MIT-0 option. The Windows system imports are unchanged.
- R11 map includes 598 pairs from 46 archives, 508 with observed
  contributions. List SHA-256
  `5eca5d68e378b35212d4ae13bad77c85ea4f40bfbc51a2a33c0e19d8d53f28fd`.
  Observed libc_nano 51/84, libm_nano 28/28, IDF newlib 13,
  libstdc++ 16/17, Mbed crypto 4/12. Keep the complete composite
  newlib text including Red Hat, Berkeley, David Gay and Sun notices.
  Keep LittleFS BSD-3, FreeRTOS 10.5.1 MIT with Amazon and Cadence,
  dual-licensed Mbed TLS 3.6.2 Apache option and ESP-IDF Apache terms.
  Checked compile inputs against map names and SPDX headers. The
  retained allocator [Espressif TLSF ba64d19](https://github.com/espressif/tlsf/tree/ba64d198a845df70b481e2c55004521ca643dea6)
  identifies Matthew Conte and BSD-3-Clause. The linked
  [ubsan.c](https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/components/esp_system/ubsan.c)
  has a two-clause notice. Added both texts to IDF.txt, expanded
  FreeRTOS credits and repeated packaging and the gate. These edits
  changed only two notice files and the manifest in the preliminary
  R11 ZIP. All other members, Windows and both source exports match.
- [GCC 15.2 runtime sources](https://github.com/gcc-mirror/gcc/tree/releases/gcc-15.2.0/libgcc)
  include Exception 3.1 in cygwin.S, libgcc2.c, emutls.c and crtstuff.c.
  Windows maps _chkstk_ms and emutls, with _ctors selected only.
  R11 maps _sqrtf from 18 selected libgcc members under esp-14.2.0_20241119.
  Both packages include GPLv3 and Runtime Library Exception 3.1. The
  documented GCC pipelines show no incompatible intermediate-code plugin.
  Recommend relying on the exception only for covered objects from
  eligible compilation with independent modules. Verify vendor-specific
  Xtensa runtime coverage, exceptions, per-file IDF headers and remaining
  static MinGW terms before final acceptance. Keep all required notices.
  No unconditional source offer identified from the permissive grants.
  If any uncovered copyleft input remains, resolve exact corresponding
  source, build and relinking obligations or exclude it before release.

## Validation and private artifacts

- Windows Debug and Release, TULIP4_R11 Writes offline builds passed.
  Existing SDK warnings for XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND.
  An initial allocation-fault run incorrectly used optimized Release
  objects. It failed at test_amy_core.c:422 as in #43. The final run
  against Debug passed (nine PASS records). Release controls and mock
  WinMM passed (28 PASS records), including RGB332, touch and menus.
  Expected simulated failure diagnostics do not represent device access.
- Fresh Release offline PCM for 16 NOJU cases at each Noise value
  matched the #43 final files byte-for-byte. Each file is 2,359,296 B.
  SHA-256 at 0, 3 and 5 percent respectively
  `04418369779a82d483a8fe17f47002a842459eb059b6e797a9f4350eabf841a8`,
  `380a2fd55ce550b06e7c9cebaa62977a1817c0ab9c1f511192f3f81e61293dee`,
  `29c313f077ff3f65aef7740c0a9f07fc9ec13cbc22d1de93cb8f83ec64f293d6`.
- Private ZIPs reproduced twice from fixed inputs. CRC, members,
  manifests, extracted notices, firmware/ELF binding, identity and
  extracted Windows build-info passed. Offline R11 image checks, loader
  header, partition plan, both slot bounds and overflow rejection passed.
  Only the app is packaged. No hardware, flash, Full, tag or distribution.
- Development inventory passed. **11/11** synthetic cases passed,
  including drift in font and HAL notices despite updated manifests.
  Actual **--release exited 1** after three successful composition checks.
  It reports 24 pending source assets, unresolved AMY on all targets
  and three missing archive reviews. Rights issues identified manually
  remain independent of these checks. No review file supplied.

| Private item | SHA-256 |
|---|---|
| source.zip | `d1dc54ec41767772e6e013a2978ffc1d1987415c0632acfacb36aed6fb804834` |
| source.tar.gz | `3c83de3a3c78c3f5f100c5d929a3f14f36218411b20ebbe8376110091b778314` |
| Windows.zip | `89f0813f5ba32493c1afeeec0a2e96eeae9350f31cf7b479eb47f59d9e9750ed` |
| R11.zip | `f2a597ee07cf9a0d97b632f50c8aa578d08ac53974c600062f8e22ab590f9a1b` |
| tulip.exe | `ceb3497fbd67549102fa8988472755dd433604e9675abb7eb5b27086b9867f1a` |
| modula.bin | `63260479b6c4ddbff514c8cdd9f07b6e75b7fcb0d6d313ddded9f9ee7fb3d2ef` |

[Reproduction steps](audit/RELEASE_LICENSE_002_PACK.md). The local
review set is under `.idf/artifacts/release-license-002/checked/lots`.
Use exact checked-out inputs and rebind approvals for any future change.

## Decisions for Fred

1. Accept the site retirements and review the three local font pairs.
   For remaining source families, secure grants or separately approve
   retiring consumers and the unused SimSun option together with its
   generated output. Keep hardware and regression evidence intact.
2. Accept the Iowa chain with its stated limits and HAL attribution.
   Keep the AMY inventory pending until the applicable file and
   recursive-checkout scope is explicitly reviewed.
3. Resolve the merged WOFF exceptions, especially F8A2, and final
   runtime coverage. Prefer a documented origin over changing UI.
   Bind separate archive approvals only after substantive rights
   issues close. #13 and installation remain outside this decision.

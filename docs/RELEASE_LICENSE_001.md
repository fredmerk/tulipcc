# RELEASE-LICENSE-001 | Redistribution evidence for #44

**Hold source, Windows and R11.** Private offline review of Modula
0.0.0-dev at `f362030e8a6d1425ecff004199cb065e4adfd365` (clean),
from [accepted main](https://github.com/fredmerk/tulipcc/tree/b4b08b04942b0a10462d1a685ed8802d351a9788).
The follow-up report is outside those four archives. No authorizations
were generated and no inventory status was promoted. See
[policy](audit/LICENSE_POLICY.md), [notices](../THIRD_PARTY_NOTICES.md)
and [prior evidence](RELEASE_CONTENT_001.md).

| Scope | Before | Reviewed here | Release blockers beyond exact archive approval |
|---|---:|---:|---|
| Source inventory at main | 251 assets, 243 pending | 86 assets, 78 pending | Retained content, generated material and AMY dependency review |
| Git ZIP | 150,415,365 B | 81,118,972 B | Same as source |
| Git tar.gz | 149,430,232 B | 80,157,140 B | Same as source |
| Windows x86-64 Release ZIP | 15 files, 3,784,030 B | 17 files, 3,798,465 B | Shared AMY and glyph evidence, Windows bitmaps and runtime review |
| TULIP4_R11 Writes ZIP | 14 files, 601,227 B | 17 files, 624,474 B | Shared AMY and glyph evidence, SDK and runtime review |

Archive comparisons use the four unchanged #43 lots at 9aee368ca326,
all rechecked against their recorded SHA-256. They predate the #43
report and merge. The ZIP and tar.gz shrink by 69,296,393 and 69,273,092
bytes respectively. The native increases include additional license
texts, updated notes and identity. No synthesis or memory gain claimed.

## Source decisions

The [ledger](audit/RELEASE_LICENSE_001.csv) covers exactly the original
243 pending paths. For each row use the base tree path and Git blob as
primary identity (`git cat-file blob <base_blob>`). Bytes are Windows
checkout lengths, including CRLF in nine SVGs. Reference hits are search
leads, or the identical surviving path for DUP. Blank means no recorded
static consumer, which alone does not establish disuse. We checked
paths and basenames, relative references, generators, dynamic test
names, native manifests, documentation and duplicate blobs. The group
key associates every row with the evidence and disposition below.
Existing eight reviewed items and the immutable audit history are intact.

| Pending | Before | Retired | Retained |
|---|---:|---:|---:|
| docs | 107 | 101 | 6 |
| assets | 100 | 44 | 56 |
| tulip | 30 | 19 | 11 |
| LVGL | 6 | 1 | 5 |

All 165 deletions match the ledger. Removed paths represent 72,079,659
Git bytes. 19 have surviving identical data, including tulip4.png in
the PCB tree. 142 distinct original blobs disappear from this tree.
Git history and remote copies remain subject to their original terms.

- TULIP-GUIDE (53) and AB-GUIDE (48) were historical illustrations.
  Preserved guide text and credits. Replaced 33 local embeds in
  Amyboard accessories, firmware, online and T-Deck with labeled archive
  links. Checked all 33 against the base tree and checked the remaining
  relative Markdown links in those guides. Illustrations now require
  archive access. Existing upstream URLs remain external dependencies.
- SITE-SPARE (36) and INTER11 (8) had no active local page, style,
  build or test consumer. Kept the implicit favicon and referenced v12.
  BADGE (1) was an orphan in esptool. Its license and credits remain.
  ARIAL (1) was an unused FreeType example font. A host recorder
  referencing a system font does not consume that file.
- DUP (18) removes ten staged web images and eight site webfonts.
  Compared every retained counterpart by blob. Site styles use the
  canonical fonts. No standalone historical web deployment was tested.
- SITE-USED (42), PCB (6) and VCV (1) retain site images, logos,
  illustrated material, board references and the panel loaded by
  AmyBoard.cpp. Obtain author and trademark evidence by owner or retire
  the associated historical use separately. No general asset grant found.
- FA6 (8) is referenced by assets/css/all.css. Check against
  [Font Awesome Free 6.7.2](https://github.com/FortAwesome/Font-Awesome/blob/6.7.2/LICENSE.txt)
  by Fonticons (OFL fonts, MIT code, CC BY icons where applicable).
  INTER12 (6) is referenced by site and Amyboard HTML. Verify the
  subset versions and accompanying text before approving either set.
- HWCI (6) includes dynamically selected reference audio and a screenshot.
  EXAMPLES (4) covers Methodical.MID and three recordings in the example
  tree. Preserve evidence and example consumers pending origin and rights
  for each recording, sequence and visual. No reuse in native packaging.
- LV-TOOLS (3) remains in the [font generator](../lv_binding_micropython_tulip/lvgl/scripts/built_in_font/generate_all.py)
  scope. DejaVuSans name record 13 includes Bitstream and imported glyph
  terms. SimSun record 13 refers to restricted uses, insufficient for
  redistribution. Verify unscii variant independently. Review corresponding
  generated C alongside any future removal. LV-USED (2) is covered below.

Base and build have 2,088 and 1,924 blobs respectively including the
new ledger. Both unprefixed exports matched the build tree including
symlink data. The only gitlink is [AMY](https://github.com/shorepine/amy/tree/a3bd14b6c6594ac01ee075e30e07c511bb89c471).
Neither export carries its files. A recursive checkout brings back the
full bank sources. Do not extrapolate native exclusions to that checkout.
After an authorized tag compare the actual GitHub ZIP and tarball with
the tagged tree, accounting for prefixes, links, submodule handling and
any export rules. Recheck digests and contents for that revision, including
later documents. No tag or remote release archives exist from this task.

## Both native targets

- AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471 has a
  [MIT code notice](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/LICENSE)
  for Brian Whitman and Daniel PW Ellis (2022). With Python 3.11 and
  NumPy 2.4.6, reproduced six headers in isolation using the pinned
  [generator](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/amy/headers.py#L1126-L1225).
  Saw, triangle, sine, clipping and log2/exp2 are mathematical tables.
  Interpolated partials reproduce from experiments/piano-params.json.
  All six match as text with normalized line endings. With transport
  disabled via amy.override_send = amy.amy_do_nothing, log_patch and
  retrieve_patch around make_piano_patch, and make_amyboard_patch
  directly, reproduced both [program strings](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/amy/headers.py#L608-L648)
  exactly (256 and 257, 25 and 4 oscillators). An initial standalone
  attempt lacked send_wire. No synth output or equipment needed.
- [Analysis notebook](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/experiments/piano_heterodyne.ipynb)
  cites Iowa recordings and a C1 speed correction (source lines 1375-81).
  AMY history c516073c and 157c56fe links the parameters and generator.
  The [University of Iowa Electronic Music Studios](https://theremin.music.uiowa.edu/MIS.html)
  permits unrestricted project use. Credit Lawrence Fritts. We have
  no recording hashes or independent reconstruction of the recording
  to JSON step. Recommend accepting the generator evidence separately
  from the recording chain. No samples acquired or distributed.
- LVGL 9.1.1 MIT and binding notices are present. Both symbol lists
  include Montserrat 12/18/24/36. The [conversion arguments](../lv_binding_micropython_tulip/lvgl/src/font/lv_font_montserrat_12.c)
  name Montserrat-Medium.ttf and FontAwesome5-Solid+Brands+Regular.woff.
  See #43 for full SHA-256 of both local inputs. Montserrat 7.200
  credits The Montserrat Project Authors (2011), name record 13
  identifies [OFL 1.1](https://openfontlicense.org/open-font-license-official-text/).
  [Font Awesome 5.9.0](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/LICENSE.txt)
  assigns OFL to fonts. Solid metadata alone cannot authenticate the
  entire combined face. Reconcile the merged inputs, converter and
  generated subsets, reserved names and modifications. Supply the full
  applicable OFL and copyright texts with covered data before shipping.
  No external font or new third-party text was imported into Git.

## Target-specific evidence

**Windows.** Three bitmap arrays from two files are linked and read by
[display.c](../tulip/shared/display.c#L480-L488). The 12x16 import
[4d8f42bc](https://github.com/fredmerk/tulipcc/commit/4d8f42bc) mentions
raster-fonts and Terminal style. Neither identifies a grant. In
[smallfont.c](../tulip/shared/smallfont.c), the Portfolio 6x8 comment
applies to portfolio_glyph_bitmap. The [candidate pack](https://int10h.org/oldschool-pc-fonts/readme/)
describes CC BY-SA 4.0 for remakes. Verify exact source, credit and
adaptation terms. The separate font_8x12_r at line 2475 needs its own
proof ([history](https://github.com/fredmerk/tulipcc/commit/8ee61dc0)).
None of these three symbols appeared in the R11 ELF.

The EXE imports SDL2, CFGMGR32, KERNEL32, msvcrt, USER32 and WINMM
as before. Only SDL2.dll is supplied. Verified the pinned 2.30.9 DLL
and Zlib notice, Miniaudio 0.11.21 MIT-0 option (David Reid, both
alternatives preserved), and w64devkit MinGW-w64 composite text including
winpthreads. Retain applicable BSD and permission notices. Confirm
coverage for actual static runtime objects, separately from OS imports.

**R11.** Compared the map inclusion list with #43. All 598 distinct
archive/member pairs from 46 archive names match. Inclusion can precede
section garbage collection. ESP-IDF 5.4.1 at 4c2820d3 includes
libesp_phy (phy_override.c, Apache-2.0), USB, drivers, HAL, system,
flash, NVS, partition, boot support and FreeRTOS Kernel 10.5.1 SMP
(Amazon 2021, MIT). libmbedcrypto uses Mbed TLS 3.6.2, retain the
Apache-2.0 option for dual-licensed files and check individual exceptions.
LittleFS 2.8.1 keeps Arm and LittleFS BSD-3-Clause terms. IDF.txt
contains the SDK license followed by the Cadence 2015-2019 MIT notice
from components/xtensa/xtensa_intr.c, with Espressif contributor credit.
Review the separate [ESP32-S3 libxt_hal.a](https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/components/xtensa/esp32s3/libxt_hal.a)
(SHA-256 `4823e6c657199a6726f3163f15e1222edb85a8a33eeaafd2aad0cc06150cc4ec`,
window spill, interrupts and state routines). Nearby assembly notices
alone do not identify its complete terms. Added COPYING.NEWLIB for
libc_nano and libm_nano. Preserve individual terms and check exceptions.

**Runtimes.** Both previews now require GPLv3 and GCC Runtime Library
Exception 3.1 texts. The identical legal texts come from the installed
Xtensa distribution, not a Windows object provenance claim. Check
w64devkit GCC 15.2.0 and esp-14.2.0_20241119 separately, including
libgcc and R11 libstdc++. Verify each object is covered and compilation
eligible before relying on the exception. For uncovered copyleft code,
establish applicable source, build-script and relinking obligations and
provide the required corresponding material or exclude the component.
Preserve applicable Apache notices and modification records. Neither a
root license nor a source URL settles those obligations on its own.

## Checks and reproduction

At the clean build SHA using the pinned Windows environment, from the
repository root with a new ignored private output folder, run the following.
Use the [review packaging recipe](audit/RELEASE_LICENSE_001_PACK.md)
between the build and the release check. The two source archives must
match the checked-out HEAD. Use original toolchains and checkout line
endings. Timestamps and identity fields can change rebuilt hashes.

```powershell
New-Item -ItemType Directory -Path .idf/review44/lots
python -B tools/audit/check_licenses.py
python -B tools/audit/test_release_content.py
git -c core.autocrlf=false archive --format=zip --output=.idf/review44/lots/source.zip HEAD
git -c core.autocrlf=false archive --format=tar.gz --output=.idf/review44/lots/source.tar.gz HEAD
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes
# Package privately as documented, then from the same revision
python -B tools/audit/check_licenses.py --release --artifacts .idf/review44/lots
```

- Development consistency passed. Nine tests passed including complete
  synthetic input and rejection of content, notice, digest, scope,
  stale decision, evidence, rights and source failures.
- Both offline builds passed. Existing compiler flag and sdkconfig
  warnings remain. Both ZIPs rebuilt identically from fixed inputs.
  Checked CRC, exact files and extracted bytes, including every notice.
  New texts compared with installed copies. Existing standalone notices
  matched #43 except the documented IDF extension.
- Extracted Windows build-info matched the manifest. EXE 7,879,857 B,
  SHA-256 `0a914b2eb01bf4676a0cb8e0c5ce27557104a14c62a0aa98da74adc719786461`.
  Both EXE and ELF size -A rows match #43 final measurements. Writes
  831,808 B, SHA-256 `7a31a569f1c7336b30b13661b14768b06ab669a9a75514e16767586b7ea09847`.
  All 80 changed firmware bytes are in build time, ELF hash, revision
  or trailer. App and local loader headers, digest, ELF binding,
  partition plan, two slot bounds and overflow rejection passed offline.
  Only the application ships in the private R11 preview.
- No C, C++, headers or AMY revision changed from #43. Reuse its 48
  identical NOJU comparisons and control checks. No new Full, hardware
  access, flash, or musical session. Recovery #13 and installation
  remain separate. No change to VERSION or product behavior.
- Real gate **exit 1** after all three composition checks passed.
  Source has 78 pending assets. All scopes report unresolved AMY and
  missing exact archive review. Generated glyphs, bitmap and runtime
  findings above require human evidence independently of automated
  detection. No decision file was provided.

| Private file | SHA-256 |
|---|---|
| source.zip | `51d4c9f88a7a10dd154effc37ab282a5ae82d9063708d2ab9cab935fc573ef4a` |
| source.tar.gz | `6505a0b1a820d953a261e071b689d4bdb5874a8b3ac21c9e7f04332cbcc31f9a` |
| Windows.zip | `ebf1d32db2347b7cf3712148d39a495f75e97b57f20390445b648d3fa0c3422b` |
| R11.zip | `88670ea227b793f45ea8e5998436ba2c89b1f0653ef6d7f2dc63cdb0cbf58409` |

## Single owner review

1. **Historical sources.** Accept the 165 tracked removals and archive
   links. For retained families prefer documented owner grants or
   separately approved retirement of the consumers. Keep test evidence.
2. **AMY.** Accept mathematical and program provenance subject to MIT
   review. Confirm Iowa attribution and recording chain separately.
   If insufficient, evaluate excluding the piano with its dependent
   data only after explicit capability review.
3. **Fonts.** Authorize the exact OFL texts and input reconciliation.
   For Windows seek the three bitmap grants or approve replacement
   with cleared equivalents after display review. No silent substitution.
4. **Toolchains.** Confirm runtime coverage and ESP32-S3 HAL terms
   against linked inputs. Complete any additional notices or source
   delivery before binding human approval to final archive hashes.

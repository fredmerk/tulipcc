# Third-party notices — working inventory

The original LICENSE and component notices remain authoritative. This is not a complete redistribution notice. See [the license audit](docs/audit/LICENSE_AUDIT.md), [dependency inventory](docs/audit/DEPENDENCY_INVENTORY.csv) and [asset audit](docs/audit/ASSET_AUDIT.md). AMY uses MIT with component-specific exceptions to review. MicroPython is historical. LVGL bindings use MIT, with fonts reviewed separately. SDL2 uses Zlib. ESP-IDF uses Apache-2.0 and component-specific terms. Exact texts and binary obligations must be completed before distribution.

## Origin of Modula

Modula is a modified fork of [Tulip Creative Computer](https://github.com/shorepine/tulipcc)
for Windows and TULIP4_R11, including the NOJU instrument. Original Tulip
software copyright (c) 2017-2022 Brian Whitman, MIT. Retain the accompanying
LICENSE and all applicable component credits and terms below. Third-party
artwork, recordings and banks require their own rights review. Redistribution
of these review packages remains suspended.

## Optional instrument typography

NO-YU includes the Modula Segment bitmap subsets derived from Keshikan's
[DSEG v0.46](https://github.com/keshikan/DSEG/releases/tag/v0.46) Classic
Regular fonts, copyright (c) 2017, Keshikan. These subsets retain SIL OFL
1.1 and use derivative names that respect the reserved name DSEG. Keep the
[copyright notice and full license](instruments/resources/fonts/DSEG-LICENSE.txt)
with the font data. [Pinned inputs and conversion](instruments/resources/fonts/README.md).

## Modula native distribution review

Private inventory. The preview archives carry the following texts.
All original file notices remain in force.

- Tulip Creative Computer, copyright 2017-2022 Brian Whitman, MIT.
  Retain root LICENSE. Modula contributors identify the original NOJU
  definitions in noju_module.c as MIT.
- AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471, copyright 2022 Brian
  Whitman and Daniel PW Ellis, MIT root license. Build-local changes omit
  Juno and DX7 commands, PCM drum kits and Gamma808/Gamma9001 data.
  These exclusions apply to native binaries only. Retain component credits.
  The pinned amy/headers.py reproduces commands 256 (piano) and 257
  (AMYboard), the oscillator, log and clipping tables, and the partials
  from experiments/piano-params.json. The analysis notebook cites the
  [Iowa collection](https://theremin.music.uiowa.edu/MIS.html) of
  Lawrence Fritts, University of Iowa Electronic Music Studios. The #45
  owner review accepts this documentary attribution for the piano.
  Original recording hashes and a separate reproduction of the
  recording-to-parameter step remain unavailable. This decision does
  not cover the other banks or a recursive source distribution. The pin retains original
  sources including excluded banks.
- LVGL 9.1.1 and binding tree, MIT texts included. Modula's modified
  LVGL font data are distributed under SIL OFL 1.1. Native builds use
  12/18/24/36 px at 1 bpp. These subsets combine Montserrat Medium
  7.200, copyright 2011 The Montserrat Project Authors
  (https://github.com/JulietaUla/Montserrat), Font Awesome Free 5.9.0
  Solid and Brands, Copyright (c) Font Awesome (Fonticons, Inc.),
  and an original Modula return symbol at U+F8A2 by Modula contributors.
  Preserve these credits, the [full SIL OFL 1.1 text](LICENSES/Montserrat-OFL.txt)
  for the font data and [Font Awesome terms](LICENSES/FontAwesome-5.9.0.txt).
  The conversions are unofficial. Respect trademark and endorsement
  restrictions. The isolated generation tools are not shipped in the apps.
- Windows text cells use Viznut's [Unscii](https://viznut.fi/unscii/)
  (8, 8-thin and 16, public domain), with Modula adaptations and
  original additions under the project license. Retain this credit.
  Separately, the optional LVGL 8 and 16 px conversions both use
  Viznut's public-domain unscii-8.ttf. Neither uses unscii-16-full.
  Generator inputs are external. No change to Windows text cells.
  Historical Windows arrays were credited to raster-fonts and Px437
  Portfolio where identified. See #44 and the original source history.
- Windows includes SDL2 2.30.9 (Zlib), Miniaudio 0.11.21 from AMY
  (David Reid, retain both alternatives in notices/miniaudio.txt,
  use MIT-0) and MinGW-w64 runtime notices including winpthreads.
  Retain notices/MinGW-w64.txt for the static 13.0.0 runtime, including
  the mingw-w64 project conditions, Lucent Technologies (David M. Gay)
  conversion routines and winpthreads. Preserve the non-endorsement
  and modification clauses. Windows system DLLs are imported. The
  libmsvcrt import archive also contributes MinGW implementations.
  Keep the MinGW-w64 project ZPL 2.1 including the 2009 and 2010 math
  notices, the Keith Marshall formatting credit, Lucent gdtoa notices,
  and winpthreads terms (mingw-w64 project 2011-2016, Intel Corporation
  2015 and Lockless Inc. 2010). Include the file-specific supplement
  LICENSES/MinGW-linked.txt in notices/MinGW-w64.txt.
- R11 includes LittleFS, ESP-IDF 5.4.1, FreeRTOS and Mbed TLS texts.
  Use the Apache-2.0 option for dual-licensed Mbed TLS files. Preserve
  the FreeRTOS MIT text, applicable component notices and the composite
  newlib attribution and conditions (notices/newlib.txt).
  The ESP32-S3 [Xtensa HAL notices](LICENSES/Xtensa-HAL.txt)
  cover the MIT terms of Cadence, Tommie Gannert and Tensilica.
  Source b014610edd0096a0fbba4adbbbe124aa0d4a9158 is identified in
  [Espressif's import](https://github.com/espressif/esp-idf/commit/3ce1fa70aa952afd78c0b7790fc50a2f9b55e5aa).
  Preserve the separate Xtensa port notice appended to notices/IDF.txt.
  That file also includes Matthew Conte's TLSF allocator terms
  (BSD-3-Clause) and the ESP-IDF ubsan.c notice for Linaro, the HelenOS
  adaptation and Espressif (two clauses). FreeRTOS.txt credits Amazon,
  Cadence and Espressif. newlib 4.3.0 includes the nano C and math
  archives. Retain their individual terms, including applicable
  attribution, disclaimer and advertising restrictions. Include the
  supplement LICENSES/Newlib-linked.txt in notices/newlib.txt.
  This product includes software developed by the University of
  California, Berkeley. Preserve the FreeBSD, Red Hat, Arm, AT&T and
  Lucent / David M. Gay, Sun Microsystems / SunPro and Martin Birgmeier
  notices. Include LICENSES/IDF-Xtensa-headers.txt in
  notices/IDF.txt for the Tensilica and Cadence header credits.
- Both previews include notices/GPL-3.0.txt and notices/GCC-exception.txt
  (GCC Runtime Library Exception 3.1). Verify coverage per linked object
  and eligible compilation before relying on the exception. Check any
  remaining source, attribution and relinking duties independently.
  The accepted HAL evidence does not cover the distinct Xtensa
  libgcc _sqrtf.o (ieee754-sf.S) or the libstdc++ runtime.
  The identified implementation files carry their own GCC exception
  notices. The grant depends on eligible compilation of all target code
  and on independent modules. Keep that assessment tied to each build.
- Historical source checkout. AMYboard VCV Rack 2.0.0 identifies
  Shore Pine Sound Systems and MIT in plugin.json. Confirm panel
  artwork rights independently. Preserve the Amyboard faceplate
  contribution by Andy Tanguay and the upstream hardware and recording
  credits. Neither a path import nor a project license clears an
  individual image, recording, MIDI sequence or generated font.
- Retired site dependencies (#45): Font Awesome Free 6.7.2 by @fontawesome, copyright 2024 Fonticons, Inc.
  ([font OFL 1.1, code MIT, applicable icons CC BY 4.0](https://github.com/FortAwesome/Font-Awesome/blob/6.7.2/LICENSE.txt)).
  Inter v12 and its local loading rules are also retired. The #44 retirement
  ledger records the original paths and blobs at b4b08b04. Historical
  files retain their original terms.

Historical runtime compiler components were removed in M1-001. The
[TinyCC COPYING text](LICENSES/TinyCC-COPYING.txt) is preserved from
`97a6d8c75f40fd7eaf7646c131e65023fb3f01ec` together with the
[xcc700 MIT notice](LICENSES/xcc700-LICENSE.txt) for Valentyn Danylchuk.
Original per-file notices and distribution history remain in the M0 tree
and the pinned TinyCC revision. These records do not grant clearance to
redistribute older binaries.

M1-002 retires the bundled game, graphics and demo assets. Their original
inventory records, including unresolved provenance, are preserved in
[the removed-assets inventory](docs/audit/archive/M1_002_REMOVED_ASSETS.csv).
The original files and example credits remain in the M1-001 Git tree
`4f46d082961f2a37c25b5acd8ca9d0fd0f507a39`. The retired web example gallery
credited @ITD, @drepetto, @diydsp, @nicoVR, @coolcoder613 and @dpwe and
contained the notice “(c) 1987 dooglesoft”. Removal does not clear those
assets for redistribution.

M1-003 removes the vendored ULab component. The original
[MIT license text](LICENSES/ULab-LICENSE.txt) and
[per-file copyright inventory](docs/audit/archive/M1_003_ULAB_NOTICES.md)
document its presence in the M1-002 baseline. The active Git dependency
inventory lists pinned Git dependencies. ULab was vendored source.

Native R11 uses [vendored LittleFS](tulip/esp32s3/third_party/littlefs/LICENSE)
under BSD-3-Clause, copyright 2022 The littlefs authors and 2017 Arm Limited.
The four files are exact copies of the LittleFS 2.8.1 import in MicroPython
`82e69df33e379bf491bea647e217d6d56c5b8090`. See the
[Stage B results](docs/MICROPYTHON_RETIREMENT_B_RESULTS.md) for source provenance.

Stage E4 retires the MicroPython gitlink and the unused LVGL binding tooling.
The original [pycparser license](LICENSES/pycparser-LICENSE.txt) and
[PLY license](LICENSES/PLY-LICENSE.txt) remain available. The
[historical MicroPython dependency inventory](docs/audit/archive/E4_MICROPYTHON_DEPENDENCIES.csv)
and [binding asset inventory](docs/audit/archive/E4_BINDING_ASSETS.csv) preserve
the retired entries and their existing review status. The
[historical build manifest](docs/LEGACY_TULIP_BUILD_MANIFEST.md) identifies the
source revision containing the original per-file notices.

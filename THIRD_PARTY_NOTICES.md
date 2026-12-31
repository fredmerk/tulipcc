# Third-party notices — working inventory

The original LICENSE and component notices remain authoritative. This is not a complete redistribution notice. See [the license audit](docs/audit/LICENSE_AUDIT.md), [dependency inventory](docs/audit/DEPENDENCY_INVENTORY.csv) and [asset audit](docs/audit/ASSET_AUDIT.md). AMY uses MIT with component-specific exceptions to review. MicroPython is historical. LVGL bindings use MIT, with fonts reviewed separately. SDL2 uses Zlib. ESP-IDF uses Apache-2.0 and component-specific terms. Exact texts and binary obligations must be completed before distribution.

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
  Lawrence Fritts, University of Iowa Electronic Music Studios. Confirm
  the recording chain separately before clearing the derived parameters. The pin retains original
  sources including excluded banks.
- LVGL 9.1.1 and binding tree, MIT texts included. LVGL's generated
  12/18/24/36 px tables name Montserrat Medium and Font Awesome. The
  local Montserrat Medium 7.200 reports copyright 2011 The Montserrat
  Project Authors (https://github.com/JulietaUla/Montserrat) and
  [SIL OFL 1.1](https://openfontlicense.org/open-font-license-official-text/).
  The combined WOFF identifies Font Awesome 5 Free Solid 5.9.0,
  copyright Font Awesome. See the [5.9.0 license](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/LICENSE.txt).
  Confirm exact inputs, merged faces and conversion terms and supply the
  full applicable texts before redistribution. Windows bitmap tables in
  bigfont.c and smallfont.c still need independent attribution and rights.
- Windows includes SDL2 2.30.9 (Zlib), Miniaudio 0.11.21 from AMY
  (David Reid, retain both alternatives in notices/miniaudio.txt,
  use MIT-0) and MinGW-w64 runtime notices including winpthreads.
- R11 includes LittleFS, ESP-IDF 5.4.1, FreeRTOS and Mbed TLS texts.
  Use the Apache-2.0 option for dual-licensed Mbed TLS files. Preserve
  the FreeRTOS MIT text, applicable component notices and the composite
  newlib attribution and conditions (notices/newlib.txt).
- Both previews include notices/GPL-3.0.txt and notices/GCC-exception.txt
  (GCC Runtime Library Exception 3.1). Verify coverage per linked object
  and eligible compilation before relying on the exception. Check any
  remaining source, attribution and relinking duties independently.
- Source checkout only: Font Awesome Free 6.7.2 by Fonticons, Inc.
  ([font OFL 1.1, code MIT, applicable icons CC BY 4.0](https://github.com/FortAwesome/Font-Awesome/blob/6.7.2/LICENSE.txt)).
  Keep embedded notices. Review Inter v12 separately. The #44 retirement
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

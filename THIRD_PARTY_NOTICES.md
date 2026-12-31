# Third-party notices — working inventory

The original LICENSE and component notices remain authoritative. This is not a complete redistribution notice. See [the license audit](docs/audit/LICENSE_AUDIT.md), [dependency inventory](docs/audit/DEPENDENCY_INVENTORY.csv) and [asset audit](docs/audit/ASSET_AUDIT.md). AMY and MicroPython use MIT with component-specific exceptions to review. LVGL bindings use MIT, with fonts reviewed separately. SDL2 uses Zlib. ESP-IDF uses Apache-2.0 and component-specific terms. Exact texts and binary obligations must be completed before distribution.

## Modula native preview at 50a11c7d

Private review inventory. The following texts accompany the previews.
No third-party permission is inferred from successful compilation.

- Tulip Creative Computer, copyright 2017-2022 Brian Whitman, MIT.
  Keep the root LICENSE and original file credits. Modula contributors
  identify the original NOJU patch definitions in noju_module.c as MIT.
- AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471, copyright 2022 Brian
  Whitman and Daniel PW Ellis, MIT root text. Preserve component notices.
  The build-local header omits inherited Juno commands 0-127. Both binaries
  still include the 19-sample Gamma808 data and DX7 command strings.
  Windows additionally embeds the Gamma9001 drums blob. Rights for those
  sounds and remaining AMY data require evidence before redistribution.
- LVGL and binding tree, MIT texts included. Generated Montserrat 12, 18,
  24 and 36 px tables include Font Awesome glyphs. Resolve exact font
  sources, versions, notices and conversion terms. Windows retains bitmap
  tables from bigfont.c and smallfont.c. Review their provenance separately.
- Windows includes SDL2 2.30.9 (Zlib), Miniaudio from AMY (David Reid,
  bundled dual-option notice) and MinGW-w64 runtime notices. Complete
  runtime, bundled codec and third-party component review.
- R11 includes LittleFS, ESP-IDF 5.4.1, FreeRTOS and Mbed TLS components.
  Preserve their texts and per-file attribution. Reconcile remaining SDK,
  ROM interfaces, newlib and Xtensa runtime objects, exceptions and any
  corresponding source obligations with the exact link map before release.

The archived inventories below describe historical content. They do not
grant permission to distribute historical files or the current source tree.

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

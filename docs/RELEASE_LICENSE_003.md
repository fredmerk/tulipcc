# RELEASE-LICENSE-003 | review of retained content

[Issue #46](https://github.com/fredmerk/tulipcc/issues/46) | [Roadmap](../ROADMAP.md) | [Notices](../THIRD_PARTY_NOTICES.md)

**Hold all distribution.** Technical builds and package composition passed.
Rights and exact artifact reviews remain open. No resource was deleted,
replaced or reclassified. The new evidence consists of a [24-path ledger](audit/RELEASE_LICENSE_003.csv)
and [runtime member inventory](audit/RELEASE_LICENSE_003_RUNTIME.csv).
The [controlling inventory](audit/ASSET_INVENTORY.csv), dependency status,
gate, policy and historical evidence are unchanged.

Accepted main 0fcb38eaf62221b8bbc943119d5d2f387d81f3f8.
Clean build and archive commit 8fe7d8166707320b9d6c1c37b9e3409d587a5da4
on release-license-003, VERSION 0.0.0-dev. This subsequent report and
member inventory are outside the measured snapshot. Any new distribution
revision needs its own exact archives and checks.

## Private snapshots in bytes

| Review and build commit | Pending | source.zip | source.tar.gz | Windows.zip | R11.zip |
|---|---:|---:|---:|---:|---:|
| [#43](RELEASE_CONTENT_001.md) 9aee368ca32677ad2f20bc8dd86893a1ed058ab9 | 243 | 150415365 | 149430232 | 3784030 | 601227 |
| [#44](RELEASE_LICENSE_001.md) f362030e8a6d1425ecff004199cb065e4adfd365 | 78 | 81118972 | 80157140 | 3798465 | 624474 |
| [#45](RELEASE_LICENSE_002.md) 19f6e7d2b7aaf3aae3bd9b098289c3b23f13f379 | 24 | 46815653 | 45846222 | 3801604 | 630043 |
| #46 8fe7d816 | 24 | 46833090 | 45863342 | 3802246 | 630708 |
| Change from #45 | 0 | +17437 | +17120 | +642 | +665 |

Rechecked all twelve prior SHA-256 values read-only. New SHA-256 values
under ignored .idf/artifacts/release-license-003/lots and inside the ZIPs

~~~text
9f73bfcadc789c907ee85d187d19dc83012784a9e9be5160258af45f14347026  source.zip
a57123c304b1d4e22349501aaff59d9edc1ea4a204db82e02e28ae201bcb9918  source.tar.gz
823eabe7f0956bf0624f9c1c6ca4ebad81682f06243df2442d6bc3fad0958c21  Windows.zip
ae179c6848b7fbcabfb8c7b1ee8b37acaac08f1bcfdc95c8186c58aa9bb1368e  R11.zip
be388a7fd25d1610906bbe7af08243faff75df107037e24e7d51729003e107bc  tulip.exe
f1ef9af6cf746306804ca178ab9088024f975fcbc3c6c87b4de733f81753ab16  modula.bin
~~~

## Retentions and inherited decisions

Fred accepted #45's 54 retirements, three Windows bitmap replacements
after reviewing five screens and the font comparison, the HAL attribution,
Iowa lineage with limitations and mathematical table evidence. Keep those
decisions scoped to [#45's primary evidence](RELEASE_LICENSE_002.md).
No new VERIFIED entry or archive approval follows from those decisions.

Automatic review declined the grouped removal because it exposed upstream
font defaults and referenced resources to breakage. It also declined the
npm metadata lookup under the external contact restriction. Neither action
was retried. The owner's narrowed scope preserves all referenced resources,
VCV Rack and upstream faces. Eleven proposed inventory omissions were
reconciled with files still on disk. The ledger separates proposals from
actual KEEP_PENDING and records Git blob IDs, history and consumers.
History establishes custody only. No dangling reference was introduced.

| Pending paths | Dependency and remaining evidence |
|---|---|
| BOOT and DX7 images (2) | [BOOT instructions](../tulip/amyboardweb/static/esptool/index.html#L56) and [algorithm viewer](../tulip/amyboardweb/static/editor_dx7.js#L525) use them. Need photo and diagram rights. |
| PCB (6) | Historical schematics, panel and logo. Preserve Andy Tanguay's credit (ca966688). A move such as 2b947929 does not grant artwork rights. |
| HWCI (6) | [Dynamic references](../tulip/amyboard/hwci/hwci.py#L1282) and Tulip audio and screenshot comparisons require original fixtures. Recording and capture permissions remain open. Regeneration would change the reference. |
| Examples (4) | Sketches refer to Methodical.MID and bcla3.wav. The filesystem builders enumerate examples including vlng3.wav and vlsa3.wav even without literal references. Need MIDI and sample provenance. |
| VCV (1) | All 19 component paths preserved. AMYboard 2.0.0 plugin metadata says MIT. Confirm panel SVG terms separately. |
| LVGL (5) | Two conversion inputs and three optional inputs, detailed below. Preserve generator, Kconfig and C derivatives together. |

LVGL 9.1.1 has no new upstream delta. Keep 1 bpp sizes 12, 18, 24, 36
and upstream default 14. [Montserrat](../LICENSES/Montserrat-OFL.txt)
Medium 7.200 matches 97/97 normalized contours. Preserve credits, OFL,
conversion description and naming restrictions. Of 60 native icons,
57 match Solid and two Brands (F287, F293) under
[Font Awesome 5.9.0](../LICENSES/FontAwesome-5.9.0.txt). F8A2 is one of
69 unmatched WOFF entries. The newline is a functional keyboard token
(lv_keyboard.c lines 51, 72, 97 and 334, NOJU keyboard in noju_view.c
line 428). Disabling Pinyin does not remove that consumer. A 59-icon
subset alone would lose coverage. No verified local lv_font_conv pin,
so no new generator, substitution or claim of reproducible rasterization.
Keep this gap open for both targets. SimSun and DejaVu conversions are
disabled but have source redistribution questions. Enabled legacy Unscii
8/16 has no observed final symbols. Its older input differs from the
approved Windows bitmap work. See #45 for hashes and comparison method.

AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471 is clean. MIT code,
generated math and harmonic tables, piano envelopes and programs 256/257
remain intact. Keep Lawrence Fritts and University of Iowa Electronic
Music Studios credits. [Notebook, JSON and generator](RELEASE_LICENSE_002.md#amy-and-the-iowa-recordings)
trace the piano without authenticating original recordings or recreating
their analysis. The native profile still excludes DX7 presets and Gamma808
and Gamma9001 sample banks. Recursive checkout includes upstream content
outside that decision. Do not clear the dependency globally.

## Runtime evidence

Read the Windows relink map (identical executable) and Writes modula.map.
Hash sorted unique archive(member) names before Discarded input sections,
joined with LF without a final LF. Both lists match #45.

| Map | Archives | Pairs | Nonzero | SHA-256 |
|---|---:|---:|---:|---|
| Windows | 10 | 318 | 316 | 998bb9fe5fb2693ef5cf0b10142e9899e0a2656cc110b43cab98041c6b22cb76 |
| R11 | 46 | 598 | 508 | 5eca5d68e378b35212d4ae13bad77c85ea4f40bfbc51a2a33c0e19d8d53f28fd |

The CSV omits 162 R11 libmain.a pairs. A flag means at least one nonzero
map row in the image address range (Windows 0x140000000..0x14011ffff,
R11 0x3c000000..0x42ffffff). This screening includes imports and does
not establish that every section shipped. Hash each raw ar member without
padding. Four duplicate names in libefuse and libhal are ambiguous.
Use unique component and output basename matches in compile_commands.json
for source and initial SPDX clues. Blanks lack a direct match. Inspect
means no initial SPDX match. These clues cannot license prebuilt objects.

- Windows w64devkit 2.4.0, MinGW-w64 13.0.0. Nonzero/selected counts
  mingw32 19/20, mingwex 26/26, winpthreads 9/9. Also account for crt2,
  crtbegin and crtend outside the pairs. Preserve composite notice
  9ac4176f91a5bddbaac7b57b4a981cdc3d1ad06b37e1abf5e978f98b8cf9f8c6,
  pthread permissive notices, public domain math distinctions, powi
  ZPL 2.1 and gdtoa Lucent credits. Composite FIXME text does not settle
  Cephes applicability. Finish mapping startup and exceptional static
  objects before signing off. Preserve SDL 2.30.9 Zlib and miniaudio
  0.11.21 MIT-0 notices.
- GCC 15.2.0 Windows 2/3 (_chkstk_ms and emutls, _ctors selected only).
  [#45 sources](RELEASE_LICENSE_002.md#runtime-review) identify Exception
  3.1 in cygwin.S, libgcc2.c, emutls.c and crtstuff.c. Both packages
  carry GPLv3 and exception SHA-256
  9d6b43ce4d8de0c878bf16b54d8e7a10d9bd42b75178153e3af6a815bdc90f74.
  Verify eligible compilation and object coverage separately.
- Xtensa esp-14.2.0_20241119 GCC 14.2.0, esp32s3/no-rtti libgcc
  1/18. _sqrtf.o (2768 bytes, SHA-256
  8f5506a284032a52be5afe4bc5e188925faff519baaefedfba716090d0c4581e)
  identifies ieee754-sf.S. Exact source terms still missing locally.
  libstdc++ 16/17 also needs coverage. No -flto or -fplugin found in
  1282 recorded build commands. This alone cannot prove eligibility.
  Resolve source supply and any applicable relinking duties before
  release if grants or exceptions do not cover the linked combination.
  Separate libxt_hal 4/5 retains accepted MIT evidence and text.
- newlib 4.3.0 nano C 51/84, math 28/28 and 13 mapped IDF wrapper
  pairs. Preserve per-file credits and restrictions in newlib.txt
  422aa40293093fb54fc66e692a0d68fd0b24ed5602e5d1d33ad05ba3909057e9.
  Entries 21/22 are Linux specific. Check remaining target-specific
  objects against their source before concluding on obligations.
- ESP-IDF 5.4.1 4c2820d377d1375e787bcef612f0c32c1427d183. Among 346
  nonzero external pairs, initial tags give 226 Apache-2.0, eight MIT,
  one BSD-3-Clause, 102 without unique header evidence and nine to
  inspect. Five of nine have Apache prose (debug_helpers_asm, NVS
  item hash list, LEDC, Boya and ISSI). Retain ubsan two-clause and
  Cadence xtensa_intr MIT texts. Confirm panic_handler_asm and NVS
  partition lookup without explicit header grants. Preserve Apache
  and applicable NOTICE or modification statements, FreeRTOS 10.5.1
  MIT, Mbed TLS 3.6.2 Apache option where dual, TLSF and LittleFS 2.8.1
  BSD-3-Clause. Retain disclaimers and conditions with binary materials.
  No blanket conclusion on unmatched or ambiguous members.

## Validation record

From the clean build revision with the documented Windows environment,
use [the existing pack recipe](audit/RELEASE_LICENSE_002_PACK.md) with
the new private directory, exact build SHA above and unchanged cached
TLSF evidence. No SDK, application, font, dependency or checker changes.

~~~powershell
git diff --check
python -B tools/audit/check_licenses.py
python -B tools/audit/test_release_content.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python -B tools/test_amy_core.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
python -B tools/test_noju_controls.py release
python -B tools/test_windows_miniaudio_lifecycle.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes
$o = '.idf/artifacts/release-license-003'
git -c core.autocrlf=false archive --format=zip --output="$o/lots/source.zip" HEAD
git -c core.autocrlf=false archive --format=tar.gz --output="$o/lots/source.tar.gz" HEAD
# After staging both native ZIPs per the linked recipe
python -B tools/audit/check_licenses.py --release --artifacts "$o/lots"
~~~

- Development inventory passed (32 assets, 24 pending, one dependency,
  one gitlink). Positive and negative checker suite 11/11. Debug AMY
  including fault injection, Release controls, simulated MIDI errors,
  keyboard, menus, RGB332, audio lifecycle and C preset test passed.
  No new behavior requiring a checker test. Incremental Debug, Release,
  Writes builds passed in approximately 6, 7 and 45 s respectively.
  Existing unknown XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND warnings.
- Reused #45 visual acceptance and 48 sound cases (16 x Noise 0/3/5%).
  Unchanged sources, tooling, fonts, metrics, AMY and native payloads
  apart from metadata. Rechecked the three #45 PCM hashes and byte
  equality to #43. No new captures, sound campaign or physical test.
- Windows build identity checked. EXE 7879857 B, text/data/bss
  1066080/68512/3072 B. PE sections match #45 except 50 revision bytes
  in .rdata. Same DLL. R11 app 831808 B, 80 changed bytes confined to
  timestamp, revision, ELF digest and integrity data. Unchanged sdkconfig,
  partition table, IRAM text 70147, DRAM data/bss 11612/36976, flash
  text/rodata 551224/197392 B. No static growth or new runtime.
  Peak RAM was not measured.
- Offline image headers, checksums, digest and application ELF binding
  passed. App spans [0x10000,0xdc000) or [0x3a0000,0x46c000), fits both
  slots. Oversize rejected. Bootloader inspected only. CRC, extraction,
  notices and manifests checked. Font Awesome, Montserrat and R11 HAL
  license copies match #45 after newline normalization. Updated notices
  account for textual changes. No binaries or private evidence published.

## Release decision matrix

Real --release exited **1**. Composition passed. The checker reports
24 source assets, unresolved AMY across scopes and missing or stale
artifact reviews across scopes. Runtime and font review details above
are evidence gaps outside the checker's itemized native errors.

| Scope | Verdict | Required before distribution |
|---|---|---|
| Git source | HOLD | Resolve all 24 paths and dependency scope. Keep historical content private. |
| Local ZIP and tar.gz | HOLD | 1879 blobs and one gitlink, symlinks preserved, no AMY tree. Resolve source findings and review both exact digests. |
| Future GitHub tag downloads | Unassessed, HOLD | Only after separate authorization, fetch both formats, verify commit, paths, bytes, links, modes, gitlink handling and notices. Record actual hashes and review separately. |
| Recursive checkout | HOLD | Includes AMY banks and original data outside the native evidence. Establish rights separately. |
| Windows Release (19 files) | HOLD | AMY scope, native LVGL, GCC and MinGW including pthreads, then exact ZIP review. |
| TULIP4_R11 Writes (20 files) | HOLD | AMY scope, native LVGL, Xtensa GCC and C++, newlib and IDF exceptions, then exact ZIP review. |

No observed build regression. The missing converter blocks independent
font reconstruction. Missing rights evidence cannot be cured by an
archive signature. Recommend Fred accept this evidence record only,
preserve all disputed files in place and keep distribution suspended.
Decide separately whether to authorize a future offline source and tool
provenance review, prioritizing F8A2 and the mapped runtime exceptions.
No new source disposition, integration, tag, hardware, installation,
#13 action or release is implied.

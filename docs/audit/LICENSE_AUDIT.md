# License audit

The [#48 report](../LICENSE_RUNTIME_001.md) and [runtime inventory](LICENSE_RUNTIME_001.csv) supplement #46
for the #47 binaries. They record source matches and candidate terms.
Approval status is unchanged. Keep the MinGW and newlib file-specific supplements
with their respective package notices. Both targets await review.

See the [#46 report](../RELEASE_LICENSE_003.md) and [runtime evidence](RELEASE_LICENSE_003_RUNTIME.csv).

The [#46 ledger](RELEASE_LICENSE_003.csv) retains the initial proposals
and records actual scope separately. Only the actual column describes
the working tree. The controlling inventory remains ASSET_INVENTORY.csv.
At #46 all 24 remained pending. [#47](../LICENSE_LVGL_001.md) retires two unused conversions and
replaces three local generation inputs with hash-checked external originals.
19 entries remain pending, none of them LVGL inputs. Generated C
font data require separate review. No status promotion.

See the [#45 review](../RELEASE_LICENSE_002.md),
[78-path ledger](RELEASE_LICENSE_002.csv),
[previous evidence and decisions](../RELEASE_LICENSE_001.md)
and the [243-path disposition ledger](RELEASE_LICENSE_001.csv).

The historical inventory and notice records for the MicroPython retirement
are indexed in [Stage E4](../MICROPYTHON_RETIREMENT_E4_RESULTS.md).

Status: not completed. No license clearance is implied.

Inventory each component, including vendored files, nested submodules, build tools, runtime libraries, generated code, fonts, samples, presets, images and documentation. Record exact revision, upstream URL, license evidence path, copyright, modifications, linking/distribution model, obligations and review status. Check source and binary distribution separately.

| Component | Revision | License evidence | Status |
|---|---|---|---|
| Tulip | baseline commit in README | Root and per-file notices to inspect | Pending |
| AMY | a3bd14b6c6594ac01ee075e30e07c511bb89c471 | Pinned tree and assets to inspect | Pending |
| MicroPython | 82e69df33e379bf491bea647e217d6d56c5b8090 | Pinned tree and nested dependencies to inspect | Pending |
| TinyCC | 97a6d8c75f40fd7eaf7646c131e65023fb3f01ec | Pinned tree and linking model to inspect | Pending |
| SDL2 | 2.30.9 per upstream build | Archive notices to verify | Pending |
| ESP-IDF, LVGL, ulab, toolchains and other dependencies | Resolve exact versions | Pending inventory | Pending |

Verify pins against baseline tree before relying on them. Evaluate SPDX/REUSE and ScanCode after reviewing their own provenance and licenses. No blanket relicensing or automated clearance.

## Evidence review — 2026-12-06

Status: partial; no distribution clearance. Direct gitlinks verified against audit branch tree df08b3d84f6640bd2f6350f1bd67f13a4e4edc5c.

| Component | Evidence path | Observed license | Remaining work |
|---|---|---|---|
| Tulip | LICENSE | MIT, Brian Whitman 2017–2022 | Per-file exceptions |
| AMY | pinned LICENSE | MIT, Brian Whitman and Daniel PW Ellis 2022 | Assets and embedded third parties |
| MicroPython | pinned LICENSE | MIT, Damien P. George 2013–2024, exceptions listed | Nested dependencies and actual linkage |
| TinyCC | pinned COPYING | LGPL 2.1 text | Per-file version terms and distribution obligations |
| LVGL bindings | lv_binding_micropython_tulip/LICENSE | MIT, LVGL 2019–2021 | Core and embedded libraries separately |
| LZ4 | lv_binding_micropython_tulip/lvgl/src/libs/lz4/LICENSE | BSD-2-Clause | Build inclusion |
| pycparser | lv_binding_micropython_tulip/pycparser/LICENSE | BSD-3-Clause | Build/distribution scope |
| PLY 3.10 | lv_binding_micropython_tulip/pycparser/pycparser/ply/LICENSE | BSD-3-Clause | Build/distribution scope |
| ulab | tulip/shared/ulab/LICENSE | MIT | Per-file review |
| xcc700 | tulip/shared/3rdparty/xcc700/LICENSE | MIT | Per-file review |
| Web esptool | tulip/amyboardweb/static/esptool/license.md | MIT | Bundled dependencies |
| SDL2 macOS | tulip/macos/SDL2.framework/Versions/A/Resources/License.txt | Zlib | Exact binary version and Windows archive separately |

### LIC-001 — TinyCC

Pinned upstream: https://github.com/TinyCC/tinycc/blob/97a6d8c75f40fd7eaf7646c131e65023fb3f01ec/COPYING . The macOS Makefile conditionally adds libtcc.a to LDFLAGS when present, for runtime C DSP plugins. This establishes a static-link build option, not proof that any released binary contains it. Review LGPL 2.1 sections 4–6, source and relinking provisions, actual release artifacts and other targets. Do not approve affected releases until resolved.

### LIC-002 — MicroPython

Pinned upstream: https://github.com/micropython/micropython/blob/82e69df33e379bf491bea647e217d6d56c5b8090/LICENSE . Root Tulip notice cites 2013–2022 while pinned upstream cites 2013–2024. Review notice completeness. Upstream inventory labels crypto-algorithms NONE; investigate actual file terms and inclusion rather than infer infringement.

### LIC-003 — AMY audio assets

Pinned manifest: https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/sounds/gamma9001/manifest.json . 155 entries; banks: Roland TR-808, Roland TR-909, Linn 9000, Univox Micro Rythmer 12, Tokyo Synthetics, 80s Power Kit, Percussion, Acoustic Percussion, Extras. Manifest fields: bank, bank_name, name, file, root, frames, seconds. No explicit license or original recording provenance field. Shared tulip.mk generates and links amy/build/drums_bin.c from Gamma9001. Desktop build inclusion is specified; inspect actual binary and firmware packaging separately. AMY root MIT alone is insufficient evidence of rights in third-party recordings. Obtain provenance and redistribution permissions or replace with cleared assets. No infringement established.

### Next checks

Review recursive dependencies, asset origins, fonts, ESP-IDF and Windows toolchain notices, release packaging and link maps. Preserve all original notices. No source changes, dependency changes or release approval in this pass. Automated checks remain planned, not installed.

## Recursive dependency inventory — first pass

[DEPENDENCY_INVENTORY.csv](DEPENDENCY_INVENTORY.csv) records 27 nested gitlinks: all 22 direct MicroPython children and five children of its pinned Pico SDK. Pinned AMY and TinyCC trees contain no gitlinks. The three top-level gitlinks remain recorded above. The Windows build baseline reports 85 recursive entries; this partial inventory accounts for 30 including the three roots, leaving 55 entries to reconcile. The exact counting convention must be checked against the local recursive status log. Fifteen child license indications come from the pinned MicroPython LICENSE summary, not independent upstream clearance; seven direct children remain unknown. All linkage fields remain unverified. Pico SDK nested upstream URLs are candidates pending .gitmodules verification. One remote tree retrieval failed; no absence of children is inferred from that failure. No dependencies removed or modified. Prioritize BTstack and CYW43 terms, BSD-4-Clause advertising obligations, axtls build exceptions, and target-specific inclusion. Use local recursive status and link maps for final reconciliation; do not infer runtime inclusion from checkout presence.

## Inventory reconciliation and additional pinned evidence

The earlier 30/85 count is historical. DEPENDENCY_INVENTORY.csv now contains 85 rows including the three direct gitlinks, reconciled against the user's recursive status. ASSET_INVENTORY.csv records 439 main-tree assets. Neither inventory is clearance. LICENSE_POLICY.md and tools/audit/check_licenses.py were committed at c6fee76; local execution and CI result pending.

| Component | Exact evidence inspected | Conclusion / remaining work |
|---|---|---|
| LodePNG | tulip/shared/lodepng.h header, version 20220109, copyright 2005–2022 Lode Vandevenne | Zlib-style terms; preserve notice and mark altered sources. Separate LVGL copy requires its own check. |
| miniaudio | AMY pinned src/miniaudio.h header, v0.11.21 2023-11-15 | Header states public domain or MIT-0 choice; inspect full end-of-file license and embedded components before clearance. |
| SDL2 | https://github.com/libsdl-org/SDL/blob/release-2.30.9/LICENSE.txt | Zlib text inspected for release tag; actual Windows archive and any bundled third-party notices still verify. |
| ESP-IDF | https://github.com/espressif/esp-idf/blob/4c2820d377d1375e787bcef612f0c32c1427d183/LICENSE | Apache-2.0 root text inspected at baseline revision; component-specific terms, binary blobs and notices remain. |

Remaining blockers: exact transitive dependency license texts, AMY sample rights, fonts and other assets, toolchain redistributables, generated content, source/binary packaging and human review. External provenance references in ASSET_AUDIT.md remain leads until independently matched to files. No legal clearance, no new dependency installed. Obtain maintainer evidence where repository cannot establish rights. Treat unresolved source-distribution rights as well as binary release rights seriously. Local tool approval requires exact package provenance, checksum, license and dependency obligations; no blanket approval for Ruff/LLVM/Cppcheck. See CODEX_AUDIT_MISSION.md for local evidence collection.

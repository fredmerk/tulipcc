# Artistic asset audit — 2026-12-06

Status: preliminary inventory, not redistribution clearance. Tulip audit-baseline and AMY pinned a3bd14b6c6594ac01ee075e30e07c511bb89c471. Recursive Git trees returned non-truncated; filename screening is not exhaustive (generated arrays, embedded media, metadata and nested submodules need further review). No assets or licenses changed.

| ID | Resource / path | Distribution evidence | License/provenance status |
|---|---|---|---|
| LIC-003 | AMY sounds/gamma9001, 155 WAVs, nine banks | tulip/fs_create.py generates drums.bin for ESP32 drums partition; shared/tulip.mk desktop generated C; shared/py/patches.py identifies TR-808 ROM bank | Manifest lacks explicit provenance/license fields; obtain per-bank or per-file rights |
| ASSET-002 | AMY sounds/HS-TR-808-Drums.sf2, partial_sources, wavetables, sleepwalk media | Repository presence; exact generated outputs and runtime inclusion pending | Unknown; trace generators and source recordings |
| ASSET-003 | AMY presets and Tulip shared/py/patches.py | Patch names and drum mapping confirmed; parameter data provenance pending | Distinguish original parameter sets, copied banks and recordings |
| ASSET-004 | LVGL scripts/built_in_font/Montserrat-Medium.ttf and FontAwesome5-Solid+Brands+Regular.woff | lv_font_montserrat_36.c generation comment explicitly combines both; ESP32 retained object report | Expected OFL 1.1 font terms; exact version, notices and conversion conditions pending |
| ASSET-005 | LVGL scripts/built_in_font/SimSun.woff | Source repository; binary inclusion unverified | High priority: commonly proprietary family; exact file rights unknown |
| ASSET-006 | LVGL DejaVuSans.ttf, unscii-8.ttf; other compiled font arrays | Source presence; exact variants and generated mappings pending | Verify variant-specific terms |
| ASSET-007 | assets/fonts Inter v11/v12 and Font Awesome TTF/WOFF/WOFF2 | Website/source assets; packaging pending | Expected OFL font terms; exact notices pending |
| ASSET-008 | tulip/fs/tulip/ex/{bcla3,vlng3,vlsa3}.wav; amyboard equivalents and Methodical.MID | fs_create.py includes WAV and MID in system image | Recording and composition provenance unknown |
| ASSET-009 | tulip/fs/tulip/ex/bunny_bounce/pix, planet_boing/pix, ex/g, im/tiny_town | fs_create.py includes PNG; inspected bunny_bounce.py and planet_boing.py load sprites and have no explicit credit lines | Identify artists and licenses; do not infer source from filenames |
| ASSET-010 | assets/img, docs/pics, docs/amyboard/img, third-party logos | Source/website presence; runtime inclusion unverified | Photos, screenshots, diagrams and trademark permissions need separate review |
| ASSET-011 | AMY tests/ref WAVs and experiment media | Repository/test scope; release inclusion unverified | Trace generated references and any third-party source material |

## Evidence and next actions
- tulip/fs_create.py copies PNG, WAV, MID and other permitted extensions from filesystem tree into system image; actual release artifacts still need inspection. It also generates Gamma9001 drums.bin.
- tulip/shared/py/patches.py explicitly documents GAMMA9001 TR-808 ROM data for all targets and lists patch names. Names alone do not prove copied protected content.
- lv_binding_micropython_tulip/lvgl/src/font/lv_font_montserrat_36.c identifies both source fonts in generation options.
- Preserve upstream notices and history. Obtain exact license texts and provenance from maintainers or original sources; check binary/source redistribution, font conversions, attribution and trademarks. Unknown does not mean infringement. Do not approve new releases containing unresolved resources. Consider independently created or explicitly redistributable replacements in a later branch, not during audit. Source-only assets also need clearance; omitting from binary is insufficient for a public source distribution.
- Next: per-file manifest with hashes, author, source URL/revision, license evidence, transformation, target and distribution status. Audit generated AMY headers, frozen modules, filesystem and desktop release packaging. No legal clearance claimed.

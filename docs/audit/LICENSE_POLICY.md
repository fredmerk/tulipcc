# Permanent license control

Preserve upstream LICENSE and all notices. Before introducing third-party code, assets, fonts, tools or dependencies, verify exact provenance, license, compatibility and source/binary redistribution obligations. Unknown means stop and seek review. Do not mark VERIFIED without human review and evidence.

Run from repository root: python tools/audit/check_licenses.py
Stage inventory and asset changes before checking: the checker reads the Git index. CI checks the committed index. Legacy baseline f4a56ba455c795659d1e9ce2330cedde699f2f9c is immutable; its unresolved assets are grandfathered for development only. New or modified recognized assets and direct gitlinks require VERIFIED inventory records. Asset inventory binds exact Git blob IDs. Dependency inventory includes nested gitlinks, but automatic comparison currently covers only direct gitlinks. Nested changes require manual recursive verification. File-extension coverage is incomplete: generated C arrays, embedded assets, source snippets, new external tools and unrecognized extensions require manual review. A VERIFIED label is not independently authenticated; require human PR review. Do not edit the baseline or checker to bypass review.

Release: python tools/audit/check_licenses.py --release
This intentionally fails closed until full source and binary inventories, notices and redistribution obligations are reviewed and a real release gate is implemented. No release authorization is implied by development CI. Branch protection and release workflow integration are pending. CI uses the previously reviewed pinned MIT checkout action; full history is needed for baseline comparison. No external scanner installed.

Historical initial inventory (see [current distribution review](../RELEASE_FINAL_001.md) for the reduced tree). 439 tracked main-tree files, all initially PENDING. Submodule assets, generated artifacts and build dependencies remain subject to separate review. Dependency inventory: 85 recorded recursive entries; exact license and linkage verification remains incomplete.

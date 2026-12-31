# Permanent license control

Preserve upstream LICENSE and all notices. Before introducing third-party code, assets, fonts, tools or dependencies, verify exact provenance, license, compatibility and source/binary redistribution obligations. Unknown means stop and seek review. Do not mark VERIFIED without human review and evidence.

Run from repository root: python tools/audit/check_licenses.py
Stage inventory and asset changes before checking: the checker reads the Git index. CI checks the committed index. Legacy baseline f4a56ba455c795659d1e9ce2330cedde699f2f9c is immutable; its unresolved assets are grandfathered for development only. New or modified recognized assets and direct gitlinks require VERIFIED inventory records. Asset inventory binds exact Git blob IDs. Dependency inventory includes nested gitlinks, but automatic comparison currently covers only direct gitlinks. Nested changes require manual recursive verification. File-extension coverage is incomplete: generated C arrays, embedded assets, source snippets, new external tools and unrecognized extensions require manual review. A VERIFIED label is not independently authenticated; require human PR review. Do not edit the baseline or checker to bypass review.

### Release evidence

From a clean checkout with AMY initialized at the recorded pin, run

```powershell
python -B tools/audit/test_release_content.py
python -B tools/audit/check_licenses.py --release --artifacts $dir --reviews $decisions
```

Both native archives must include notices/GPL-3.0.txt and
notices/GCC-exception.txt. R11 must also include notices/newlib.txt.
Include LICENSES/Montserrat-OFL.txt and LICENSES/FontAwesome-5.9.0.txt
on both targets and LICENSES/Xtensa-HAL.txt on R11. The gate matches
these against the checkout, including when manifests are recomputed.
Compare the extracted texts with the toolchain copies during review.

Use a dedicated directory with only source.zip, source.tar.gz, Windows.zip
and R11.zip. Use unprefixed Git exports of HEAD with core.autocrlf=false.
For a GitHub download check the tag's commit and strip only its common
directory prefix for the tree comparison. Retain the original download
and its digest for review. The local comparison cannot attest to an
unpublished GitHub download. Review LFS behavior, symlinks, gitlinks,
other source downloads and any additional release assets separately.
Never replace the published archive with a sanitized local subset.

The two binary manifests use the private preview layout. Strict member
lists, hashes, notices, clean identities and excluded-content checks live
in [release_content.py](../../tools/audit/release_content.py). Review a
layout change before using it. Each pending inventory file in the source
tree blocks source clearance. The binary check looks for complete pending
files and also checks individual original commands, both kit variants,
samples and compiled maps from the pinned inputs. A match blocks the
target. Transformed assets, generated code, fonts, hardware SDK and runtime
obligations still require human evidence for the exact archives. Unknown
dependencies block all applicable scopes. The only current gitlink is AMY.

The optional external JSON file records independently reviewed decisions.
Omission produces diagnostics and fails. Its keys are source, Windows
and R11. Each object needs a named reviewer, approved set to true, sha256
mapping each exact filename to its lowercase digest and evidence mapping
every topic in SUBJECTS to the corresponding maintainer issue comment
or commit URL in this repository. Never generate decisions from results.
Verify reviewer identity, authority, decision contents, license texts,
scope and corresponding source manually before supplying that file.
The checker verifies references structurally and binds them to bytes.
It does not authenticate a reviewer or establish rights. A decision cannot
override unresolved inventory records, missing members or excluded content.
No release authorization is implied by CI or by this check. Preserve
the immutable development baseline and all upstream notices.

Historical initial inventory (see [current distribution review](../RELEASE_FINAL_001.md) for the reduced tree). 439 tracked main-tree files, all initially PENDING. Submodule assets, generated artifacts and build dependencies remain subject to separate review. Dependency inventory: 85 recorded recursive entries; exact license and linkage verification remains incomplete.

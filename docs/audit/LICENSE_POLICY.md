# Permanent license control

Preserve upstream LICENSE and all notices. Before introducing third-party code, assets, fonts, tools or dependencies, verify exact provenance, license, compatibility and source/binary redistribution obligations. Unknown means stop and seek review. Do not mark VERIFIED without human review and evidence.

Run from repository root: python tools/audit/check_licenses.py
Stage inventory and asset changes before checking: the checker reads the Git index. CI checks the committed index. Legacy baseline f4a56ba455c795659d1e9ce2330cedde699f2f9c is immutable; its unresolved assets are grandfathered for development only. New or modified recognized assets and direct gitlinks require VERIFIED inventory records. Asset inventory binds exact Git blob IDs. Dependency inventory includes nested gitlinks, but automatic comparison currently covers only direct gitlinks. Nested changes require manual recursive verification. File-extension coverage is incomplete: generated C arrays, embedded assets, source snippets, new external tools and unrecognized extensions require manual review. A VERIFIED label is not independently authenticated; require explicit recorded human review. Do not edit the baseline or checker to bypass review.

### Who decides

Fred, the named maintainer, may review the evidence personally or designate a
named reviewer. Record the decision and any delegation in a maintainer issue
comment or commit. External review is optional unless Fred determines that a
legal doubt requires specialist advice. Hold unresolved questions. Fred can
accept a documented gap in historical traceability where the grant and its
applicability are otherwise supported. No risk acceptance supplies missing
rights. An evidence check, policy change, integration or prior acceptance of a
report never authorizes distribution. Distribution still requires a separate
explicit decision by Fred.

### Single candidate review

Use the trusted checker from the policy revision. Run it from the root of the
clean **candidate** checkout at the exact application or export commit, with
its clean pinned AMY checkout. Identify both revisions in the review. Run the
inventory and composition checks even without a decision. The following PowerShell command checks Windows.

```powershell
python -B $checker --scope Windows --artifacts $windowsOnly
```

Add `--reviews $decision` only to check a real recorded human decision.
A missing decision fails. This separate check never replaces or changes the
result of the four-archive `--release` check. The modes are mutually exclusive.
A single-target result cannot be used for any other distribution.

| Scope | Candidate and minimum proof |
|---|---|
| Windows / R11 | Directory with only Windows.zip or only R11.zip, respectively. Review actual linked objects, generated data, notices, runtime terms, manifest and exclusions. Use the same strict native checks as the global gate. |
| source | Both source.zip and source.tar.gz only. Compare complete tracked blobs of HEAD. Establish that dependency bodies are absent, including any vendored copies. Review gitlinks and all shipped assets. Every pending parent asset blocks. |
| recursive | No artifact argument. Only the exact tracked parent and AMY trees, excluding history, ignored and untracked files. Digest key `tracked-trees` is SHA-256 of the concatenated raw `git ls-tree -rz HEAD` outputs, parent then AMY. Requires full dependency verification and no pending parent assets. No inference from binary exclusions. |

The only dependency modelled is the current direct AMY gitlink. Additional or
nested dependencies require a new review model. The existing baseline and
inventory checks always apply. The historical pending AMY entry stays pending.
For native and export scopes only, separately establish the rights to every
included dependency input and prove what is absent. A missing license for an
included element blocks that scope. Review source-to-binary transformations,
not just file names or failed byte searches. Uncertain boundaries fail closed.

Use the same review fields and repository evidence URL rules as below, with
exactly **one** top-level key matching the scope. Include the following in
that decision in addition to reviewer, approved, sha256 and evidence:

- `scope` (same key), `revision` (full candidate HEAD) and `amy` (full gitlink).
- In `evidence`, retain every original topic for the target (source topics for
  recursive, with the archives topic identifying the tracked tree pair). Add `inputs` for the exact inventory or link and generation
  records, `rights` for applicable grants, terms, credits and fulfillment,
  and `absence` for exclusions and how they were tested (except recursive,
  which covers everything). Add `decision` pointing to the explicit human
  attestation for these exact findings, identifiers and digests. A reviewer
  other than Fred also needs `delegation` pointing to Fred's designation.
  Reject duplicate fields, unknown topics and incomplete or uncertain evidence.

One human comment may cover all topics by explicitly adopting referenced
evidence. Verify the author's identity, authority, actual decision and the
contents of each reference manually. URL syntax alone cannot do this. Never
supply an approval record if anything remains unresolved. Scoped records cannot be
reused in the global review file. Any change of scope,
pin, candidate revision or bytes needs fresh review.

### Windows decision requested separately after policy review

Use [#50](https://github.com/fredmerk/tulipcc/issues/50#issuecomment-8265542303)
and its [input list](LICENSE_WINDOWS_001_AMY.csv) and [member list](LICENSE_WINDOWS_001_ZIP.csv).
Only Windows.zip, 3,808,745 bytes, SHA-256
`12b469f7e3f0d973ade237fde2eed3433c440778773c93cd1804c23b873375bd`,
application 8e5f8912be034fdc511f1dd9d2546341d828ecdf,
AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471. Do not relabel or rebuild.

**Question for Fred.** After checking the cited evidence, do you accept the
Windows-only AMY inputs, Iowa chain and exclusions, GCC eligibility and other
runtime terms, both font reviews, linked content, notices and exact ZIP, or
which point remains unresolved? Record the scope and exact identifiers with
the decision. No decision is recorded here. Global AMY, R11 (including
srand48 binary rights), the 19 source assets and distribution remain on hold.

### Global release evidence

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

The separate JSON file records actual human decisions by Fred or his designee.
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

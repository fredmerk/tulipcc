# Permanent license control

Preserve all applicable licenses, source obligations, credits and
[notices](../../THIRD_PARTY_NOTICES.md). Review third-party inputs before introduction.

## Decide once within scope

* **Accepted.** Reuse established rights for original Modula work and reviewed
  components. Match identity, version or digest, origin, license, transformations,
  use, distribution scope and obligations. A project commit alone changes no
  component grant. Recheck only changed conditions.
* **Documentary reservation.** Fred can explicitly accept missing historical
  hashes, generation steps or secondary records when the grant, applicability
  and compliance are established. Reuse that decision within its limits.
  Keep the [Iowa and supplier reservations](https://github.com/fredmerk/tulipcc/issues/49#issuecomment-8265343287)
  closed under those conditions.
* **Blocked.** Hold incompatible use, missing rights, unmet terms, unverified
  new dependencies, invalidated evidence or uncertain inclusion. Limit the
  hold to affected scopes only where separation is demonstrated. A reservation
  cannot supply permission. Continue independent work.

Fred or a named delegate records the evidence, scope and decision in a maintainer
issue comment or commit. Require evidence and human review for VERIFIED.
External advice is optional at Fred's discretion. Component rights can persist.
Check composition on each actual candidate. Only Fred can separately authorize
distribution of a specific version.

## Development

Stage changes and run `python -B tools/audit/check_licenses.py` from the repository root.
The index check binds [assets](ASSET_INVENTORY.csv) to blobs and direct
[dependencies](DEPENDENCY_INVENTORY.csv) to pins. Only unchanged legacy entries
at immutable f4a56ba455c795659d1e9ce2330cedde699f2f9c may remain pending in development.
New or changed recognized assets and direct pins require VERIFIED evidence.
Review the diff manually for changes in use, origin, terms, nested dependencies,
tools, snippets, generated arrays, embedded media and unrecognized extensions.
A label alone proves nothing.

Budget active work in seconds for routine checks, about five minutes for an
ordinary dependency, at most ten minutes per provenance question without a new
maintainer decision, and about thirty minutes for consolidated release review
excluding builds. At the limit record findings, the open question and a short
recommendation. Keep affected holds. No automatic follow-up investigation,
issue creation or approval.

## Candidate checks

Set `$checker` to the trusted check_licenses.py path. Run it from the root of the clean candidate with pinned AMY.
Record checker and candidate commits. Run composition checks even without
decisions. Missing decisions fail.

```powershell
python -B tools/audit/test_release_content.py
python -B $checker --scope Windows --artifacts $windowsOnly --reviews $one
python -B $checker --release --artifacts $four --reviews $combined
```

Use dedicated directories with exactly the listed files. Release combines
source, Windows and R11 on one HEAD, VERSION and AMY pin. Reuse the same three
scope records unchanged. Never mix candidates or add a recursive approval.

* **Windows.zip / R11.zip** use separate Windows and R11 scopes. Check linked
  and generated inputs, runtime eligibility, notices against toolchain texts,
  corresponding source and exclusions. See [package checks](../../tools/audit/release_content.py).
  Reuse unchanged bank exclusion methods and input evidence. Scan each package.
  Byte searches alone cannot rule out transformations.
* **source** requires source.zip and source.tar.gz, unprefixed Git exports
  with core.autocrlf=false matching every parent blob. Review vendored copies
  and gitlinks. No populated AMY tree. Pending parent assets block both.
  For GitHub downloads retain originals and hashes, verify commit and strip
  only the common prefix for comparison. Check LFS, symlinks and other assets
  separately. Local comparisons cannot attest to future downloads.
* **recursive** takes no artifacts. Require all tracked parent and AMY rights,
  including banks, and full dependency verification. Exclude history and
  untracked files. Hash the concatenated raw git ls-tree -rz HEAD outputs
  (parent then AMY) under tracked-trees.

Only the current AMY gitlink is modeled. Its pending status stays intact.
Require rights for every included input and evidence of absence for excluded
material. Preserve [credits and source limits](../LICENSE_SOURCES_001.md#amy-boundary).
The [Windows decision](https://github.com/fredmerk/tulipcc/issues/50#issuecomment-8266186582)
covers that ZIP alone. Changed bytes, revision, pin or scope need a matching
candidate record. Cite reusable findings without expanding old decisions.

## Decision file

Use JSON keyed by the selected scope or all three release scopes. Each object
has scope, revision (full HEAD), amy (full pin), reviewer, approved (true),
sha256 (exact names to lowercase digests) and evidence. Map each target topic
in SUBJECTS (source for recursive), plus inputs, rights, decision, absence
(except recursive) and delegation (unless Fred) to issue comment or commit
URLs in fredmerk/tulipcc. One comment may expressly adopt multiple findings.
Verify authority, contents, identifiers and applicability manually. The tool
checks structure and bytes only. Never generate approvals from check results.

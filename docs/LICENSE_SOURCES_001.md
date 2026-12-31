# LICENSE-SOURCES-001 | Source decision for #53

Base 0ff93f6bf0ea7d0af6735a2337cc1318f513ac76 (#52). Hold all distribution.
The [matrix](audit/LICENSE_SOURCES_001.csv) identifies each of the 19 unchanged files by
Git blob, SHA-256 of Git bytes, last content commit, consumer and proposed action.
All match the [upstream tree](https://api.github.com/repos/shorepine/tulipcc/git/trees/44e5024d570fa1e6c401ff2c6f42c53d55443b50?recursive=1)
and [#46 baseline](audit/RELEASE_LICENSE_003.csv). The accessible Tulip sources were
reviewed. Some earlier provenance records are unavailable. The [Tulip MIT notice](../LICENSE)
covers the software and associated documentation. A matching file or a commit author
alone cannot establish permission for third-party material. For additions, missing
historical paperwork can be technical debt only where rights and compliance are supported.
The #49 Iowa and corroborated supplier reservations do not extend to unidentified samples.

| Scope | Present and absent | Decision |
|---|---|---|
| Parent Git tree | All 19, local AMY copies below, gitlink to AMY. History outside review | Hold. Resolve each applicable grant |
| source.zip | Every parent blob, no populated submodule | Hold. Same rights plus exact archive review |
| source.tar.gz | Same files, distinct container and digest | Hold. Review both digests together |
| Recursive tracked checkout | Parent and all 588 AMY files at pin | Hold separately. Full AMY review missing |
| Windows #50 and Writes #52 | Native subsets only, historical private witnesses | No new native decision. Rebuild together later |

## Source credits and decisions

* **Grant review (2).** Retain these credits and notices. For
  [Nurykabe MIDI 01](https://ccmixter.org/files/Nurykabe/10176), credit Morusque
  (Nurykabe), 2007, Methodical.MID, [CC BY 3.0 Unported](https://creativecommons.org/licenses/by/3.0/legalcode.en).
  Keep the attribution, URI, licence and disclaimers, identify adaptations, avoid
  endorsement or additional restrictions. The item lists midi/Methodical.MID at 13.31 KB.
  The 13,625-byte file matches the rounded size and the sketch credits Nurykabe.
  Unchanged from Tulip. Original archive identity and earlier edits remain unconfirmed.
  No media fetched. Fred can assess this indirect match. If in doubt, hold.
  For the [AMYboard 2.0.0 plugin](../tulip/vcvrack/plugin.json), Shore Pine Sound Systems,
  retain the [MIT terms and attribution](../LICENSE). Commits f7d94635, 066962b6 and
  70eeb715 tie the seven-rectangle panel to the plugin. No embedded images or fonts.
  This conclusion excludes the Rack SDK.
* **Technical review (2).** Basic test signal and palette capture have identifiable
  generators. The 1024 x 600 screenshot has 256 sampled grid colours. Check the legacy
  glyphs separately from #47. Confirm ownership and terms for these generated outputs
  before treating missing build records as historical gaps.
* **Unresolved (15).** Keep all fixtures, including the four remaining recordings.
  Synth settings identify inputs but cannot license recordings. Preserve all examples.
  For the three unidentified WAVs require recording grants or separately commissioned
  original equivalents with playback and loop checks. For the eight images, first
  consider a single original boot guide or a stable official reference after checking
  offline needs. No removal authorised here. Each companion schematic (AMYboard and
  r6-r8) contains library notices including Ultra Librarian restrictions. Check actual
  parts before relying on any change to the rendered images alone.

Matrix paths use static/ and sketches/ under tulip/amyboardweb/ and test scripts under
tulip/amyboard/hwci/ (see the script locations in the tree). FS denotes both
tulip/amyboard/amyboard_fs_create.py and tulip/fs_create.py using extension filters.
A missing literal reference does not prove disuse. These assessments change no status.

## AMY boundary

[Pin a3bd14b6c6594ac01ee075e30e07c511bb89c471](https://github.com/shorepine/amy/tree/a3bd14b6c6594ac01ee075e30e07c511bb89c471)
has [MIT terms](../LICENSES/AMY.txt), copyright 2022 Brian Whitman and Daniel PW Ellis.
Retain this exact notice for original code and documentation, including patch excerpts.
SHA-256 24f69d88f2f1870d6be248ffc116500cc023de604b8523716daa6293fccacace.

* Parent copies include ten identical documents listed in
  [the vendor record](../tulip/server/refdocs/amy/_VENDORED_FROM.txt), the matching DX7
  image, shared conduct text and generated tulip/shared/amy_kwmap.h. Both
  sync_amy_docs.py and gen_amy_kwmap.py pass --check. Check the musical example in
  billie_jean.md separately before redistribution. The parent also includes
  docs/pics/music.mov with audio and video outside the 19-file list. Require applicable
  rights or propose official references for nonessential examples. Preserve sync checks.
  The inventory alone cannot clear embedded media, CAD archives or the legacy macOS SDL2 framework.
* Exact #51 fingerprints found no Juno/DX7 commands, kits, Gamma808/Gamma9001 PCM or
  compiled maps in the 1,890 parent blobs at base. This does not detect transformed or
  compressed variants or establish permission for other content.
* Recursive adds default-dx7-patches.bin, juno.py, src/patches.h, Gamma808,
  Gamma9001 and tiny PCM headers, sounds/HS-TR-808-Drums.sf2 and 326 WAVs
  (183 sounds, 140 tests, 3 experiments), plus artwork, sleepwalk media, MP4s and
  WASM binaries. Conversion scripts in docs/gamma9001 identify Koblo Tokyo, Korg
  AG-10 Power Kit and HS TR-808 sources. They confer no redistribution rights.
  Hold these banks and media pending explicit terms and credits. The Iowa/piano and
  256/257 evidence in [#50](LICENSE_WINDOWS_001.md) and [#52](LICENSE_R11_001.md)
  covers only their documented uses.

## Recommendation

Ask Fred to review the two grant matches first and select one original boot guide
as the first possible replacement. Keep recursive distribution suspended. Prefer full
non-recursive exports once parent rights are established. Under [#51](audit/LICENSE_POLICY.md)
each applicable pending entry still blocks its scope. Global release also requires
global AMY resolution. No omission, automatic approval or exception is proposed.
After clearance and separate authority, use one version, clean commit and common tag,
build Windows and Writes and export both exact containers from it. Review all new
digests and evidence together before any distribution. See #53 for private run results.

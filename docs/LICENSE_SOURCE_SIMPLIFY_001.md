# LICENSE-SOURCE-SIMPLIFY-001 | Source notices and review

Base bcedc4d65dd93746b3845ecc6ea83c818af18e2e. The [19-row ledger](audit/LICENSE_SOURCES_001.csv)
gives exact paths, Git IDs, SHA-256 values and consumers. All 19 files are still
present and pending. [#53](LICENSE_SOURCES_001.md) records the evidence and limits.
The previous refusal of grouped removal and the preservation of referenced files
remain in force. Removing an inline dependency changes neither the Git tree's
ownership nor the rights needed for the retained copy.

## Source notices to retain

* **AMYboard 2.0.0 for VCV Rack**, Shore Pine Sound Systems.
  The [component declaration](../tulip/vcvrack/plugin.json) specifies MIT.
  Retain the complete [Tulip MIT copyright and permission notice](../LICENSE).
  The panel at `tulip/vcvrack/res/AMYboard.svg` is seven rectangles in this
  component, used by AmyBoard.cpp. See #53 for contribution history.
  Proposed coverage is limited to blob `ca0191bdc66a6d6310b01d62ca0f2162e901c657`.
  No rights in the Rack SDK are inferred.
* **Methodical.MID**, from [Nurykabe MIDI 01](https://ccmixter.org/files/Nurykabe/10176),
  Morusque (Nurykabe), 2007. [Creative Commons Attribution 3.0 Unported](https://creativecommons.org/licenses/by/3.0/legalcode.en).
  Retain author, title, source, licence, copyright notices and disclaimers.
  Identify adaptations, impose no additional restrictions and imply no endorsement.
  No change from Tulip blob `2b09f6e18913c48f667f0e68e0c514c8863eb10a`.
  The credited sketch, exact filename and rounded size support the match to the
  listed item. The original archive and earlier edits have not been verified.
  Keep this credit with any authorised copy, including filesystem examples.

**Decision requested from Fred.** Review these two blobs and notices together,
recording any exception individually. Does the component evidence support MIT for
the panel, and is the indirect identity evidence sufficient to apply the listed
CC BY terms to this MIDI file? If uncertain, hold that item. No automatic status
change, other resource approval or distribution follows.

## Eight illustration and hardware decisions

| Ledger row | Action and remaining constraint |
|---|---|
| 1 BOOT/RST | Local text in [the AMYboard page](../tulip/amyboardweb/static/esptool/index.html) replaces the photo request. Orientation checked against the existing photo. [Tulip instructions](https://github.com/shorepine/tulipcc/blob/main/docs/amyboard/firmware.md) blob a65a2099fb3256b4dc5fc1e1ac0d650592d268d4 confirms release order. Text works without image, scripts or network. The updater itself needs external services. Photo grant unresolved. |
| 2 DX7 | Both thumbnail and enlargement use the local diagram. Keep both. A link alone would lose offline use. |
| 3 AMYboard schematic | README now links to the official viewer without embedding. FAQ already links there. Local PNG and CAD rights still separate. |
| 4 AMYboard panel | Modular guide links to the official SVG viewer with download available there. Preserve other formats. Confirm original DXF and derivative rights. |
| 5 r6 | [Official r6 schematic](https://github.com/shorepine/tulipcc/blob/main/docs/pcbs/tulip4_board_v4r6/schematic.png). Retain offline board reference pending CAD review. |
| 6 r7 | [Official r7 schematic](https://github.com/shorepine/tulipcc/blob/main/docs/pcbs/tulip4_board_v4r7/schematic.png). Retain revision association. |
| 7 r8 | [Official r8 schematic](https://github.com/shorepine/tulipcc/blob/main/docs/pcbs/tulip4_board_v4r8/schematic.png). Same bytes as r7, distinct board path. |
| 8 r9 | [Official logo reference](https://github.com/shorepine/tulipcc/blob/main/docs/pcbs/tulip4_board_v4r9/tulip-logo.png). No direct local use identified. No artwork grant inferred. |

## Preserve the six comparison baselines

Under `tulip/amyboard/hwci/ref/`, keep `acid_generator.wav` (kit 258),
`house_generator.wav` (piano and drums), `tulip_basic.wav` (Juno and tones)
and `woodpiano.wav` (custom voice) pending output and recording evidence.
For `hwci_basic.wav` verify generated signal ownership and program 257 use.
For `tulip_screenshot.png` verify palette capture and legacy glyph rights.
Replacing them would change the comparator inputs. A new baseline would require
separate qualification. No regeneration or fixture removal here.

## Three WAV examples and AMY documents

The filesystem filters include all three examples. Preserve the playback paths
in wavfile.py (preset 50) and examples.js (preset 10). The instruments need
documented original recordings if their sample grants cannot be established.
A test oscillator cannot substitute for their timbre.

| Example | Frames | MIDI root | smpl loop | Test period in frames |
|---|---:|---:|---|---:|
| bcla3.wav | 292847 | 69 | none | 100 |
| vlng3.wav | 148588 | 56 | 81784 to 148576 | 184 |
| vlsa3.wav | 229243 | 69 | none | 100 |

Offline check with pinned amy/amy/wave.py. Read headers only from originals.
Construct independent mono 44100 Hz signed PCM16 RIFF streams in memory with
the same frame count and smpl metadata. For period P and zero-based frame i,
sample = `16 * (abs(2 * (i % P) - P) - P // 2)`. Read in 94-frame blocks
as in load_sample. Check every synthetic byte and the matching phase at both
loop markers. No sound output, MIDI rendering, engine build or listening test.

The [AMY sync script](../tulip/server/sync_amy_docs.py) requires every pinned
Markdown file verbatim. A link or an original exercise in place of billie_jean.md
would break that contract. Hold the copy pending rights or a separately authorised
upstream sync solution. Keep docs/pics/music.mov pending audiovisual evidence.
No music was fetched. Parent exports include all these files. Recursive checkout
also includes all pinned AMY banks and remains blocked. Keep the common revision
and version plan from #53. Private export results are in issue #54.

## Minimal source option

Both full exports and the recursive tree include all 19 pending assets.
The private native checks found no complete copies. Confirm transformations
and actual linkage separately for each new package. None of the following
legacy uses establishes a native build requirement.

* The eight images support guides, hardware records and offline views.
  Omit only with the related optional documentation and CAD material.
* Preserve the six HWCI references with their tests. Leave that entire
  legacy suite outside a minimal export only if native checks remain reproducible.
* Keep the three WAVs and Methodical.MID with their filesystem examples.
  Exclude those consumers together, accounting for extension filters.
  The VCV panel can leave with the optional Rack plugin. Only the panel and
  MIDI have grant decisions ready for Fred above.

A subset fails today's full-tree comparison. Defer it until a reviewed list
of required build, use, test, documentation and corresponding source files,
pins, licenses and notices can drive both exports and their exact comparison.
Prove clean reconstruction of both targets from that subset. Preserve the
originals and evidence. Archive exclusions leave public GitHub copies and
history as separate rights questions.

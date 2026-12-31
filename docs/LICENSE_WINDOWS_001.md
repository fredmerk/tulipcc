# Windows Release | decision file for [#50](https://github.com/fredmerk/tulipcc/issues/50)

**HOLD for independent review.** Recommend the Windows evidence for review.
No uncovered binary permission identified in the inputs below after supplementing
the notices. No clearance of the whole AMY pin, no approval of a ZIP.

| Private candidate | Exact scope |
|---|---|
| Windows.zip | 3,808,745 bytes, SHA-256 `12b469f7e3f0d973ade237fde2eed3433c440778773c93cd1804c23b873375bd` |
| Clean application and gate revision | [8e5f8912be034fdc511f1dd9d2546341d828ecdf](https://github.com/fredmerk/tulipcc/commit/8e5f8912be034fdc511f1dd9d2546341d828ecdf), 0.0.0-dev, windows-x86_64 Release |
| Evidence | [19 sizes and SHA-256 values](audit/LICENSE_WINDOWS_001_ZIP.csv), [35 AMY inputs](audit/LICENSE_WINDOWS_001_AMY.csv), [scope limits accepted in #49](https://github.com/fredmerk/tulipcc/issues/49#issuecomment-8265343287) |

## AMY and linked-content

The [upstream tree](https://github.com/shorepine/amy/tree/a3bd14b6c6594ac01ee075e30e07c511bb89c471)
matches all 35 original Git blobs traced via GCC prerequisites and the Windows
audio rule. Replaying prepare_amy_core.py privately reproduced all 34 consumed
staged files exactly. The separate libminiaudio-audio.c uses win_miniaudio.patch.
14 inputs differ beyond line endings. Keep [MIT](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/LICENSE)
for AMY's own code and generated programs with copyright 2022 Brian Whitman
and Daniel PW Ellis. The ZIP includes that text and describes the modifications.
Exceptions and references identified in those files require separate treatment.

- [Google MSFA](https://github.com/google/music-synthesizer-for-android/tree/f67d41d313b7dc85f6fb99e79e515cc9d208cfff/app/src/main/jni).
  All 32 fm_core.cc routing rows match AMY slots 1-32. AMY adds slot zero
  and adapts operator scaling (dx7note.cc). One complete table in the EXE.
  This is synthesis logic, separate from factory patch commands.
  Keep Google 2012, [Apache 2.0](https://github.com/google/music-synthesizer-for-android/blob/f67d41d313b7dc85f6fb99e79e515cc9d208cfff/COPYING)
  and prominent modification notice. No upstream NOTICE found.
- [b64.c](https://github.com/jwerle/b64.c/tree/99adbb07d23ea01176f0eb43a3dcef602ccd3a8e)
  is named in transfer.h. Buffer structure and codec bodies correspond to
  b64.h, encode.c and decode.c. Both encode and decode symbols are linked.
  Retain 2014 Joseph Werle and Little Star Media, Inc. with the MIT text.
  Historical reference predates AMY import 7ad36f6f. Exact import revision unknown.
- [Pure Data](https://github.com/pure-data/pure-data/blob/db777311d808bb3ba728b94ab067f8d333b7d0c2/src/d_array.c#L831-L833)
  is cited in oscillators.c for cubic interpolation. delay.c references the
  reverb design. Include Miller Puckette and others, conditions, disclaimer
  and no endorsement under [BSD terms](https://github.com/pure-data/pure-data/blob/db777311d808bb3ba728b94ab067f8d333b7d0c2/LICENSE.txt)
  conservatively. No claim of wholesale copying.
- All three texts and credits are in Windows README.txt. SHA-256 of original
  texts in order, included verbatim after the respective headings
  `cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30`,
  `3c8207aeac3cfbf4cf1cbb7b48e65ba8bd4caeb9711775d69b93b6fde4e19a35`,
  `a552fb28d0392201422eea6811ef8a744da754adfa732da1779167ce01b19489`.

**Piano.** [Iowa MIS](https://theremin.music.uiowa.edu/MIS.html) permits unrestricted
project use. Retain Lawrence Fritts and University of Iowa Electronic Music Studios.
[#45](RELEASE_LICENSE_002.md) traces the notebook and pitch correction. At this pin,
[headers.py](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/amy/headers.py)
is blob 641038922849f51ff819ee13994d041968d29f63. The cc4114b2 blob in that chain
is **src/interp_partials.h**, the output. All six flattened JSON arrays equal
the header values. Each packed little-endian array occurs once in the EXE
(40, 3, 21, 63, 3520 and 35200 bytes for times, velocities, notes, counts,
frequencies and magnitudes). Retain the accepted missing original hashes and
recording-to-JSON replay caveat solely for this chain.
[#44](RELEASE_LICENSE_001.md) reproduced the mathematical tables and programs
256/257 from the pinned generators. Both exact program strings occur once.
[#43 exclusions](RELEASE_CONTENT_001.md) remain active. All 19 ZIP members were checked against 128 Juno and 128 DX7 commands,
9 kit patterns, 19 Gamma808 and 136 Gamma9001 samples, both compiled maps
and the 19 complete pending files. Zero matches. Exact matching cannot exclude every transformation.
No extension to upstream banks, recursive checkout or source exports.

## GCC and SDL-MinGW-Miniaudio

**Observed.** Build-Desktop.ps1 Release calls Simulate-Tulip.ps1 and
[GNU make rules](../tulip/windows/Makefile). [w64devkit 2.4.0](https://github.com/skeeto/w64devkit/releases/tag/v2.4.0)
gcc.exe SHA-256 `00152b08fa777c5ef4d7697620032a48129482970e55714362c7a8691b62e30e`.
The response file SHA-256 is `36dcec698ef86e28440e0937c9a9aea738a3a6ddbe8cfa17f2669e7ce4c275ad`.
328 objects (24 Tulip, 283 LVGL, 20 AMY and Windows audio) match the map.
327 contain the GNU C99 15.2.0 producer string with -Os -g -std=gnu99 and
function/data sections. The remaining lv_fs_cbfs.o has zero text/data/BSS.
SHA-256 over concatenated raw SHA-256 digests in response order is
`58a60318ee4195cd090dcd405784f25db7ef711473cbaf063fb1566278aa0497`.

Replayed gcc -v with the original @link-args.txt and -Wl,-Map from tulip/windows
using the wrapper PATH. An initial probe lacked ld on PATH. The corrected probe
reproduced tulip.exe byte for byte. Map SHA-256
`90eaabdf5c727ffa5e0ecad97e0fc58246250b8028840021f4e58d1ca4b36756`.
Only OUTPUT differs from #48. All [318 member hashes](audit/RELEASE_LICENSE_003_RUNTIME.csv)
match (316 contributions), as do all [91 Windows runtime objects](audit/LICENSE_RUNTIME_001.csv).
No plugin or LTO step identified in the rules, response, verbose link or producer
evidence. No .gnu.lto_ markers in those 328 or 91 objects.

**Inference for review.** Under [RLE 3.1 sections 0-1](https://github.com/gcc-mirror/gcc/blob/5115c7e447fc07457443df874bf57840e8316d5f/COPYING.RUNTIME)
and the [FSF FAQ](https://www.gnu.org/licenses/gcc-exception-3.1-faq.html),
the C modules have separate implementations and use runtime interfaces or
compiler helpers. No derivation from libgcc identified. Python staging emits C
before GCC. No incompatible intermediate-code processor identified. Ordinary
GCC and binutils support eligibility. The two contributing libgcc paths
(_chkstk_ms and emutls) have explicit exceptions. _ctors has no contribution.
The exception concerns the combined target code only. Confirm all contributing
compilations, including supplier inputs, before relying on it. Historical commands
were not exhaustively captured. #49 accepts missing supplier rebuilds only for
corroborated matches. If eligibility fails, stop for GPL analysis.

Keep GPLv3 and the matched RLE, [#48](LICENSE_RUNTIME_001.md) startup and
MinGW-w64 13.0.0 terms (public domain, ZPL, Marshall and Lucent), all nine
winpthreads mappings including Intel and Lockless, SDL 2.30.9 Zlib and David Reid
miniaudio (MIT No Attribution option, both texts retained). Preserve credits,
conditions and disclaimers, no endorsement. No source offer or relink kit
identified under these conditions. SDL2.dll is a separate bundled library.
The GUI entry RVA 0x132d resolves to WinMainCRTStartup. EXE imports SDL2.dll,
CFGMGR32, KERNEL32, msvcrt, USER32 and WINMM. DLL imports only Windows system
libraries. No external libgcc or winpthread DLL. Extracted --build-info matches
the manifest. No new interactive session or audio change.

## Exact reviewer handoff

- **LVGL-fonts / bitmap-fonts** retain the unchanged [#47](LICENSE_LVGL_001.md)
  and [#45](RELEASE_LICENSE_002.md) evidence, including OFL and credits.
- **notices-source** uses [#49](LICENSE_FINAL_REVIEW_001.md) binaries unchanged.
  The first check found LF in the old ZIP versus CRLF in the clean Windows
  notice. Only THIRD_PARTY_NOTICES.md line endings, README.txt and manifest.json
  changed. Use the private final/pack.py and final/lots under
  .idf/artifacts/license-windows-001. CRC, 18 manifest records and manifest
  digest checked. Keep the review-only labels. Any repack needs fresh review.
- Inventory consistent, 11/11 tests passed. On the clean application revision,
  `python -B tools/audit/check_licenses.py --release --artifacts .idf/artifacts/license-windows-001/final/lots`
  returned 1. Windows composition passed. AMY remains pending and the exact
  archive review is absent. Sources also have 19 pending assets. The unchanged
  R11 ZIP fails notice byte equality on this checkout before further checks.
- Fred should commission independent review of the Windows findings and RLE
  rationale. Under [policy](audit/LICENSE_POLICY.md), record only substantiated
  decisions by an authorized reviewer with commit or issue-comment evidence
  for all six Windows topics above. The [dependency record](audit/DEPENDENCY_INVENTORY.csv) is global. This
  report alone cannot verify that pin or override pending scope. Keep the hold
  until both the dependency and exact archive requirements are met. Review
  against the recorded application revision, not the later documentation commit.

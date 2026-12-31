# Modula redistribution decision | #49

[Review](https://github.com/fredmerk/tulipcc/issues/49) from 8f3b431e0966328e37d7e9c59c89e25787ab49a6.
All scopes **HOLD**. The two proposed tolerances concern missing historical records only.
Fred can assess that evidence internally. Only the rights holder or an applicable grant
can supply permission. [Policy](audit/LICENSE_POLICY.md) and checks remain unchanged.

| Scope | Established | Historical gap proposed | Missing permission or decision | Absent from this scope | Minimum action |
|---|---|---|---|---|---|
| Windows x86-64 Release | MIT code, generated patches, credited Iowa chain, [fonts](LICENSE_LVGL_001.md), [linked notices](LICENSE_RUNTIME_001.md) | A, B below | AMY review, GCC eligibility and exact ZIP review | 19 assets, excluded banks, Xtensa newlib | Review Windows first. Confirm conditions and dependency status before approving the ZIP |
| TULIP4_R11 Writes app | Same AMY inputs, fonts, HAL MIT, mapped IDF and runtime terms | A, B | Same checks for this build plus binary rights for srand48 | 19 assets, excluded banks, bootloader | Keep separate hold until a binary grant is established |
| Git tree and history | Tulip MIT and file notices at tip, AMY gitlink | None | 19 pending at tip. History may contain additional material | AMY payload in parent tree | Resolve each asset. No clearance for historical objects |
| Git ZIP / tar.gz | Two complete git archive snapshots of the tracked revision | None | 19 pending, AMY dependency check, separate review of each digest | Submodule bodies, Git history | Resolve assets and dependency first, then review both exports |
| Recursive checkout | Same parent plus pinned dependency | A only for identified piano | Parent issues plus upstream banks and other third-party data | No native exclusions assumed | Require file-level grants across the pin before redistribution |

The [dependency record](audit/DEPENDENCY_INVENTORY.csv) for AMY remains unresolved.
The checker requires a verified dependency even in exports containing only its gitlink.
Document the exact code and data covered, satisfy the existing dependency review
including wider outstanding items where required, then submit each exact artifact for
human review. A narrower binary finding cannot clear the full pin. No approval supplied.

## Two evidence decisions

**A.** Retain the Iowa attribution with the limits recorded in [#45](RELEASE_LICENSE_002.md).
The [AMY MIT text](https://github.com/shorepine/amy/blob/a3bd14b6c6594ac01ee075e30e07c511bb89c471/LICENSE)
matches the checkout (Brian Whitman and Daniel PW Ellis, 2022). Keep the text.
[#44](RELEASE_LICENSE_001.md) reproduced five mathematical tables, the interpolated
partials from JSON and both generated programs, piano 256 and AMYboard 257
(25 and 4 oscillators). [#43](RELEASE_CONTENT_001.md) retains both in the native
tables. Inclusion does not imply playback by every instrument.
[Lawrence Fritts, University of Iowa Electronic Music Studios](https://theremin.music.uiowa.edu/MIS.html)
allows unrestricted project use (page SHA-256 231fe88b1b9ea6d8999e7671c904932045bd2edddec0e11a6b6f6f7a8a239874).
The pinned notebook identifies the recordings and pitch correction. Accept missing
original recording hashes and recording-to-JSON replay only for this documented chain.
No inference for other samples. Juno and DX7 factory strings and Gamma808/9001 ROM
data excluded by the native staging remain a separate upstream checkout question.

**B.** Accept missing historical supplier rebuilds only for corroborated object mappings
in [#48](LICENSE_RUNTIME_001.md) and its [member evidence](audit/LICENSE_RUNTIME_001.csv).
Retain the startup, MinGW, winpthreads, SDL, GCC and platform-specific credits.
Check the indirect source matches against the identified version and build paths.
Reject any conflicting match. Confirm independent modules and an eligible compilation
process for all target code relying on GCC Runtime Library Exception 3.1. A missing
grant or unmet condition requires a separate license assessment before any approval.

**R11 only.** AMY src/amy.c:1368 references srand48. The Writes map pulls
libc_nano.a(libc_a-srand48.o), including 0x74 bytes of _srand48_r.
[Martin Birgmeier's 1993 terms](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/newlib/libc/stdlib/srand48.c)
expressly cover source redistribution with notice and conditions retained.
[COPYING.NEWLIB](https://github.com/espressif/newlib-esp32/blob/9a0d39153510ec5cbb51eb8c70cecbfeffdbb6ba/COPYING.NEWLIB)
defers to individual files. Keeping notices/newlib.txt does not resolve binary scope.
No sufficient binary authorization identified. Keep the hold without changing audio.
SHA-256 in link order, 17f7ac99f358fe69d04656ff24d312f48f278d314a8e4b55cf1d7dcda85e6911
and 422aa40293093fb54fc66e692a0d68fd0b24ed5602e5d1d33ad05ba3909057e9.

## Parent tree | 19 retained PENDING

All 19 [paths and blob IDs](audit/RELEASE_LICENSE_003.csv) match the
[upstream tree](https://api.github.com/repos/shorepine/tulipcc/git/trees/44e5024d570fa1e6c401ff2c6f42c53d55443b50?recursive=1).
The [MIT text](../LICENSE) matches upstream and covers software and associated documentation.
Documentation coverage is plausible for original drawings. Neither a commit author nor
the root grant establishes ownership of embedded art, recordings or arrangements.

| Group | Consumers checked relative to repository root | Smallest safe proposal |
|---|---|---|
| 2 illustrations | assets/img/boot_rst.jpeg in tulip/amyboardweb/static/esptool/index.html:56 and dx7_algorithms.jpg in static/editor_dx7.js:525 | Verify photo and diagram separately. An original guide could replace the photo after offline checks. Keep the editor diagram pending |
| 6 hardware documents | docs/pcbs/amyboard schematic linked upstream from its README and docs/amyboard/faq.md:477. Andy Tanguay's panel SVG linked upstream from docs/amyboard/modular.md:15. No direct local use identified for r6-r8 schematic PNGs or r9 logo | Consider stable upstream links for the two already linked files after checking offline use. Confirm contributor rights and logo separately |
| 6 comparisons | tulip/amyboard/hwci/ref/ acid_generator, house_generator, hwci_basic and woodpiano WAVs in hwci.py. tulip_basic.wav and tulip_screenshot.png in tulip_hwci.py | Preserve all baselines. Trace underlying sketches, recorded material and screen art |
| 4 examples | tulip/fs/amyboard/ex/ collected by tulip/amyboard/amyboard_fs_create.py and tulip/fs_create.py. Methodical.MID credited to Nurykabe in tulip/amyboardweb/sketches/methodical_mid.py. bcla3.wav in sketches/wavfile.py and static/examples.js. No literal use found for vlng3.wav or vlsa3.wav | Confirm composition and MIDI rights and identify each sample. Dynamic packaging precludes inferring disuse |
| 1 VCV panel | tulip/vcvrack/res/AMYboard.svg loaded by src/AmyBoard.cpp:335 in that component | Confirm artwork covered by plugin MIT declaration. Keep component intact |

No files retired. No curated export substituted. [#46](RELEASE_LICENSE_003.md)
remains the historical inventory. Candidate hashes and actual gate results belong
to the issue so the reviewed commit remains identical to the packaged revision.

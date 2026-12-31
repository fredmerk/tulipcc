# RELEASE-CONTENT-001 | native content and distribution review

[Issue #43](https://github.com/fredmerk/tulipcc/issues/43) follows
[Fred's decision](https://github.com/fredmerk/tulipcc/issues/42#issuecomment-8260261113).
Main advanced fast-forward to 3097c8ad. The [#42 preview](RELEASE_FINAL_001.md)
at 50a11c7d64d6 remains private and unchanged. Production changes built from
clean d0e590374316 with fresh Release objects and a fresh Writes directory.
After tests, notices and gate changes both wrappers refreshed identity on clean
**9aee368ca32677ad2f20bc8dd86893a1ed058ab9**, 0.0.0-dev, release-content-001.
That second build reused unchanged objects. The results document follows it.

## Decision for each scope

| Scope | Verified | Distribution decision |
|---|---|---|
| Source | Local Git ZIP and tar.gz both match all 2,087 tracked blobs including symlink contents. The AMY gitlink points at a3bd14b6c6594ac01ee075e30e07c511bb89c471. Neither export includes its files. | **Hold.** 243 pending source assets, AMY review and exact archive sign-off open. A recursive checkout still exposes the original banks. No GitHub tag or remote archive was created. |
| Windows x86-64 Release | 15 entries, AMD64 EXE and pinned DLL, extracted build-info, exact members, CRC, byte equality and content scans passed. | **Hold.** AMY, generated fonts, bitmap provenance, runtime obligations and exact package sign-off remain open. |
| TULIP4_R11 Writes | 14 entries, app only. ESP32-S3 checksum, digest, matching ELF, layout and both slot bounds passed offline. | **Hold.** AMY, fonts, SDK/runtime obligations and sign-off remain open. [#13](https://github.com/fredmerk/tulipcc/issues/13) and existing hardware limits are separate. |

The scoped gate exited 1 after all three composition checks passed.
No rights record was upgraded. Keep RC2 Full, timed sessions, #29 and the
accepted #40 risk within their original scope. No hardware interaction,
new Full, version change, integration, tag or distribution.

## Content path

The [pinned preparation](../tools/prepare_amy_core.py) still checks each
source blob. Native builds select AMY_NO_BUILTIN_PCM instead of GAMMA9001.
This removes the platform bank mapping. The Windows wrapper and Makefile
no longer generate or link drums_bin.c. No changes to AMY upstream,
NOJU, MIDI routing, storage formats, version, loader source or partitions.

The staged 391-entry arrays preserve 256 (piano) and 257 (AMYboard) byte
for byte with 25 and 4 oscillators. All other pointers and counts are zero.
This covers inherited Juno 0-127, DX7 128-255, both variants of 258 and
kits 384-390. Other holes remain reserved. Memory patches still start at
1024. Missing ROM programs are rejected before settling the queue or
changing the active instrument. Explicit PCM requests with unavailable
samples are rejected. Lookup no longer substitutes sound zero. Late
render and note-on check for absent data. The upstream ROM-off switch
also skips PCM initialization and rendering, so the staged adapter keeps
those paths for user samples. The default drum bank mount and its special
setup API are outside this native profile. Synthesis including FM, noise,
partials and user PCM remains. No instrument accesses private AMY state.

| Exact detection | #42 EXE | #42 R11 BIN and ELF | #43 EXE, BIN and ELF |
|---|---:|---:|---:|
| Juno serialized commands | 0 | 0 | 0 |
| DX7 serialized commands | 128 | 128 | 0 |
| Compiled kit commands | 8 | 8 | 0 |
| Gamma808 samples (376,716 bytes) | 19 | 19 | 0 |
| Gamma9001 samples (3,735,788 bytes) | 136 | 0 | 0 |
| Gamma808 / Gamma9001 map matches | 1 / 1 | 1 / 1 | 0 / 0 |

Both old staged headers contained nine kit strings including the alternate
branch. Both new headers have 389 NULL entries and no kit strings. Windows
link response lost its drums object. R11 map references to gamma9001_map
and gamma9001_pcm went from 3 and 8 to zero. All 46 archive names observed
in the R11 map inclusion list remained the same. The DLL matched the pinned
SDL2 file, with no bank matches. No PNG signature appeared in EXE, DLL or
BIN. Both old ZIPs matched #42 hashes. Both extracted old and new payloads
matched their build files. [Detection](../tools/audit/release_content.py)
uses pinned command strings, individual PCM frames from 155 WAV inputs and
packed maps. Exact matching cannot rule out arbitrary transformations.

## Size and memory

Bytes. Windows sections use GNU size -A. R11 uses Xtensa size -A and nm -S.

| Item | #42 | #43 | Saved |
|---|---:|---:|---:|
| Windows EXE | 12,097,060 | 7,879,857 | 4,217,203 (34.86%) |
| Windows ZIP | 7,219,725 | 3,784,030 | 3,435,695 (47.59%) |
| EXE compressed member | 6,297,533 | 2,861,714 | 3,435,819 |
| SDL2.dll | 2,284,544 | 2,284,544 | 0 |
| PE .text | 752,912 | 752,912 | 0 |
| PE .rdata | 4,425,440 | 209,600 | 4,215,840 |
| PE .data / .bss | 68,528 / 3,072 | 68,496 / 3,072 | 32 / 0 |
| Writes BIN | 1,311,984 | 831,808 | 480,176 (36.60%) |
| Writes ZIP | 939,463 | 601,227 | 338,236 (36.00%) |
| BIN compressed member | 911,403 | 573,047 | 338,356 |
| ELF with debug information | 12,124,304 | 11,646,208 | 478,096 |
| .flash.rodata | 677,712 | 197,392 | 480,320 |
| .flash.text | 551,088 | 551,224 | -136 |
| .iram0.text | 70,147 | 70,147 | 0 |
| .dram0.data / .dram0.bss | 11,612 / 36,984 | 11,612 / 36,976 | 0 / 8 |

The 391 pointers cost 3,128 bytes on x64 and 1,564 on R11. Counts cost
782 on each. Empty PCM placeholders retain a 2-byte sample, a 20-byte map
and 2-byte sample count before alignment. R11 noju_bank remains 1,020
bytes. Section deltas include alignment and code changes. Compressed totals
include updated docs and manifests. No measured claim about runtime heap,
resident RAM, external PSRAM, clocks, acoustic output or CPU savings.

## Targeted verification

- Same Windows Release link harness before and after. New process per
  Noise value, srand(1), offline single core, same order of 16 original
  sounds, note 60 velocity 100, 96 held blocks and 48 release blocks,
  then 420 settling blocks. Each capture is 2,359,296 bytes of stereo
  signed 16-bit samples. **All 48 cases byte-identical** at both build
  revisions. No physical R11 listening result is inferred.
- Debug checked core passed including allocation failure sweeps (86 and
  56), both mutex failures, no queue/voice mutation on excluded references,
  256 factory transitions, active user PCM at former ROM ID 3, unload and
  late render. The first attempt to run the Debug allocation-fault harness
  against optimized Release objects intercepted zero allocations and failed
  its injected activation assertion. No fault-injection pass claimed for
  Release. Release linked NOJU controls and WinMM passed. The standalone
  preset fixture passed independent banks, boundaries, recovery and faults.
- Nine [gate tests](../tools/audit/test_release_content.py) passed, including
  a synthetic complete review and refusals for forbidden data, absent
  notice, changed digest, stale decision, incomplete source, missing scope,
  missing evidence and unresolved dependency. Development inventory passed.
- IDF 5.4.1, esp-14.2.0_20241119, Direct PSRAM Writes with audio enabled
  and validation, qualification and sound trial off. SDK config and table
  byte-identical. The clean build regenerated a private bootloader byproduct.
  Its 38 different bytes are confined to timestamp and checksum/digest.
  It is excluded from delivery. Sector ends 0xdc000 and 0x46c000 for
  hypothetical OTA0 and OTA1, one-byte overflow rejected. Neither live slot
  selection nor recovery was tested. Existing Xtensa history remains open.

| SHA-256 subject | Digest |
|---|---|
| PCM 0% | `04418369779a82d483a8fe17f47002a842459eb059b6e797a9f4350eabf841a8` |
| PCM 3% | `380a2fd55ce550b06e7c9cebaa62977a1817c0ab9c1f511192f3f81e61293dee` |
| PCM 5% | `29c313f077ff3f65aef7740c0a9f07fc9ec13cbc22d1de93cb8f83ec64f293d6` |
| Windows.zip | `8e5d3a65d260ed512faace0c9ab0f3ef4f140edbcd5a888000822468b50cd41f` |
| tulip.exe | `2ac7a209c10a859563835392b7d6ff62194fc57b1530ed443556bdbd59087da6` |
| R11.zip | `13c3bfa99bd2fa9f03e25972681d1044ccb0afa0fd61738605d7572f510688a8` |
| modula.bin | `62595490a3c3aed9f6459933f6d7eab474bacd40bddb6964c47d2568379ba673` |
| modula.elf | `e38ea3957d2803d0d33abfc1c3cec81091efa998ad8bf654a1295eccb832b408` |
| source.zip | `6d0ee1c9d36f5e6fa6f1550108eb41554859791ffb78a792d095b5f6d6c3bb2c` |
| source.tar.gz | `1d748a18cabd33749d28e6c3a81a6f9d17e41e4022850375f3f43ba4fd02807c` |

## Remaining rights and owner decisions

The [policy](audit/LICENSE_POLICY.md) applies to the distribution revision.
Of 251 indexed assets, eight design images have prior VERIFIED records.
All 243 pending records ship in both source exports at the tested SHA.
They comprise 107 docs, 100 assets, 30 tulip and six LVGL paths. The two
binary member lists include none as separate files. No full pending blob
was found inside an archive member. Generated glyphs are evidence that
whole-file matching alone cannot clear a binary. Repeat the source checks
at the actual tag revision and compare any GitHub-generated archives with
that tree. The present report changes the source snapshot.

- [Notices](../THIRD_PARTY_NOTICES.md) preserve Tulip, AMY and original
  Modula credits. Retain the gitlink inventory as pending. Resolve the
  permitted source and linked subset, especially piano_harmonics_mags,
  piano_harmonics_freq, interpolation metadata, generated oscillator LUTs
  and independent patch origins. DX7 scale code is synthesis logic.
  Removing the presets does not require removing FM.
- LVGL 9.1.1 emits Montserrat 12/18/24/36 on both. Local font name records
  identify Montserrat Medium 7.200, SIL OFL 1.1 (TTF SHA-256
  `421f26b23e2be6b98373d32acd3cb2897b154d4bf0a77d26534ce476e4cbed53`)
  and Font Awesome 5 Free Solid 5.9.0 (combined WOFF
  `f4e42f6cd69e5dbdcccc0f2f5be136cebde0e427641e45403bf9173a92da95f4`).
  The [5.9.0 license](https://github.com/FortAwesome/Font-Awesome/blob/5.9.0/LICENSE.txt)
  distinguishes font files from SVG/JS. Reconcile the combined faces,
  actual conversion inputs and [OFL text](https://openfontlicense.org/open-font-license-official-text/)
  before clearance. The retained Windows bitmap arrays trace to
  [4d8f42bc](https://github.com/fredmerk/tulipcc/commit/4d8f42bc) and
  [8ee61dc0](https://github.com/fredmerk/tulipcc/commit/8ee61dc0).
  Comments mention raster-fonts and Px437 Portfolio. Neither establishes
  exact redistribution rights. Do not infer those from the code license.
- Windows GCC 15.2.0, SDL2 2.30.9. Imports remain SDL2 and Windows DLLs.
  The [previous component review](RELEASE_FINAL_001.md#source-and-packaged-content)
  still applies. Reconcile bundled Miniaudio, static runtime and codecs,
  and IDF, FreeRTOS, Mbed TLS, LittleFS, newlib, Xtensa and C++ runtime
  notices, exceptions and source obligations against their precise versions.
  No additional third-party content introduced.

Fred can review the native exclusion independently. Rights holders or
maintainers still need to establish evidence, decide separately on any
further exclusions, and approve the exact archives. No automatic VERIFIED
transition. No assumption that this work authorizes public delivery.

## Reproduction

Private working evidence is under
`C:\WORSPACE\tulipcc\.idf\artifacts\release-content-001`.
Keep the old #42 files and the private PCM captures local. The existing
preview packer was adapted locally as pack.py. It checks the matching
outputs and metadata, writes sorted Deflate 9 archives twice in memory,
compares them and checks extracted identity. See comparison.log, release.log,
the size, nm and import reports and manifest.json. Run from the root at
the exact build revision with the recorded pins. Each command must pass
except the final rights check, which reports the open decisions.

```powershell
$o = '.idf/artifacts/release-content-001'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug
python -B tools/test_amy_core.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes
python -B tools/test_noju_controls.py release
python -B tools/audit/test_release_content.py
python -B tools/audit/check_licenses.py
git -c core.autocrlf=false archive --format=zip --output="$o/lots/source.zip" HEAD
git -c core.autocrlf=false archive --format=tar.gz --output="$o/lots/source.tar.gz" HEAD
python -B "$o/pack.py"
python -B tools/audit/check_licenses.py --release --artifacts "$o/lots"
```

For PCM comparison, use a separate PowerShell process and the same
test harness against each Release object set. Set MODULA_WINDOWS_TEST_OBJECTS
to release/tulip/obj, MODULA_TEST_PCM to a fresh absolute file and
MODULA_TEST_NOISE to 0, 3 or 5. Run python -B tools/test_amy_core.py once
per setting. The baseline probe used only the optional render path added
before production edits. Compare raw bytes without normalization.

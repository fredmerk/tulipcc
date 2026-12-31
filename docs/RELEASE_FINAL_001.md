# RELEASE-FINAL-001 | distribution review

[Issue #42](https://github.com/fredmerk/tulipcc/issues/42) | [Release contract](../ROADMAP.md#release-contract-and-remaining-work) | [Musician guide](INSTALL.md) | [Draft notes](RELEASE_NOTES_1_0_0.md)

**Hold both releases.** Both private previews passed packaging checks.
Windows has an accepted response to stalled rendering. Both targets lack
redistribution clearance for material actually embedded. R11 additionally
retains installation, recovery and production qualification gaps. No release
action is implied by this report.

## What the existing evidence supports

Apply [#37](https://github.com/fredmerk/tulipcc/issues/37#issuecomment-8253822728)
and [#39](https://github.com/fredmerk/tulipcc/issues/39#issuecomment-8259323385)
to the [RC2 record](RELEASE_RC2_001_RESULTS.md). Full passed 24/24 on
e74cfc10dcc7. The timed sessions apply to those internal files. The only
production diff since then is Windows audio handling. No new Full, endurance
run, Live trial, board access or flash.

| Proposed scope | Observed | Boundary |
|---|---|---|
| Native Windows x86-64 | Windows 11 Home build 26300, Discrete 4 USB Playback 1/2, Antelope 5.0.1.18567, one Arturia KeyStep 32 via WinMM. At least 60 min with Live closed. Sustain, edit, Save, PANIC, disconnect during a note and manual reselection worked. Selection 002, input and channel 1 returned. 065 and 066 recalled with Noise 0 and 5%. | Alternative Intel Smart Sound MIPI SoundWire playback and Discrete 4 explicit/default capture were startup probes. Exclude general duplex, simultaneous hardware input switching, MIDI output and arbitrary drivers. Enumeration does not prove transmission. |
| Windows correction | [#40 injection](WINDOWS_AUDIO_001_RESULTS.md) on clean b8bb5e7f2105, stronger tests at 50a11c7d. Ten runs per configuration, MIDI, Miniaudio and 20 shutdown scenarios. Peak pending deltas under loss fell from 30,248 at the negative control cutoff to 4,378 before cleanup. | [Fred accepted manual restart](https://github.com/fredmerk/tulipcc/issues/40#issuecomment-8259958116). Original driver/Live cause, real dialog and restart remain unverified. Silent rerouting may evade detection. No new Live trial. Reopen on recurrence. |
| Known R11 Writes only | ESP32-S3 rev 0.2, 32 MiB flash, 16 MiB PSRAM, rank 1 GT911, 1024 x 600, one MIDI input at a time. [73 min](https://github.com/fredmerk/tulipcc/issues/38#issuecomment-8256957123), zero MIDI drops, one accepted error during deliberate cable removal. TRS and channel returned. Manual recall preserved saved values. [#29 closed](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8257198100) with active TRS, USB-KEY empty, verified shutdown trace and physical silence. | [#36](https://github.com/fredmerk/tulipcc/issues/36#issuecomment-8230638126) covers USB KeyStep preference, late attach, chord removal and reconnect, TRS and Unassigned precedence. No claim of physical automatic restoration of a particular user slot or of other revisions. Writes overrun telemetry was unavailable. |

RC2 host tests cover v1/v2 with Noise off, v3 recovery, delayed persistence,
final control values and dense synthetic MIDI. They cannot establish physical
overload behavior. Retain the two Windows Release synthetic start gaps
(maximum 13.5604 ms) without implying an audible fault. B3C wire continuity,
post-fault silence, display gaps, optical response, absolute latencies and
interrupt masking remain deferred. Keep the isolated short note and software
peaks in the [existing review](../ROADMAP.md#release-audit-001).
B4 transport completion, overload and ownership under contention and B5
supervised startup, UI/storage faults, stop and resource margins remain open.
Preserve the existing preset, shared-service and combined-load checklist
without inferring closure from music sessions or starting #26.

## Private artifacts and reproduction

Built before documentation edits on clean 50a11c7d64d6804d93ca6ff9af8651e9588b8f85,
branch release-final-001, version 0.0.0-dev, AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471.
Package documents follow the builds. Store under
`C:\WORSPACE\tulipcc\.idf\artifacts\final-prep-50a11c7d`.
Local manifest.json records per-file sizes and hashes. SHA256SUMS.txt covers
both archives. Each ZIP carries its own manifest excluding itself.

| File | Bytes | SHA-256 |
|---|---:|---|
| Modula-0.0.0-dev-Windows-x86_64-Release-50a11c7d64d6.zip | 7,219,725 | `9d4b699b1ea13cdad2ea2e574666e264ac084c3d89278f0711d3c9279486da8c` |
| tulip.exe | 12,097,060 | `7460c8ae331dc25e42dae687b89763b265ab3ee8f1f560c89b2793709ebbea5e` |
| SDL2.dll | 2,284,544 | `b67bca20a0a35c0e0689495f9f3095526aa6575543c2678646c1593107410800` |
| Modula-0.0.0-dev-TULIP4_R11-Writes-50a11c7d64d6.zip | 939,463 | `7d9da658d4ecc128c7d63bdf92024a50fe4cff091cab068e0dd8e8228f2e7e9a` |
| modula.bin | 1,311,984 | `5b3c53cc679b4dfe5246725326a81ce4b4279045c27cbae7a825db102a9d36ec` |

From the repository root at the build revision with the recorded Windows
toolchains. Stop on each nonzero exit. The release audit deliberately
returns failure. Use the private packer only with the matching preview
outputs, retained first/second copies and this branch's package documents.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes
$py = '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
& $py -B -m esptool --chip esp32s3 image_info tulip/esp32s3/build/play-writes/modula.bin
& $py -B tools/r11_recovery.py --verify-package tulip/esp32s3/build/r11-writes-63187e2dabbe/blank-only
python -B .idf/artifacts/final-prep-50a11c7d/pack.py
python -B tools/audit/check_licenses.py
python -B tools/audit/check_licenses.py --release
```

- Both invocations of each build wrapper produced identical respective
  EXE and BIN hashes. The second pass reused build outputs. This checks
  repeat invocation, not an independent clean-room rebuild. No Xtensa
  crash recurred. Retain [compiler history](TECHNICAL_DEBT.md#xtensa-compiler-crashes-unresolved)
  and stop on recurrence or inconsistent output. Existing CMake variable,
  XTAL_FREQ_AUTO, SPIRAM_CACHE_WORKAROUND and Windows patch whitespace
  warnings persisted. The Writes sdkconfig matches #34.
- ZIPs use sorted members, build commit UTC timestamp and Deflate 9.
  Two in-memory packs matched, CRC, exact lists (15 Windows, 14 R11)
  and all member bytes passed. Windows GCC 15.2.0, both PE AMD64,
  SDL 2.30.9 identical to pinned DLL. Imports resolve to SDL2 and system
  DLLs. Extracted EXE --build-info matched clean Release JSON. This is
  startup metadata only. No user data or developer logs included.
- ESP-IDF 5.4.1, Xtensa esp-14.2.0_20241119, ESP32-S3 Direct PSRAM,
  Writes audio on, validation, qualification and trial off. Embedded
  WRITES, revision and version matched. Image checksum and digest valid,
  ELF SHA-256 `4c0fa35c09766b46ac6ddd9395c184c75f5083454e5727d1fd08a13c4d2bb10c`
  matched the descriptor. Against the hash-verified RC2 app only 79 bytes
  differ within time, ELF hash, displayed revision and integrity trailer.
  Local evidence includes Windows1/2 and Writes1/2 logs, audit.py, content.py,
  image.log, geometry.log, table.csv, recovery.log, symbols and PE imports.

## Installation and recovery boundary

[Issue #13](https://github.com/fredmerk/tulipcc/issues/13) remains open.
[#34](https://github.com/fredmerk/tulipcc/issues/34#issuecomment-8229207689)
proved return to Tulip and standalone installation from blank on one board.
[#38](https://github.com/fredmerk/tulipcc/issues/38#issuecomment-8254624332)
verified 321 sectors of a prepared OTA0 update preserving NVS and checked
user data. The preview is app-only. No private backup, loader, table, OTA
records, empty volumes, controller archive or drums partition is shipped.

Offline verification used the original #34 package verifier with no private
device inputs. Manifest 1450aed03bf76b186740b5e71d0679f035124c4e5d6edb8d4e168e43f8b0487c
passed. The current loader, partition table and initial OTA bytes match
that historical kit. The app differs. Never substitute it into the old kit.
IDF parsed and verified the table. The generated plan names loader at 0,
table at 0x8000, OTA metadata at 0xd000 and app at 0x10000. This plan
does not provision user volumes and is unsafe as a generic upgrade.
The existing image and extent helpers accepted both images and rejected
one-byte slot overflow. OTA0 payload ends at 0x1504f0, sectors
[0x10000,0x151000) within the slot ending 0x3a0000. Hypothetical OTA1
sectors [0x3a0000,0x4e1000) fit before 0x730000. Neither identifies a
live slot. The esptool read_flash help confirms address, size and filename
syntax only. See [ROM and GT911 safeguards](INSTALL.md) and
[prior offline fault cases](RELEASE_QUALIFICATION_001_RESULTS.md).

Open physical cases are interrupted installation and failed first boot,
each needing a bootable known return image, working touch and restored user
data. A backed-up upgrade with representative v1/v2 records and MIDI
preferences, and rollback from v3 using compatible data, remain unproven.
A flash restore cannot set GT911. No lab waiver extends to users.

## Source and packaged content

The [policy](audit/LICENSE_POLICY.md) and [notices](../THIRD_PARTY_NOTICES.md)
apply. Inventory consistency passed for 251 assets, one dependency and one
direct gitlink at the pinned AMY SHA. The release command exited 1 with
243 unresolved assets, AMY unresolved and clearance deliberately disabled.
Do not bypass it. Source distribution also includes material outside the
two ZIPs. No exact whole-file match from the 251 asset paths or PNG
signature was found in EXE, DLL or BIN. This excludes neither transformed
images nor generated tables. No separate images, fonts or sample files
were added to the previews.

| Evidence | Remaining redistribution work |
|---|---|
| Tulip root MIT and credits, AMY MIT, LVGL and binding texts included. Original [NOJU patches](../tulip/shared/modula/noju_module.c) identified as MIT. Both staged AMY headers have null commands and zero oscillator counts for 0-127. All 128 inherited Juno strings absent from EXE and BIN. | Keep the [bank distinction](NOJU_001B1_RESULTS.md). The AMY source still contains inherited material. Review source scope independently. |
| **Both files** match all 128 DX7 command strings from AMY slots 128-255 and the complete 376,716-byte Gamma808 base PCM parsed from pcm_samples_gamma808.h. **Windows** additionally contains the exact 3,735,788-byte generated Gamma9001 drums.bin. The R11 app lacks that complete blob. | Obtain adequate provenance and redistribution terms for the samples, preset conversions and other retained AMY tables or separately approve exclusion and rebuild. Runtime use by NOJU is irrelevant to their presence. |
| Symbols show LVGL Montserrat 12/18/24/36 on both targets, generated with Font Awesome. Windows also retains font_12x16_r and font_8x12_r. See [bigfont](../tulip/shared/bigfont.c) and [smallfont](../tulip/shared/smallfont.c). | Resolve original bitmap sources, exact font versions, permissions, required credits and conversion terms. No assumption that the LVGL code license covers glyphs. |
| Windows includes SDL, Miniaudio and MinGW-w64 texts. R11 includes IDF, LittleFS, FreeRTOS and Mbed TLS texts. Link map also shows newlib, libc/libm nano, GCC, C++, Xtensa, USB and ESP components. Managed lock includes esp_lcd_touch 1.2.1, ft5x06 1.1.1 and mdns 1.1.0. | Reconcile transitive code, runtime exceptions, component-specific notices and any required corresponding source. A dependency lock alone does not prove linkage. Preserve original copyright and notices. Human review and an operational release gate remain necessary. |

## Proposed sequence after review

1. Fred reviews the narrow support matrix, remaining contract items and
   recovery limits. Resolve actual rights and release gate blockers before
   distribution. Any code or content removal requires separate scope.
2. After explicit approval integrate the reviewed documents and separately
   change the sole line of VERSION from `0.0.0-dev` to `1.0.0`. No such
   change is included here. Freeze the clean approved revision and pins.
3. Rebuild both products from clean inputs with the commands above. Update
   the manifests, definitive documentation, notices and archive names.
   Compare payloads against this lot allowing only explained changes.
   Recheck PE imports, extracted identity and Windows startup, Writes
   profile, image integrity, geometry, member lists, CRC and SHA-256.
   Reconcile the actual final files with the license review. Target any
   changed risk. Do not rename these development binaries.
4. Present final hashes and verdicts for owner approval. Only after
   separate authorization tag the approved commit v1.0.0 and distribute
   the approved artifacts. No issue closure or hardware operation here.

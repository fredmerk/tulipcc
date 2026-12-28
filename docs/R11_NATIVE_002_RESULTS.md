# R11-NATIVE-002 — offline package evidence

[Issue #22](https://github.com/fredmerk/tulipcc/issues/22) · [Accepted audit and recovery plan](R11_NATIVE_001_RESULTS.md) · [Release contract](../ROADMAP.md#release-contract-and-remaining-work)

**Development candidates only. Human review pending.** Verified local and remote main `37ce9d2fa0433eb05a6ba0bd42317fa3fa0a34ec` before branching. Tested host tools `3dd5f9539e6112e3da18c408cacfcdf89fc236da` on Windows x86-64 with clean tracked files and the existing untracked editor settings. No firmware, SDK, startup, security, bootloader, partition or storage policy change. No board connection, deployment, activation or distribution.

## Reproduce on Windows

Use the existing [Windows workspace](../.vscode/README-esp-idf.md) and reviewed outputs under tulip/esp32s3/build/native. The negative suite additionally uses native-validation/modula.bin. From the repository root:

```powershell
$python = '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
& $python -B tools/r11_packages.py prepare
& $python -B tools/r11_packages.py test
& $python -B tools/r11_packages.py verify
python -B tools/audit/check_licenses.py
```

[Tool](../tools/r11_packages.py) uses workspace Python 3.11.9, esptool 4.14.0, IDF gen_esp32part and w64devkit GCC 15.2.0. It creates two directories under ignored `tulip/esp32s3/build/r11-packages/` only after successful staging. An existing set is verified in place and never overwritten. Test operates in disposable directories. Verify checks both final directories, their complete contents and native remounts. There is no device operation or port argument.

**Reproducibility limit.** The trusted inventory is deliberately restricted to the exact audited binaries. Use the accepted project source channel to verify the inventory independently. File hashes alone cannot authenticate a publisher. A new build with different timestamps, digests or firmware needs a newly reviewed inventory before packaging. Never regenerate the expected hashes from untrusted input.

## Identity and resources

Modula 0.0.0-dev TULIP4_R11 at `eaf752ab86afb436dd82f39329aef0488fff8b3f`, tracked inputs clean, unrelated untracked editor settings. Only documentation changed through accepted main. The host changes live under tools. Reused [#21 final builds](NOJU_001D3B5_RESULTS.md) and [#13 inventory](R11_NATIVE_001_RESULTS.md#offline-inventory) with ESP-IDF 5.4.1, esp-14.2.0_20241119, AMY 1.2.220 and the same dependency lock. No new clean firmware build. The package checks require the audited audio-off BACKGROUND_ONLY cache settings, effective sdkconfig, ELF and exact images. The app descriptor ELF digest matches. Name and version remain external metadata.

Default BIN delta 0 bytes. Same ELF text/data/BSS 544,674 / 631,392 / 1,773,361 bytes and identical linked dependencies. No target formatter, additional task, RAM or runtime path. No new performance measurement. The 1,176,176-byte app occupies 288 sectors after rounding (1,179,648 bytes), leaving 2,555,904 sector-aligned bytes per 0x390000 slot.

## Measured inventory

Blank-only payload totals **23,422,496 bytes**. Table ranges below are proposed sector extents in hex with exclusive ends. Documentation and manifests have no device destination.

| File | Bytes | Proposed blank extent | SHA-256 |
|---|---:|---|---|
| partition-table.bin | 3,072 | 8000–9000 | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| ota_data_initial.bin | 8,192 | d000–f000 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| system.bin | 3,145,728 | 730000–a30000 | `957214815672fee1afa214b489e7e3ae0de460dd610dedf3b83a5b34a68fd655` |
| vfs.bin | 19,070,976 | a30000–1c60000 | `62637ca4f0ef30fab8c4b930bcec7fb3abeba1d22ba4114adaeeb12d4f8a9644` |
| modula.bin | 1,176,176 | 10000–130000 | `3f22c91c4c1961b67e124a6271219506546afad8f84ce48687a2079c0be8208c` |
| bootloader.bin | 18,352 | 0–5000 | `c468a0baeb0de6610e3f13b8e888d7e365434c5f4935af2312b12e4861cb730f` |

**tulip-app-only** contains the identical modula.bin as its sole payload. The two possible sector extents 10000–130000 and 3a0000–4c0000 are mutually exclusive. No slot is selected. No original is allowlisted and neither manifest authorizes deployment. Both directories also contain the following metadata.

| Directory | File | Bytes | SHA-256 |
|---|---|---:|---|
| blank-only | manifest.json | 3,507 | `b6ba4c9ef2c98c8a12c6ce5d9b18f4693e8a7fc91fec69950a0ea3ef3127dd9c` |
| blank-only | README.txt | 610 | `fb3c66bb1f5bc1c8975402efa5f257bf678df05188b2a260403d2caca3f30ae5` |
| tulip-app-only | manifest.json | 1,878 | `ec393b83a1e3668e67265aded1858bc8abe4a8e7521afc276e25056ac59457d3` |
| tulip-app-only | README.txt | 688 | `a66a585935fde740a3559abc626c1cec131bd0e771f4921975ceb5bf061e0fc6` |

Separate evidence remains in build/native (modula.elf, modula.map, sdkconfig, log), build/r11-probe (prepare/test/verify logs), [notices](../THIRD_PARTY_NOTICES.md), [license inventory](audit/LICENSE_AUDIT.md) and [recovery guide](M1_012B3C2C_VALIDATION.md#on-demand-recovery). No original assets, samples, personal dumps or logs included in either package.

## Automated results

- **Prepare, test and verify passed.** The [existing host fixture](../tools/test_esp32_storage/test_storage.c) uses vendored lfs2 multiversion and no malloc inside LittleFS, 32-byte read/program units, 128-byte cache, 32-byte lookahead and 100 block cycles. Two independent disk 2.0 formats per volume were byte-identical. Reload and default-version mount confirmed 768 and 4,656 blocks of 4,096 bytes, only dot entries, native writes and readback across remount in RAM, and disk version preserved. Original storage regression tests and separate AMY hook build passed. Corrupted directory diagnostics are expected in the existing failure fixtures.
- **51 [negative cases](../tools/test_r11_packages.py) passed.** Includes actual qualification BIN, invalid chip/revision, checksum and digest errors, missing/extra/oversized files, damaged volumes and free space, wrong geometry, invalid table MD5 and a valid recomputed table digest with altered geometry. Canonical manifest comparison rejects changed profiles, roles, lengths, overlaps, protected or active destinations, invented compatibility and deployment permission. Sector arithmetic independently rejects unaligned starts and rounded overflow. Five deployment verbs were rejected by the CLI.
- Development failures resolved. Windows CRT rejected exclusive C11 fopen mode, so the Windows fixture uses exclusive _open. The negative harness initially missed IDF's InputError on a corrupt table. Both corrections passed targeted reruns. Inventory consistency passed without implying license clearance.
- No skipped focused checks. Reused #21 Full 22/22 at 551ec2a5 plus final targeted R11 builds and #13 offline verification. Full exercises desktop audio and rebuilds both profiles. No production input changed and the new package cases run separately.

## Still open under #13

Limit future trials to the [audited matrix](R11_NATIVE_001_RESULTS.md#candidate-support-boundary), including ESP32-S3 rev 0.2, 32 MiB octal flash, 16 MiB octal PSRAM, ordinary ROM recovery and the reviewed security profile. Offline checks cannot identify a blank board, determine boot selection or prove compatibility.

1. After separate approval, prove blank status, ROM access, first boot without a fallback, IDF NVS initialization, empty volumes, unused OTA1 and drums, health, power interruption recovery and cold reboot.
2. For each explicitly qualified Tulip original, verify independent current backups and exports, exact boot chain, running and configured slots, both OTA records and intact fallback. Reject unknowns. Preserve original and shared data. Never use stock upgrade or generic flash_args. Trial confirmation remains gated and uninvoked.
3. Prove interrupted update, failed trial, return to compatible Tulip, newer data reconciliation and independent ROM restoration with an operator. App rollback cannot reverse shared data writes. Existing B3C and B4/B5 gates remain open.

> Installation is at your own risk. A failed update or restore can lose data or prevent startup. Verify backups and independent recovery first. Neither candidate is approved for use.

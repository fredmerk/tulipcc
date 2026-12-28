# R11-NATIVE-001 — standalone installation and return to Tulip

[Owner scope](https://github.com/fredmerk/tulipcc/issues/13#issuecomment-8149426158) · [Release contract](../ROADMAP.md#release-contract-and-remaining-work) · [Installation debt](TECHNICAL_DEBT.md#end-user-installation-and-recovery)

**Audit accepted in #13. Physical qualification remains open.** Modula 0.0.0-dev, TULIP4_R11, Windows host, accepted main `1272d4a6251a1c623d39c7e32e9f37f49291d24a`. Tracked tree clean at entry, unrelated untracked editor settings present. Documentation only. No device access, deployment, activation or new build.

**Keep the existing bootloader, table and both OTA slots.** No original Tulip executable or asset was found on the native startup path. Two valid filesystems are compulsory. A blank board needs provisioning. An upgrade needs a working trial boot and a recoverable original. Neither path is qualified for users.

## Evidence and limits

- [E5](MICROPYTHON_RETIREMENT_E5_RESULTS.md) established clean-checkout build independence from embedded MicroPython and TinyCC. It covers that dependency question only. [#12](PRESET_ASYNC_001_RESULTS.md) covers preset shutdown during blocked storage, including the targeted rerun after the Windows coverage sandbox failure. [#21](NOJU_001D3B5_RESULTS.md) records Full 22/22 at `551ec2a5` and both offline R11 builds after link retention at `eaf752ab86afb436dd82f39329aef0488fff8b3f`. Only documentation changed between those builds and accepted main.
- Inspected those existing outputs, SDK sources, compilation databases, ELF symbols and call sites. No fresh clean release build or runtime measurements. This proposal adds zero firmware code, RAM allocation or partition capacity. No claim of faster boot, lower heap use or new audio margins.
- [#20](B3C_RESUME_001_RESULTS.md) exercised an earlier qualification image on one already provisioned board. Its very quiet Init note and outstanding physical measurements remain open. [Original recovery](M1_012B3B2_RESULTS.md) demonstrated byte-exact restoration against two independent private 33,554,432-byte originals. Reuse that evidence and the subsequent backup checks. It does not prove a later user's data is in those copies.

## What actually boots

Paths below are under [tulip/esp32s3](../tulip/esp32s3/) unless indicated.

1. ESP32-S3 ROM loads the IDF second stage. The table and redundant OTA records determine the app. No factory partition. The ROM UART downloader remains the recovery entry independent of either app, the UI and both filesystems.
2. IDF brings up octal PSRAM. [native_main.c](../tulip/esp32s3/native_main.c) enters native C. [native_platform.c](../tulip/esp32s3/native_platform.c) checks PSRAM, initializes NVS and the default event loop. No pre-seeded application keys identified. NVS initialization may write or recover pages. Errors stop startup. Never erase incompatible NVS automatically.
3. Both [storage mounts](../tulip/esp32s3/native_storage.c) must succeed before UI startup. RGB 1024 × 600 via esp_lcd, GT911, native LVGL and FreeRTOS remain active hardware dependencies. No boot.py, Python asset tree or compiler runs. The USB SDK dependency does not start a host task. The external serial bridge is independent of USB MIDI.
4. Production remains BACKGROUND_ONLY with audio off. DIRECT_PSRAM is a separate local qualification path. native_audio.c starts multicore AMY/I2S via amy_esp_audio_start with native configuration, without default synths, input, startup bleep or MIDI transport. Qualification uses volatile NOJU presets and explicit scratch tests. The non-qualification audio path can bind native_preset_store on user storage. Retained preset and MIDI settings symbols do not imply startup activation. Keep all B3C/B4/B5 gates.
5. native_amy_storage.c routes explicit /sys and /user access and relative user paths. [amy_connector.c](../tulip/shared/amy_connector.c) retains run_amy and its drums mapping, outside the native entry path. AMY pcm.c needs a registered Gamma9001 buffer for those banks (256 and up). Built-in TR808 data is separate. Never treat erased flash as valid samples. Any future consumer needs the matching PCM table, byte order, length, rights and digest verified before registration.

## Before and proposed after

[Current CSV](../tulip/esp32s3/boards/N32R8/tulip-partitions-32MB.csv) matches both decoded tables, all flags zero, MD5 valid. Hex start + length in bytes in **both** configurations. End exclusive 0x2000000. Preserve every label, type and boundary.

| Region | Before | After | Clean board only | Existing compatible board |
|---|---|---|---|---|
| Boot + reserved | 0+8000 | 0+8000 | Approved IDF second stage | Keep installed |
| Table sector | 8000+1000 | 8000+1000 | Same table | Keep |
| nvs | 9000+4000 | 9000+4000 | Erased, test IDF initialization | Keep and check compatibility |
| otadata | d000+2000 | d000+2000 | Erased initial records | IDF selection only during approved OTA |
| phy_init | f000+1000 | f000+1000 | No payload, partition PHY init disabled | Keep |
| ota_0 | 10000+390000 | 10000+390000 | Initial app | Write only if inactive and expendable |
| ota_1 | 3a0000+390000 | 3a0000+390000 | Leave free | Same rule |
| system | 730000+300000 | 730000+300000 | Empty LittleFS /sys | Keep all files |
| vfs | a30000+1230000 | a30000+1230000 | Empty LittleFS /user | Keep all files and presets |
| drums | 1c60000+3a0000 | 1c60000+3a0000 | Leave unused | Preserve raw samples |

Each slot holds 3,735,552 bytes (912 sectors). No migration. Moving data would invalidate hard-coded mount checks and existing recovery ranges. Removing a slot would sacrifice the fallback. Neither change solves an identified capacity problem.

The data/fat subtype is historical. These are LittleFS volumes. The pinned lfs2 2.8.x multiversion implementation checks type, label, address, size and 4096-byte erase geometry. Fixed buffers use 32-byte read/program units, 128-byte cache, 32-byte lookahead and 100 block cycles. Writes are blocked during initial inspection. Disk 2.0 and 2.1 are supported, with a compatible remount for 2.0. No linked formatter or automatic repair. [Fixture evidence](M1_011C_RESULTS.md) includes rejection of erased/corrupt media without writes. It does not demonstrate first boot with both volumes empty on hardware.

For clean provisioning, reuse the host fixture approach with the pinned implementation to generate two empty **formatted** disk 2.0 images, 768 and 4,656 blocks. Verify independently by mounting, enumerating and checking version and size. Full images still total 22,216,704 bytes. No sparse-write savings assumed. Avoid the legacy tulip/fs_create.py combined image and Python/system payload. Omitting amy/build/drums.bin avoids 3,735,788 bytes of initial payload (SHA-256 `798231ca8343bff414ec2effbabfee8bffaa2515ae1cb98016f1303b3a94c441`, 65,300 bytes spare in that partition). No flash space reclaimed. Never apply empty images to an upgrade.

## Build and identity checks

Use the documented [Windows build](../.vscode/README-esp-idf.md), Build-Tulip.ps1 and Enter-TulipIdf.ps1, Python 3.11, ESP-IDF v5.4.1 `4c2820d377d1375e787bcef612f0c32c1427d183`, Xtensa GCC 14.2.0 esp-14.2.0_20241119, esptool 4.14.0 and AMY 1.2.220 `a3bd14b6c6594ac01ee075e30e07c511bb89c471`. Preserve dependencies.lock, four build-local AMY patches in amy_sources.cmake, two I2S fixes in idf_i2s_backport.cmake, vendored pins, notices, licenses and [retirement evidence](MICROPYTHON_RETIREMENT_E4_RESULTS.md).

CMake selects MODULA_NATIVE and MICROPY_BOARD TULIP4_R11. Its mpconfigboard.cmake supplies TULIP4_R11 and MAKERFABS. Native base/240 MHz defaults, boards/sdkconfig.tulip, N32R8 and R11 board defaults then sdkconfig.native supply effective settings. N32R8 is a reused path. CPU 240 MHz, octal DTR flash and PSRAM at 120 MHz with instruction and rodata fetch in PSRAM. Preserve the distinct boot image/flash arguments DOUT 80 MHz 32 MB. Retain the existing XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND warning record for review.

native.cmake builds native LVGL from lv_binding_micropython_tulip. The two main-component compile lists contain 335 and 338 units, including 285 LVGL units each, with no VM core, TinyCC or usb_host.c there. Keep AMY TULIP policies where active, including api.c PSRAM allocation, patches.c multicore voice bias and amy.h placement attributes. VM-specific hooks in amy_midi.c and parse.c are excluded. See [AMY audit](M1_011G_RESULTS.md).

**No cleanup needed for installation.** If later approved, introduce neutral project-owned aliases only where they prevent operator confusion. Keep vendor paths, active macros and history. Update scripts, docs and QA together. Compare clean builds for effective configuration, defines, compiled units, link inputs, symbols, image segments, table and boot behavior. Explain timestamp/checksum differences. No measurable gain established from renaming.

### Offline inventory

Under build/native (D) and build/native-validation (Q). SHA-256 of complete files. Both sdkconfig hashes are `196665ba6b6b20062fb1e049d4a609f04a6671ca307c4af77dbca4cd7e4b5396`, both sdkconfig.combined hashes `a5144a77626e03ad097b7bad324e9b38963220cbbb91e75e12ed13a29d05895d`.

| File | Bytes | SHA-256 |
|---|---:|---|
| D bootloader/bootloader.bin | 18352 | `c468a0baeb0de6610e3f13b8e888d7e365434c5f4935af2312b12e4861cb730f` |
| Q bootloader/bootloader.bin | 18352 | `9629121583fa2aa1536395a2ab55882ca458e9acb0ac7d637bc415c2276b05e9` |
| Both partition_table/partition-table.bin | 3072 | `796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b` |
| Both ota_data_initial.bin | 8192 | `7d2c7ac4888bfd75cd5f56e8d61f69595121183afc81556c876732fd3782c62f` |
| D modula.bin | 1176176 | `3f22c91c4c1961b67e124a6271219506546afad8f84ce48687a2079c0be8208c` |
| Q modula.bin | 1187008 | `efe3c7908007b6ecb2e5269f5ad55ce8fa05b99f4a94f60c24847fb467cf6d7c` |
| D modula.elf | 11223536 | `9701c5c4fa7d0b73b4525c1e700555fe22b69c61efb02590ffb0f504f5beee96` |
| Q modula.elf | 11315052 | `117ef3565f754530ec6fe9cbe1fb5f8f5b94a11667622f5fa1f7929d0811dea9` |

Offline esptool image_info verified all four image checksums and appended hashes. App ELF digests match. Bootloaders differ in 39 bytes including six timestamp bytes, checksum and digest. Q adds 10,832 app bytes. D and Q leave 2,559,376 and 2,548,544 bytes before sector rounding. App descriptor project name and version are excluded. The generated git-describe string cannot identify a release. Neither profile is an authorized installer.

Generated flash_args places bootloader, table, all-FF initial OTA data and app at 0, 8000, d000 and 10000 hex. It omits both volumes, NVS and samples. **Never replay this set as an upgrade.** It can replace the boot chain, selection and a good app while still leaving blank storage unmountable.

## Candidate support boundary

No public combination is qualified. Reject unknowns before writing. No automatic support for future revisions.

| Check | Narrow candidate for later tests |
|---|---|
| Board | Physical TULIP4_R11, ESP32-S3 rev 0.2, eFuse block rev 1.3, external CH340K ROM UART, verified boot/reset access and stable power |
| Memory | FLASH_TYPE=1, 32 MiB octal 3.3 V c2/8039, 16 MiB octal PSRAM at 120 MHz with passing memory test |
| Security | Ordinary ROM download, SECURE_BOOT_EN, SPI_BOOT_CRYPT_CNT, SECURE_VERSION, ENABLE_SECURITY_DOWNLOAD and DIS_DOWNLOAD_MODE all zero. No anti-rollback or eFuse changes |
| Boot chain | Exact table above plus reviewed reserved sector contents and rollback behavior. Lab installed 18,352-byte loader SHA-256 `51883a24c23e81a0944a6b720dd7a84fca776c6d9cb42b5c789d1037b9cb17ce`. Prior timestamp exception is device-specific. Qualify a clean package loader independently |
| Original | Lab strings TULIP4_R11 and 82e69df-dirty only. Require exact original image hash, version, updater behavior, valid slot and tested return per allowlisted build. No original release currently allowlisted |
| Data | Validate each LittleFS disk version in both directions, NVS compatibility, original sample contents and user export. Native 2.0/2.1 support alone cannot certify Tulip return |

## Three distinct procedures for later approval

**Known lab development.** Reuse the [short preflight](M1_012B3C2C_VALIDATION.md#read-only-preflight-and-proposed-write) only for the same identified device and accepted baseline. Check power, ROM UART, chip, flash, security, boot/table prefix, both OTA records selecting stable OTA1, backup currency and exact app/erase extent. #20 wrote 1,184,128 bytes at 0x3a0000 through erase end 0x4c1fff using normal esptool hash verification and no_reset. No selection change. This overwrites the selected slot and depends on independent ROM recovery. Recompute all bounds per image. Keep activation separate and control serial reset lines even when opening a monitor.

**Clean first install.** Require positive proof of blank hardware and explicit provisioning approval. Unknown or partially populated media goes to recovery assessment. Build a clean pinned production package, verify it offline, enter ROM, provision the unchanged table, initial OTA records, both empty images and ota_0, with the approved standard second stage last and reset inhibited. Verify each range before separate activation. Leave NVS for SDK initialization. With erased OTA data and no factory app, the pinned [bootloader](https://github.com/espressif/esp-idf/blob/v5.4.1/components/bootloader_support/src/bootloader_utility.c) tries ota_0 and can record it VALID on initial boot. There is no previous app to rescue a bad first boot. Require external health evidence and a second cold boot. On interruption re-enter ROM, identify partial state against the manifest and restore missing or damaged approved ranges before retry. Never infer blank status from failure to boot.

**Existing Tulip to Modula.** First verify actual recovery access and a current private same-device backup including both slots, boot chain, OTA records, NVS and data. Verify independent copies and export user files separately. Reuse proven copies only while current. Check the running and configured apps agree, stable records and intact fallback, no pending trial and authorization to replace the inactive contents. Preserve all shared data and the running original. Defer incompatible data writes during trial.

- [Tulip upgrade()](../tulip/shared/py/tulip.py) demonstrates a possible friendly entry via the existing Partition API. Its rolling/PR download can replace /sys in place first, streams 4096-byte padded blocks to get_next_update, selects with set_boot and can reboot after errors. No adequate authenticated exact-length preflight. The inspected _boot.py can confirm after a mount exception. This source does not prove what a particular board runs. Do not invoke the stock upgrade.
- Prefer a separately reviewed local app-only path on versions exposing the required Partition operations. Verify the complete file before writing, verify inactive readback before selection and require the installed loader's proven trial semantics. Reject versions lacking those guarantees. Where IDF already owns updates, use [standard OTA](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/system/ota.html) begin/write/end then set_boot_partition. No custom loader, remote service, manual OTA record edits or system replacement.
- With rollback enabled, NEW becomes PENDING_VERIFY. On reset an unconfirmed trial becomes ABORTED and a previous valid image can boot. A hang still needs reset. [native_platform.c](../tulip/esp32s3/native_platform.c) checks running versus selected slot before confirming a pending app. Its gate requires display, audio, MIDI, USB host, touch, both volumes and application. **Current native startup never calls modula_platform_confirm_boot.** It can park on failure. There is no complete native updater or production trial acceptance path. Preserve that gate and audio-off policy. Defer public trials until separately approved startup work satisfies it. On failed health use IDF invalidation and rollback only with a verified fallback, otherwise use ROM.
- Keep the original slot until a deliberate next-update decision. A second alternating update could destroy it. To return, export newer data first. Select a verified intact compatible original via supported OTA APIs only when it can accept the shared data and confirm itself. Otherwise use [ROM recovery](M1_012B3C2C_VALIDATION.md#on-demand-recovery) with verified same-board ranges or a coherent full original, verify readback before restart and reconcile compatible newer exports separately. App rollback cannot undo NVS or filesystem changes. Never restore another device's dump.

## Package and remaining acceptance

1. **Offline, after review.** Reproduce from a clean pinned checkout. Authenticate a manifest independently of the transfer with release version, Git SHA, clean state, board/revision and security limits, SDK/tool/dependency pins, profile, per-file destination, exact length and SHA-256. Include production BIN only for upgrade. Clean package additionally requires the identified loader, table, erased OTA initializer and both verified empty volumes. Archive ELF, map, sdkconfig, build logs, licenses and recovery instructions. Keep personal backups outside the package. Reject wrong chip/revision, bad headers, segment checksums, hashes, truncation, trailing bytes, overlap or any sector-rounded erase beyond the approved partition. Test wrong targets, bad records and incompatible disks without writes.
2. **Separate physical approval.** On representative blank hardware prove ROM recovery with no app, power loss during each provisioning range, verified retry, first NVS initialization, both empty mounts without assets or samples, PSRAM test, selected app identity, display/touch, expected audio-off state, stable cold reboot and persisted user data. Reject missing/corrupt volumes and incompatible NVS without destructive fallback.
3. **Separate update and activation approval.** For each allowed original and slot direction test interrupted transfer, erase, partial write, verification, each selection transition, first boot crash/hang/reset, failed storage and health checks, interruption before/after confirmation and a subsequent cold boot. Confirm actual records, image identity, fallback and unchanged protected ranges. Exercise successful health checks only after the existing gates permit them. Demonstrate return before and after a second update, including independent ROM recovery with an unusable app, restored original boot, files, presets, samples and user-visible operation. Record expected SDK writes separately from unexpected changes.
4. Keep #13 open through representative recovery and operator rehearsal. Implementation, hardware writes, activation and distribution each require their own approval.

> Installing Modula is at your own risk. A failed update or restore can leave the device unable to start or erase your files. Back up the device and your presets first. Stop if you cannot verify the backup and recover the device.

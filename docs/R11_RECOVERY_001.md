# R11 recovery rehearsal (#34)

One development R11, Modula 0.0.0-dev Writes, clean [main 63187e2d](https://github.com/fredmerk/tulipcc/commit/63187e2dabbe87d04b258ebe9b8ef44415db6d91). Internal trial only. The owner waived retention of current Modula data for this unit. Never export it or publish device logs, dumps or identities. Keep the two Tulip originals, touch archives and RC1 read-only. Review this plan before the physical trial. Flash permission alone does not cover controller changes or runtime activation.

## Reproduce on Windows

From the repository root with the [existing IDF environment](../.vscode/README-esp-idf.md), keep the [#33 build](https://github.com/fredmerk/tulipcc/issues/33#issuecomment-8217799752) in `build/play-writes`. Preparing the candidate also needs this lab's existing private original pair, #32/#33 evidence and CAL09 kit under the ignored ESP build directory. The second command can run independently with just the package and project tools.

```powershell
$py = '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
$pkg = 'tulip/esp32s3/build/r11-writes-63187e2dabbe/blank-only'
& $py -B tools/r11_recovery.py
if ($LASTEXITCODE) { throw 'Rehearsal failed' }
& $py -B tools/r11_recovery.py --verify-package $pkg
if ($LASTEXITCODE) { throw 'Package refused' }
```

Both commands stay offline. Default execution tests disposable copies and publishes a local directory only on success. It verifies an existing candidate without replacing it. The package has six payloads plus README and a canonical manifest. SHA-256 of manifest.json is `1450aed03bf76b186740b5e71d0679f035124c4e5d6edb8d4e168e43f8b0487c`. Keep loader and app together. The [#22 packages](R11_NATIVE_002_RESULTS.md) have audio disabled. Neither those nor an RC1 file can substitute.

## Proposed physical sequence

All ranges below are hexadecimal bytes with exclusive ends. Stop on any mismatch, unstable supply, pending write, uncertain device state or failed verification. Keep reset inhibited after each transfer. Operator checks are limited to steps 3 and 6. No USB MIDI keyboard required.

1. **Identify.** Confirm the known board is idle and storage is quiescent. If Writes is running require successful Hold STOP first. Follow the [ROM preflight](M1_012B3C2C_VALIDATION.md#read-only-preflight-and-proposed-write) with the [#33 checks](https://github.com/fredmerk/tulipcc/issues/33#issuecomment-8217799752), replacing historical hashes and ranges with this plan. Use CH340K at 115200, one exclusive connection, inactive DTR/RTS. Sync an existing stub without reset or use BOOT and EN to enter ROM. Match the private device identity, ESP32-S3 rev 0.2, 40 MHz, octal 32 MiB flash and 16 MiB PSRAM, ordinary download, secure boot and encryption off. Require the original prefix/table, OTA sequences 1 and 2 VALID with valid CRCs, selected OTA1 with #33 Writes and FF padding through 4e0000. Compare the protected ranges against the original, including OTA0, NVS, system and drums. Only OTA1 and user volume differences are expected. No current dump.
2. **Return the GT911 to Tulip.** Use the separate reviewed CAL09 RAW grid (`build/rank1-diag/modula.bin`, SHA-256 `2b486670e6cd451c6f7288bc93eee9de7d69286425fbed2e56c45cd4ebecc732`) temporarily in selected OTA1 at [3a0000,40e000). Verify transfer, readback and FF tail before running. Use the private kit's GT30 protocol with fresh session logs. Never replay historical scripts with spent markers or old image checks. Twice read the 11 ID bytes and 186 config bytes via `GT30 READ`. Require identical complete blocks matching the archived original or rank 1, a valid checksum and Fresh clear. Skip if already original. From rank 1 send `GT30 RESTORE768` with the hex-encoded **original** block once. Require APPLIED and two original reads immediately and after cold power. Expect 1024 × 768. On disagreement stop without retry. Flash restoration alone cannot change this controller.
3. **Restore and test Tulip.** Back in ROM, verify the grid and unchanged protected bytes. Compare in RAM and restore only differing 4 KiB sectors from the verified original, first VFS [a30000,1c60000), then OTA1 [3a0000,730000). Read back each changed span. Stream the whole 32 MiB into SHA-256 and require the original digest from [#32](../tools/test_r11_recovery.py) before boot. **Test 1** — boot Tulip, check touch at centre and edges, a TRS note and sound, then cold restart. Wait for all writes to finish. On failure stop before blanking.
4. **Prepare blank media separately.** Recheck ROM identity, boot chain and stable selected OTA1. Run the same verified temporary grid in OTA1. Require original reads and `GT30 CHECK` returning RETURN-READY with the exact original. Send `GT30 RANK1RAW` with the original block once. Require APPLIED and two exact rank 1 reads now and after cold power (1024 × 600). Return to ROM. Require reserved [5000,8000) and phy_init [f000,10000) already FF. Preserve them and all eFuses. Stop on unexplained board data. Erase only [0,5000), [8000,f000), [10000,2000000). This removes both apps, OTA records, files, samples and NVS. The original NVS contains a PHY cache retained in the Tulip originals. IDF 5.4.1 can recalibrate when RF starts with missing cache. Do not seed NVS. Re-enter ROM with no application and require every byte of all 32 MiB to be FF.
5. **Install only on verified blank media.** Run the standalone verification again. Use the table below in order. With the existing esptool 4.14.0 stub session, use `--before no_reset_no_sync --after no_reset_stub` only on that synchronized handle, one `write_flash --flash_mode keep --flash_freq keep --flash_size keep --compress <offset> <file>` per non-FF payload. Verify all-FF records without rewriting. Check transfer digest, byte readback and FF padding per extent. Compare every other sector to FF, including OTA1, NVS and drums. Require full flash SHA-256 `0fea802c0a26bbcffab68e3942ea1d670eaf2ecb1c073b97b56ef0cc670b34b2` before boot.
6. **Test 2** — start Writes with passive UART logging. Require a single OTA0 boot, successful PSRAM, NVS initialization and both mounts, no recovery loop, READY/Disk, WRITES 63187e2dabbe, Init and empty user slots. Check NOJU touch including corners, MIDI TRS and sound. Use Hold STOP, confirm clean shutdown and cold boot again. Confirm the same firmware identity and ready state. If no presets were saved, verify that user slots remain empty. Otherwise, verify that the saved presets retain their settings. Verify OTA0 VALID with sequence 1 and correct CRC, OTA1 and drums still erased. First boot may change OTA and NVS bytes. Do not compare a post-boot image with the pre-boot hash.

| Order | Payload | Sector span |
|---|---|---|
| 1 | partition-table.bin | 8000–9000 |
| 2 | ota_data_initial.bin (FF) | d000–f000 |
| 3 | system.bin (empty LittleFS 2.0) | 730000–a30000 |
| 4 | vfs.bin (empty LittleFS 2.0) | a30000–1c60000 |
| 5 | modula.bin (OTA0) | 10000–150000 |
| 6 | bootloader.bin | 0–5000 |

**[Physical result on the development R11](https://github.com/fredmerk/tulipcc/issues/34#issuecomment-8227991095).** User slots 065–128 were empty after installation. The operator then saved presets and confirmed their settings after a cold boot. Both Hold STOP sequences completed cleanly. Readback confirmed OTA0 VALID (sequence 1, matching CRC) and erased OTA1 and drums. The cold-boot capture missed the ROM banner. The final restart captured one complete boot sequence.

**Interrupted operation.** Stay in ROM or re-enter with BOOT and EN. Repeat identity, security and state checks. During Tulip restore, reconcile only the approved ranges against the originals. During clean installation, reject partial media, repeat the separate erase and blank proof, then install from the beginning. No fallback app exists. For a full return after blanking, first restore the coherent original flash through ROM, verifying data and slots before writing its bootloader last. If the touch profile still needs restoration, use the verified temporary grid on that original layout, repeat steps 2 and 3 before starting Tulip. An unknown touch block needs independent investigation. Never guess register values.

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

## Portable offline kit

From the repository root, use the lab IDF Python with the verified #13
kit already present. Export to a new private folder and run the offline tests.

```powershell
& $py -B tools/r11_install.py --export tulip/esp32s3/build/portable-review
if ($LASTEXITCODE) { throw 'Discard incomplete export' }
& $py -B tools/test_r11_install.py
```

Only [modula_install.py](../tools/modula_install.py) and its sibling
`kit` (format 1 manifest and six payloads) are needed to [verify and
preview](INSTALL.md#check-a-portable-kit-without-a-board). No ELF, Git,
IDF, serial library or private history travels with them. A future
distribution also needs instructions, applicable notices, source obligations
and an independently published archive digest. Keep those outside `kit`.
The manifest binds the full revision and ELF digest. The application itself
exposes a 12-character revision prefix. The checker fixes the table, boot
chain and empty volume fingerprints independently of the manifest.

### Execution and recovery

[Manual ROM inspection](INSTALL.md#read-only-inspection-on-windows) uses
an explicit port and inactive control lines. The diagnostic callback can
read ranges, compare device digests and recheck identity. It has no writer.
The explicit writer shares the RAM planner and the private esptool transfer.
The tests substitute a fake device and check the arguments. Both reject stale
snapshots, changed identity and invalid destinations, require explicit
execution and separate clean data loss acknowledgement, then check each
range and the final contents. No automatic retry.

**Observed on one development R11.** Manual ROM entry and temporary RAM
reader approved. Chip rev 0.2, 32 MiB flash, 16 MiB PSRAM and security
profile matched. GT911 rank 1 is historical. Loader and table matched.
OTA0 VALID sequence 1 with correct CRC, second record empty, OTA0 matched
the padded 7d826f2139ce application and OTA1 was blank. This establishes
configured selection only. Update and recovery needed no changes. Clean
installation would erase [0xd000,0xe000) and replace [0xa30000,0xa32000),
losing user data. No flash writes or erases. No user dump retained.

**Boundaries.** Clean supports verified blank media or that exact matching
layout with a disposable user volume. For a different candidate, update
requires the previously verified `--previous-kit`, independent evidence of
`--running 0` or `--running 1`, `--backup-verified` and `--storage-compatible`.
These are operator attestations covering this unit, both filesystems,
preferences and old-version data compatibility. The tool cannot certify
them. Do not supply them on uncertainty. Preserve the active image, any
existing fallback, shared data and NVS. Staging leaves OTA records alone.
Stage only into a blank inactive slot or recognize a complete match. With `--repair-app`, recovery
can complete matching staged sectors. Missing selected app repair is a
RAM exercise only. Unknown corruption, bad CRCs, ambiguous
slots and unconfirmed trials require manual review.

### First OTA trial

Private Writes candidate `887e35d73f747898c6a04dad52555a8adff08dd7`, clean,
0.0.0-dev. Reuse the Writes flags from `.vscode/Build-Tulip.ps1` with the
workspace IDF environment and separate `-B build/ota-final-001`. Retain the
#34 loader and fixed kit components. Only the application and associated
manifest fields change from #52. Candidate BIN SHA-256
`cbf7fef4ca52b1d3485c8a08fbab03a4cf4b326d28ab5276e61e9b01ddab0a02`.
If the historical state is reconfirmed, stage 831,888 bytes plus 3,696 FF
bytes in [0x3a0000,0x46c000), 204 sectors. Selection, pending and acceptance
each affect one further sector cycle at the same address, 0xe000.

Offline checks passed for 27 installer cases, 36 native startup and platform
scenarios (run the `startup` helper in `tools/test_r11_recovery.py`), plus the
IDF test below. The final ELF calls the gate before servicing commands. The
BIN grew by 320 bytes with unchanged IRAM, DRAM data and BSS section sizes.
The actual kit pair passed a RAM trial and continuation after one staged
sector. These checks do not establish real boot, sound or data retention.

**Initial physical stop on 2027-01-01 (#13).** Fred identified WRITES 7d826f2139ce before ROM and
waived current backup for this development unit only. A private host copy
checked the approved identity and kit pair without claiming a backup.
ROM identity, security, geometry, boot chain and OTA0 bytes including
padding passed. The preview matched the bounds above. The single attempt
stopped in esptool 4.14.0 before flash erase or payload transfer. No retry,
selection or application restart. Post-stop reads confirmed the loader and
table, original padded OTA0, unchanged VALID seq 1 and erased second record,
and a fully blank OTA1. The board remained in download mode. Candidate boot and
confirmation were untested at this point.

The generic transport passed a resident stub to esptool.main without the
private installer's pre-transfer sync and identity check. run_stub tried to
reload it and mem_begin rejected overlapping RAM. The mocked main missed
this path. Windows then reported a locked temporary file during cleanup.

### Supervised OTA1 result

On 2027-01-01 installer `93dcbaae` synchronized the resident RAM loader
and checked the target on the same UART before each transfer. It bounded
retries on the wrapper created by run_stub and on individual blocks.
The Windows cleanup closes the specific input retained by esptool on
early failure and reports secondary errors separately. All 30 installer
tests passed, including the original failure and corrected dispatch through
real esptool 4.14.0 with simulated device replies. Nine private checks passed
with the same waiver restriction and the unchanged kit pair.

After detecting the previous stub, the operator session started from ROM
to verify security and load the pinned stub. The newly authorized attempt
programmed OTA1 once (204 sectors) and selected NEW seq 2 once (one sector)
after full readback. No other host ranges changed. Following two normal
boots and clean Hold STOPs, both complete records matched VALID seq 1
and VALID seq 2 with correct CRCs. PENDING_VERIFY is inferred. Both padded
images matched, including the SHA-256 of each unpadded BIN. Loader and
table matched. Fred reported stable play, revision `887e35d73f74`, test
slot 127 and TRS channel 1 on restart. No audio fault, MIDI overflow or
touch overflow was reported by either shutdown. The waiver applies only
to this unit. Do not repeat this first transition with two valid records.

### Selection and recovery limits

The #52 image has no startup confirmation or updater. IDF 5.4.1
`otatool.py` changes sequence and CRC but leaves a blank state UNDEFINED,
which bypasses trial monitoring. For this first transition only, the host
uses the exact second sector checked by [the SDK test](../tools/test_r11_ota.py).
Run `& $py -B tools/test_r11_ota.py` with the pinned checkout. It compiles
the original IDF entry, selection, boot and confirmation code with RAM
storage and ROM substitutes. This is a host write of IDF data, outside the
device API. No general sequence calculator or bootloader change is involved.

Require OTA0 running and VALID seq 1 with the exact old app, erased second
record, matching loader and table, and blank or fully staged OTA1 with empty
tail. After each transfer verify the bytes. Before selection read both
applications including padding, loader, table and both records again.
Only [0xe000,0xf000) receives NEW seq 2. Read back both records. The CRC
covers the sequence only. After any error or power interruption stay in ROM
for reconciliation. Never assume atomicity or retry automatically.

The bootloader changes NEW to PENDING_VERIFY. The Writes main task checks
PSRAM, NVS, event loop, both mounts, panel and touch, first audio block,
active NOJU, disk session and worker, TRS, USB host and control readiness
before servicing requests. It rejects a pending stop or reported critical
fault. No external device or wait is required. The [native gate](../tulip/esp32s3/native_platform.c)
compares selected and running partitions, accepts VALID without writing,
and calls `esp_ota_mark_app_valid_cancel_rollback` once for PENDING_VERIFY.
NEW, INVALID, ABORTED, UNDEFINED or a mismatch fail closed in the app.
Failure latches the first error. Silence and drain before shutdown or retain
dependencies on uncertain release. No automatic reset. If still pending
at the next boot, IDF marks the entry ABORTED and can return to intact OTA0.
A missing or damaged fallback needs ROM recovery. No rollback after VALID
is implied.

Mount and restore do not format, bulk migrate or resave the bank. A damaged
optional record can fall back to Init or default MIDI without replacing it.
v1/v2 load with Noise zero. Explicit saves use v3. Preserve original files
for firmware without v3 support. NVS initialization can maintain its own
metadata. Check presets, remembered selection, MIDI, touch and audio after
first boot and restart. Power loss, rollback and recovery still need physical validation.

**Recovery.** Treat a partial transfer, failed readback or failed first
boot as unverified. Enter ROM with BOOT and EN and verify the intended kit
offline. Reconcile the actual layout before any repair. For Modula preserve
a known-good slot or separately authorize a verified blank reinstall. For
user data restore only compatible records from the same unit, retaining v1/v2
copies for older firmware. For Tulip use the historical procedure below
with that unit's own verified originals and separate GT911 archive. No
automatic touch changes or generic restore are supported.

## Current Writes kit

For [the #13 clean procedure](INSTALL.md#private-clean-installation-on-the-development-unit-13)
keep the historical trial above unchanged. Use the clean [#52 build](LICENSE_R11_001.md)
from `.vscode/Build-Tulip.ps1 -Playable Writes` at 7d826f2139ce.
The [installer](../tools/r11_install.py) checks the pinned application, ELF,
sdkconfig, build profile and generated flash offsets. It retains the verified
#34 loader after comparing the #52 loader outside the timestamp and checksum
fields. Keep the #34 recovery directory available. A different build needs
a new reviewed inventory.

From the repository root with the IDF Python defined above, run
`& $py -B tools/r11_install.py --prepare` and
`& $py -B tools/test_r11_install.py`. The private directory is
`tulip/esp32s3/build/install-7d826f2139ce`. Its manifest SHA-256 is
`e9601eb13ab468dfe7586879e0f2112fc010eb4fdd4e5252af8f1db40bacfed6`.
The manifest grants no deployment permission. Live operation additionally
requires the private same-unit recovery pair, touch references, grid,
prior identity records and, for RC2, the original application witness.

The two inputs converge to one clean layout before startup. On blank media
write the table, empty LittleFS structures, OTA0 and finally the loader.
On this lab RC2 verify the prefix including OTA selection, active application,
empty fallback, system and drums before replacing user storage and OTA0.
Clear stale sectors including NVS, OTA records and the previous app tail.
Leave matching regions intact. Recheck written bytes with padding and compare
the complete layout by device-side block digests. Only then reset.
Erased OTA records select OTA0 on first boot. No previous app survives.
Supply initialized volumes because the native mount deliberately refuses
unformatted storage. No Tulip files or MicroPython runtime are required.

### #13 supervised result on 2027-01-01

The identified development R11 matched the private RC2 preflight. One
campaign, no full erase. Two compressed transfers replaced the first two
VFS sectors and 204 OTA0 sectors including padding. Two explicit erases
cleared the first OTA record sector and 117 stale app sectors. No other
installer writes were needed. The loader, table, system volume and already
blank NVS matched. Each transfer passed byte readback. Device-side digests
matched the full expected layout before reset. No current dump was taken.
The first 22 seconds showed one boot and one platform, storage, display,
touch and audio ready marker. These counts exclude normal runtime storage
operations. No change to GT911, eFuses or hardware security.

The blank path, interrupted transfer, failed readback and startup verdict
were tested offline. Reuse #34 for physical blank installation and Tulip
return. Keep backed-up upgrade, interruption and failed-first-boot recovery
with restored user data open for end-user qualification.

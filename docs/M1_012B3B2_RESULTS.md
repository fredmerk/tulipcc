# M1-012B3B2 — Reversible R11 I2S fault-validation procedure and results

**Status — hardware validation passed on December 21, 2026. Original local
evidence was independently reconciled in M1-012B3C-2a on December 22, 2026,
and is included in the later [conditional R11 development acceptance](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review).** The
[hardware validation result](#hardware-validation-result--2026-12-21) is
recorded first. The later sections retain the artifact inspection,
procedure and offline checks as prepared before the hardware session. Any
repeat hardware session requires new explicit approval. Native audio
activation remains deferred.

## Hardware validation result — 2026-12-21

**Provenance:** the results and procedure deviation in this table were
originally transcribed from the operator's report. The later independent
reconciliation below compares the original local evidence with that report.
No hardware access, build or test was repeated during reconciliation.

| Item | Operator-reported result |
| --- | --- |
| Hardware | TULIP4_R11, ESP32-S3 |
| Target DMA descriptor and buffer array fault cases | PASS |
| Target PM lock fault, mutex release and new-channel retry | PASS |
| Test execution | Completed within 972 ms |
| Authorized write range | `[0x3A0000, 0x3D7000)` |
| Pre-boot flash verification | Passed |
| Post-test flash verification | Passed |
| Protected flash regions | All remained intact |
| Flash restoration | Complete 32 MiB verified byte-for-byte |
| Restored flash SHA-256 | `e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa` |
| Original backups | Both preserved |
| Normal Tulip operation | Confirmed by the operator |

The reported write range matches the OTA 1 footprint calculated under
[Execution strategy](#execution-strategy) and the original session plan,
both verified during independent reconciliation.

### Procedure deviation

Opening the serial monitor triggered a boot despite `--no-reset`. Both
expected results were captured. No second test boot was attempted. A future
procedure must not assume that `--no-reset` prevents a boot when the monitor
opens.

### Independent raw evidence reconciliation — M1-012B3C-2a

**Result — confirmed.** Reviewed on December 22, 2026, using the original
ignored local session directory
`tulip/esp32s3/build/m1-012b3b2/device-20261221-192242/`. The recorded
hardware session ran on `main` at
`8c36a097078bc72b087d6581d5ddbf53db5bab08`, Modula `0.0.0-dev`, with the
pre-existing untracked `.vscode/settings.json`. The preserved candidate's
project description reports `tulip-windows-baseline-50-geda227b4-dirty`
(build baseline `eda227b4a7a2109cbb75919be946bf952e0dd174`), target
`esp32s3`. It predates the session commit. Reconciliation ran on
`modula/m1-012b3c-native-audio-integration` at
`75c4afd083ef13409c94c94df005f3c20180f4ba`, dirty with these documentation
changes and the existing local settings. No source or binary was rebuilt.

| Check | Independent evidence and result |
| --- | --- |
| Device identity | Eleven saved identity, security, flash-ID and write logs agree on COM7, the same full approved MAC (suffix `d1:14`), ESP32-S3 revision 0.2. The original selected app contains the expected `TULIP4_R11` and `82e69df-dirty` identity strings. The operator records the CH340K bridge and target board. |
| Security / flash | Initial and pre-write security and flash-ID records are identical. Both eFuse JSON files are byte-identical. All eleven readable fields agree: eFuse block revision 1.3, `FLASH_TYPE=1`, `SECURE_BOOT_EN=0`, `SPI_BOOT_CRYPT_CNT=0`, `SECURE_VERSION=0`, `ENABLE_SECURITY_DOWNLOAD=0`, `DIS_DOWNLOAD_MODE=0`. Security flags zero; 32 MiB octal flash, manufacturer `c2`, device `8039`, 3.3 V. Ordinary ROM download was permitted. |
| Image identity | Candidate size 223,552 bytes, SHA-256 `286873212d1c735a2991758f2b9009637e493cd20beab95cf4155bda5c8323cb` matches the actual local candidate, plan and exact app bytes in both test readbacks. Parsed checksum `0x3e`, validation digest `2d16e6a0c4cc5fe7c02c590bb7903049d570ae5b3a1ce710e0567c88eab7d0b1` and mapped-segment alignment are valid. The original selected app checksum, digest and alignment also pass. The saved ELF SHA-256 `3a93f848b8701714ea6363682c7c0ea5481b6417b9ed54bd4b706470a7148a6e` agrees with the full image-info record and the abbreviated hash in the boot transcript. |
| Installed bootloader and review | The initial exact-identity gate rejected the installed bootloader. Its 18,352-byte image is the exact original backup prefix and saved session reference, SHA-256 `51883a24c23e81a0944a6b720dd7a84fca776c6d9cb42b5c789d1037b9cb17ce`. Recomputed the checksum and appended digest and compared every byte to both known product bootloaders and the JSON review. The 42 legacy-reference and 43 native-reference differences are exclusively 9/10 compile-timestamp bytes, one checksum byte and 32 digest bytes. All executable segments, non-timestamp configuration and other bytes match. The preflight and operator reports document the human-approved exception for this exact image and session only. The original planner SHA-256 `bd31b6278868bd68d9ca03378f69f01498bae9b509356afb6c416fc8e52d970e` remains unchanged, with its original two-image allowlist. |
| Authorized write range | Both OTA records are VALID with recomputed CRCs `0x4743989a` and `0x55f63774` for sequences 1 and 2; the highest sequence selects OTA 1. The saved plan, preflight report, recorded human authorization and both esptool write logs agree on `[0x3a0000, 0x3d7000)`, 225,280 bytes / 55 sectors. Both write logs report only that erase range, exact byte count, data hash verified and stayed in ROM. The test and restore payloads match the plan hashes; the 1,728-byte sector tail is preserved. |
| Expected target results | One captured boot contains the correct project, version, compile time and ELF prefix, exactly the three expected allocation/PM errors and both exact PASS messages. `app_main()` entered at 946 ms and returned at 972 ms since boot (26 ms elapsed inside it). The transcript also confirms OPI/DTR, 16 MiB PSRAM at 120 MHz and its successful memory test. No panic, assertion, watchdog or second boot appears in the preserved transcript. |
| Full-flash and protected regions | Both independent original dumps, live pre-write baseline and restored readback compare byte-for-byte over 33,554,432 bytes. Pre-boot and post-test snapshots compare byte-for-byte with each other and contain the exact planned payload. Every byte outside the authorized range matches both original dumps, including bootloader/reserved space, partition sector, NVS, OTA metadata, PHY, OTA 0, OTA 1 tail, both filesystems and drums. |
| Monitor deviation | `test-boot-capture-notes.txt` and the transcript agree that opening the monitor at 115200 with `--no-reset` unexpectedly produced the single POWERON/SPI_FAST_FLASH_BOOT before manual reset or monitor-native log activation. The terminal transcript is normalized for ANSI and wrapping. Its content includes both results and normal app return. The notes record monitor exit and immediate ROM re-entry without another requested application boot. The physical cause of the reset is unestablished. |

Full-flash hashes were recomputed from the actual six 32 MiB files:

| Readbacks | SHA-256 |
| --- | --- |
| `flash-before-a.bin`, `flash-before-b.bin`, `flash-prewrite-baseline.bin`, `flash-restored.bin` | `e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa` |
| `flash-test-written.bin`, `flash-after-test.bin` | `9a28c6911738af655ab27fde9d4086e4ff78c9dca4ee6f130f8f7d4f51c87bf9` |

The product partition-table hash is
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.
The test-write and restoration payloads independently match
`13d48f379935883d7aa245813fbe75995c702c0ab0dfb30ad7c531b9d85f20f9`
and `081b0a19b40ead98c8386926410278ace48bf13fbcc4c2867c69ca4a6a6f8b16`,
respectively. No mismatch was found among 26 explicitly named evidence-file
hashes checked against the hardware and preflight reports. Read-only
verification logs are under ignored `build/m1-012b3c2a/`. All original
raw flash backups, readbacks and evidence remain in their original location.
`git diff --check` passed.

Authorization and normal Tulip operation after restoration are documented
human confirmations in the preserved reports. The original approval message
and a separate normal-product boot transcript are absent from the directory.
The reconciliation verifies the recorded plan, observed write range and
flash restoration and corroborates the recorded test outcome. It relies on
the recorded human confirmations for those two facts and the normalized
terminal capture for the monitored test. The earlier bootloader exception
applies only to the recorded hardware session.

The B3B2 raw evidence reconciliation covers this session. Later standalone
results are recorded in [B3C-2b](M1_012B3C2B_RESULTS.md), with the remaining
qualification and activation gates recorded in the [R11 consolidation](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review).

### Validation scope

The standalone test configures I2S channels but never enables one or starts
AMY. The reported pass covers the targeted SDK allocation and PM lock failure
paths. It does not validate the AMY backend on target, I2S timing, audio task
scheduling or acknowledged audio shutdown.

## Inspected artifacts and compatibility

The repository is at `eda227b4a7a2109cbb75919be946bf952e0dd174` on
`main`, Modula version `0.0.0-dev`, dirty with this test-only milestone,
the recorded pre-existing MicroPython modifications and local VS Code
settings. The target is TULIP4_R11 / ESP32-S3. ESP-IDF remains v5.4.1
(`4c2820d377d1375e787bcef612f0c32c1427d183`).

The [B3B1 results](M1_012B3B1_RESULTS.md) record the compiled standalone
fault test. Both product partition binaries were parsed with the pinned
ESP-IDF `gen_esp32part.py`. They are identical and have SHA-256
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.
The recorded product bootloaders and matching binaries remain in their
existing build directories.

| Product region | Start (hex) | End, exclusive (hex) | Action during test |
| --- | ---: | ---: | --- |
| Bootloader and reserved space | 0x000000 | 0x008000 | Preserve |
| Partition table sector | 0x008000 | 0x009000 | Preserve |
| NVS | 0x009000 | 0x00d000 | Preserve |
| OTA metadata | 0x00d000 | 0x00f000 | Preserve |
| PHY init | 0x00f000 | 0x010000 | Preserve |
| OTA 0 | 0x010000 | 0x3a0000 | Candidate app sector range |
| OTA 1 | 0x3a0000 | 0x730000 | Candidate app sector range |
| System filesystem | 0x730000 | 0xa30000 | Preserve |
| User filesystem (vfs) | 0xa30000 | 0x1c60000 | Preserve |
| Drums | 0x1c60000 | 0x2000000 | Preserve |

Both OTA application slots have size `0x390000` (3,735,552 bytes).
The standalone test partition table declares 24 KiB NVS at 0x9000, PHY
init at 0xf000 and a 1 MiB factory application at 0x10000. Its partition
table would replace the product table and its larger NVS range would
overlap product OTA metadata. Only an application binary from the test
project is eligible for the product device. The standalone bootloader,
partition table and generated full flash argument files must stay local.
Both standalone builds have the same partition table SHA-256
`7f00b6c042a89b15b0cac534f82ed988caf29278ff5700b0c511eb1b5bb7c820`.

### Compatibility-only rebuild

The existing compiled test application is 211,680 bytes, with SHA-256
`dca5de95acf500b5642848fbc0fe8c4f1ca75ab00e6a0f2322aeac344acd516a`.
Its header specifies 2 MiB DIO at 80 MHz and the compiled configuration
uses STR. The R11 product is configured for 32 MiB OPI/DTR and the
120 MHz flash and octal PSRAM profile. The pinned SDK's
`components/esptool_py/Kconfig.projbuild` explicitly warns that automatic
flash mode detection switches a quad-configured image to STR on octal
hardware and is incomplete for a known octal device. Runtime MSPI timing
and PSRAM setup depend on the compiled configuration. Header editing or
reusing the original generic test binary would not establish compatibility
with the existing R11 bootloader.

A compatibility-only rebuild was therefore necessary. The original
compiled test and its source remain intact. The same standalone test
source and verified I2S backports were compiled in a separate
`build/m1-012b3b2/r11-test` directory using the test-only
[R11 profile](../tools/test_idf_i2s_target/sdkconfig.r11-validation).
The test project's R11 option explicitly selects the PSRAM component.
No production firmware source or binary was changed.

The final candidate is
`tulip/esp32s3/build/m1-012b3b2/r11-test/i2s_backport_fault_test.bin`.

| Property | Candidate |
| --- | --- |
| Bytes | 223,552 (`0x36940`) |
| SHA-256 | `286873212d1c735a2991758f2b9009637e493cd20beab95cf4155bda5c8323cb` |
| Project | `i2s_backport_fault_test` |
| Version | `tulip-windows-baseline-50-geda2` |
| Chip | ESP32-S3 (ID 9), chip revisions 0.0–0.99, eFuse block revisions 0.0–1.99 |
| SDK / secure version | v5.4.1 / 0 |
| Image header | 32 MiB, DOUT, 80 MHz (matching both product image headers) |
| Generated runtime configuration | OPI/DTR and 120 MHz flash; octal 120 MHz PSRAM with instruction/rodata fetch; 240 MHz CPU |
| MMU page size | 64 KiB |
| Checksum / validation hash | Both valid according to pinned esptool 4.14.0 |
| I2S profile | 44.1 kHz, 256 frames, six DMA descriptors, 32-bit stereo Philips slots, BCLK 8, LRCLK 2, DOUT 5 |

All compared product flash, PSRAM, cache, CPU frequency, main stack, console
baud, PM, and RTOS tick definitions match, apart from the product's
Wi-Fi/LwIP PSRAM allocation setting, which the standalone test has no
network components to use. Both driver allocation call sites and the PM
lock call reach their intended fault wrappers in the new ELF. The
test configures channels, but never enables a channel or starts AMY.
Its own bootloader and factory partition image stay on the host.

Both OTA offsets are 64 KiB aligned. The compiled flash-mapped segment
offsets were checked at each candidate address, and the test image fits
either OTA slot. The actual device's flash and security settings, partition
table, bootloader and OTA selection still require preflight verification.

For reference, the compatibility-only build command was run from the
repository root using the workspace activation script. Rebuilding the
verified candidate for the hardware session is unnecessary.

```powershell
. .vscode/Enter-TulipIdf.ps1
$testRoot = (Resolve-Path ../../tools/test_idf_i2s_target).Path.Replace('\','/')
$defaults = "$testRoot/sdkconfig.defaults;$testRoot/sdkconfig.r11-validation"
& $tulipPython (Join-Path $env:IDF_PATH 'tools/idf.py') -C $testRoot `
    -B "$PWD/build/m1-012b3b2/r11-test" -D "SDKCONFIG_DEFAULTS=$defaults" `
    -D I2S_FAULT_TEST_R11=ON build
```

## Execution strategy

Use the product's existing bootloader and active, stable OTA slot.
Replace only the first erase-sector-aligned range of that selected app
slot and restore it byte-for-byte after the test. This needs no boot
selection write. The active slot is determined from verified raw OTA
metadata, never assumed to be OTA 0.

With the candidate above, the write footprint is `0x37000` bytes
(225,280 bytes). Its end address would be 0x47000 in OTA 0 or 0x3d7000
in OTA 1. Both ranges lie wholly within their app partitions. The
[offline preparation tool](../tools/prepare_i2s_fault_validation.py)
preserves the existing bytes at the end of the last erase sector and
constructs a matching restore image of the same length. It verifies the
full candidate image SHA-256, image checksum and validation hash,
ESP32-S3 image header and mapped-segment alignment.

The product bootloader enables application rollback. Its v5.4.1
`bootloader_utility.c` updates OTA metadata on NEW/PENDING_VERIFY and
when the metadata is uninitialized and it selects an OTA image. To keep
boot metadata stable, the procedure rejects either NEW/PENDING_VERIFY
record, malformed CRC/sequence, unrecognized state, and the absence of a
stable valid OTA record. The selection uses the highest CRC-valid
bootable sequence, modulo two, matching the pinned bootloader. The
selected image must also be intact. Bootloader fallback remains a reason
to stop immediately, since another production application could write
storage if it starts.

## Hardware procedure — approval required

The command blocks below are **for later execution only**. The first
approval covers reset into ROM download mode, device identification and
read-only backups. Present the resulting device identity, backup hashes
and calculated application range for approval before the single test
write and its restoration. The physical board, COM port and current
firmware state were not observed in this milestone.

### 1. Read-only preflight and backups

Confirm the specific R11 device, stable power and access to ROM download
mode before any reset. Save any outstanding work on the device. Use the
actual validated COM port in the following commands, from the repository
root. Keep the entire backup folder local and private because it contains
device storage.

```powershell
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path .).Path
$Py = Join-Path $Root '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
$Port = 'COM_REPLACE_AFTER_IDENTIFICATION'
if ($Port -notmatch '^COM[1-9][0-9]*$') { throw 'Select the approved device port' }
$Backup = Join-Path $Root ("tulip/esp32s3/build/m1-012b3b2/device-" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $Backup | Out-Null
$Link = @('--chip','esp32s3','--port',$Port,'--baud','460800','--before','default_reset','--after','no_reset')
$Image = Join-Path $Root 'tulip/esp32s3/build/m1-012b3b2/r11-test/i2s_backport_fault_test.bin'
$Expected = '286873212d1c735a2991758f2b9009637e493cd20beab95cf4155bda5c8323cb'
$Planner = Join-Path $Root 'tools/prepare_i2s_fault_validation.py'
function Invoke-ESPT([string[]]$Command) {
    & $Py -m esptool @Link @Command
    if ($LASTEXITCODE -ne 0) { throw 'esptool failed; stop for review' }
}
Invoke-ESPT @('--no-stub','get_security_info') | Tee-Object "$Backup/security.txt"
Invoke-ESPT @('read_mac') | Tee-Object "$Backup/mac.txt"
Invoke-ESPT @('flash_id') | Tee-Object "$Backup/flash-id.txt"
& $Py -m espefuse --chip esp32s3 --port $Port --before default_reset summary `
    --format json --file "$Backup/efuse.json" `
    SECURE_BOOT_EN SPI_BOOT_CRYPT_CNT SECURE_VERSION ENABLE_SECURITY_DOWNLOAD DIS_DOWNLOAD_MODE FLASH_TYPE `
    WAFER_VERSION_MAJOR WAFER_VERSION_MINOR_LO WAFER_VERSION_MINOR_HI BLK_VERSION_MAJOR BLK_VERSION_MINOR
if ($LASTEXITCODE -ne 0) { throw 'eFuse read failed; stop' }
```

Inspect the output before continuing. Require the approved device MAC,
ESP32-S3 with compatible chip/eFuse block revisions, 32 MiB physical
flash, octal flash type (`FLASH_TYPE=1`), secure boot disabled, flash
encryption disabled with `SPI_BOOT_CRYPT_CNT=0`, secure version zero,
secure download disabled and ordinary ROM download permitted. If any
result differs or is unclear, stop. The wafer minor revision is the
combined low three bits and high bit, and the block major/minor fields
give the eFuse block revision. These commands read security state
only. No eFuse programming is part of this procedure.

The following commands reset into the ROM loader and stream flash to the
host. They must produce two independent, complete 32 MiB dumps. Use a
stable connection and adequate local disk space for the dumps, later
readbacks and test logs.

```powershell
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-before-a.bin")
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-before-b.bin")
Get-FileHash "$Backup/flash-before-a.bin","$Backup/flash-before-b.bin","$Image"
& $Py $Planner prepare $Backup $Image $Expected
if ($LASTEXITCODE -ne 0) { throw 'Backup/slot verification failed; stop' }
$Plan = Get-Content "$Backup/plan.json" -Raw | ConvertFrom-Json
$Plan
& $Py -m esptool --chip esp32s3 image_info --version 2 "$Backup/slot-before.bin"
if ($LASTEXITCODE -ne 0) { throw 'Selected product image inspection failed; stop' }
```

The offline tool accepts only matching full backups, the exact reviewed
product partition table, one of the known product bootloader binaries at
0x0, stable OTA metadata and valid compatible application images. It
checks the selected app's stored checksum and validation hash before
creating `slot-before.bin`, `restore.bin`, `test-write.bin`,
`otadata-before.bin`, `partition-before.bin` and `plan.json`. If the
device is running a different bootloader, do not substitute a newer
bootloader or assume compatibility. Identify and review the actual
installed bootloader separately. Inspect `image_info` for the selected
product image, compatible revisions, a valid checksum and validation hash,
and the expected product identity from the device's recorded firmware or
known artifact. The local product images have empty project/version
fields, so those strings alone cannot identify the installed application.
The selector and available boot evidence must agree; a known fallback
boot requires review.

Keep both original backups and the plan. The test-write payload is the
exact compiled test binary followed by the original residual bytes of its
last erase sector. The restore payload is the identical sector range
read from the original backup.

**Stop here for write approval.** Provide the MAC, security state, flash
size/type, bootloader match, partition-table identity, both complete backup
hashes, selected slot, exact range, app identity and `plan.json`. A missing
or failed preflight result is a stop condition.

### 2. Approved app-sector write and pre-boot check

After the human approves the computed range and restoration, keep the
same device and backup directory. Recheck its MAC and the hashes from
the saved plan immediately before writing. Only the generated
sector-aligned app payload may be written, with flash settings kept
and automatic reset disabled.

```powershell
Invoke-ESPT @('read_mac') | Tee-Object "$Backup/mac-before-write.txt"
# Confirm MAC equals the approved identity before continuing.
& $Py $Planner outside $Backup "$Backup/flash-before-a.bin"
if ($LASTEXITCODE -ne 0) { throw 'Saved flash plan verification failed' }
$Plan = Get-Content "$Backup/plan.json" -Raw | ConvertFrom-Json
if ($Plan.test_sha256 -ne $Expected) { throw 'Candidate image identity changed' }
if ((Get-FileHash "$Backup/test-write.bin").Hash -ne $Plan.write_sha256) { throw 'Test payload changed' }
if ((Get-FileHash "$Backup/restore.bin").Hash -ne $Plan.restore_sha256) { throw 'Restore payload changed' }
Invoke-ESPT @('write_flash','--flash_mode','keep','--flash_freq','keep','--flash_size','keep',$Plan.offset_hex,"$Backup/test-write.bin")
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-test-written.bin")
& $Py $Planner written $Backup "$Backup/flash-test-written.bin"
if ($LASTEXITCODE -ne 0) { throw 'Pre-boot full-flash verification failed; recover as below' }
```

The verification requires the exact test payload in the selected range
and byte identity with the original backup everywhere else. This includes
the other app slot, bootloader, partition table, NVS, OTA data, PHY,
system/user filesystems and drums. Do not issue the generated standalone
flash command, flash-app command, erase command, or a force/encryption
override. The pinned esptool v4.14.0 only modifies flash header parameters
for writes at the bootloader offset, and all three flags are explicitly
kept here.

### 3. One monitored boot

After the pre-boot verification passes, open the pinned IDF serial monitor
at 115200 with automatic reset disabled. Use the confirmed serial
interface, ideally UART0 with a bridge that stays connected during reset.
The R11 test uses UART0 and secondary USB Serial/JTAG like the product.
If the selected interface cannot reliably capture boot output, stop and
resolve the serial connection before attempting a boot.

```powershell
$Elf = Join-Path (Split-Path $Image) 'i2s_backport_fault_test.elf'
Push-Location $Backup
try {
    & $Py -m esp_idf_monitor --target esp32s3 --port $Port --baud 115200 --no-reset --disable-address-decoding $Elf
} finally { Pop-Location }
```

In the monitor, enable logging with Ctrl+T followed by Ctrl+L, then
manually press the device's reset/EN button once without holding BOOT.
Do not send application commands. Exit with Ctrl+] after capturing the
result. Preserve the monitor log in the backup directory.

Pass requires the test project banner (`i2s_backport_fault_test`) and
both exact messages in the same boot, within 30 seconds of reset:

```text
Target DMA descriptor and buffer array fault cases passed
Target PM lock fault, mutex release and new-channel retry passed
```

The intentional fault points can produce these expected driver errors:

```text
create I2S DMA descriptor array failed
create I2S DMA buffer array failed
I2S pm lock create failed
```

The success messages require OOM propagation, cleared DMA pointer tables
and size, successful repeated cleanup and channel initialization,
bounded mutex acquisition after PM failure, and successful channel
deletion/reacquisition. Any assert, panic, watchdog, unexpected reset,
wrong application banner, missing final message, unexpected driver
failure or unreliable serial capture is a failure or inconclusive
result. Stop the monitor and immediately return to ROM download mode.
Do not repeatedly reset or change OTA selection. A fallback to a product
app could allow normal filesystem writes, so a wrong app banner also
requires the full-flash check below.

### 4. Restore and verify before normal boot

Whether the test passes or fails, return to ROM download mode and confirm
the same MAC. A full post-test readback must show every byte outside the
approved application-sector range remains identical to the original.
Use the stricter `written` check to establish the full test payload
also remained intact. If a write failed partway and the test was not
booted, use the same `outside` check on the readback before rollback.

```powershell
Invoke-ESPT @('read_mac') | Tee-Object "$Backup/mac-before-restore.txt"
# Confirm MAC equals the approved device.
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-after-test.bin")
& $Py $Planner outside $Backup "$Backup/flash-after-test.bin"
if ($LASTEXITCODE -ne 0) { throw 'Unexpected change outside app sectors; stop for review' }
& $Py $Planner written $Backup "$Backup/flash-after-test.bin"
# Record any written-check failure. If outside passed, the previously
# approved restore of the original app sectors is still appropriate.
if ((Get-FileHash "$Backup/restore.bin").Hash -ne $Plan.restore_sha256) { throw 'Restore payload changed' }
Invoke-ESPT @('write_flash','--flash_mode','keep','--flash_freq','keep','--flash_size','keep',$Plan.offset_hex,"$Backup/restore.bin")
Invoke-ESPT @('read_flash','--flash_size','32MB','0x0','0x2000000',"$Backup/flash-restored.bin")
& $Py $Planner restored $Backup "$Backup/flash-restored.bin"
if ($LASTEXITCODE -ne 0) { throw 'Flash does not exactly match original; stop without booting' }
```

Only after the complete 32 MiB restored flash matches the pre-test dump
byte-for-byte may the normal firmware be booted once via manual reset.
Confirm the normal product application starts. The bitwise comparison
is deliberately performed before that normal boot, since ordinary
application operation may update its persistent data.

If communication or power is lost during an app write, retain both
original dumps and re-identify the same physical device in ROM download
mode. Read and verify the outside range before restoring. A difference
outside the approved footprint, including OTA metadata or filesystems,
requires review without normal boot or an automatic full-flash restore.
The complete backup is available for a separately reviewed recovery.

## Offline validation and status

- The original test image's SHA-256 is unchanged. The R11-compatible
  test image compiled and linked successfully, and its image checksum and
  validation hash passed esptool inspection.
- Both expected allocator wrapper calls and the PM wrapper call are
  present in the R11 test disassembly. The prepared I2S component paths
  were confirmed in its compiler inputs.
- Synthetic full-flash backups using the local verified product bootloader,
  partition table and application exercised both OTA slots, sector-tail
  preservation, the expected written state, exact restoration and the
  outside-range refusal. The planner also rejected a mismatched hexadecimal
  range in a saved plan, blank OTA metadata, a
  pending OTA record, mismatched partition table/bootloader and unequal
  backups. These tests operated solely on host files.

Evidence is under `tulip/esp32s3/build/m1-012b3b2/`, including the
compatibility-only build log, candidate image, and
`offline-plan-tests.log`. The pinned SDK installation remains clean.
At preparation time, the next step was human approval for the read-only
device preflight. The later outcome is recorded in the
[hardware validation result](#hardware-validation-result--2026-12-21).

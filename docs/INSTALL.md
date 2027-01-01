# Modula for musicians | installation and recovery

**Private 1.0.0 candidate. Distribution is on hold.** See the [approved scope](../ROADMAP.md#private-100-contract). These steps describe
the intended packages. Check the published SHA-256 for your exact ZIP before
use (`Get-FileHash .\file.zip -Algorithm SHA256` in PowerShell). Extract into
a new folder. Compare the file sizes and hashes against manifest.json.
Stop on any mismatch. Keep the previous version with its own data.

## Windows x86-64

1. The music session used Windows 11 Home build 26300, Discrete 4 USB
   Playback 1/2 (Antelope 5.0.1.18567) and one Arturia KeyStep 32. Close
   other applications that may take the output. Use a writable local folder.
2. For an upgrade, finish Save, close Modula and copy the **entire data
   folder beside tulip.exe** to a separate location. Compare file counts,
   relative paths and SHA-256 hashes with the original. Keep that copy
   untouched. Copy a second working copy into the new folder before launch.
   For first use start with no data folder.
3. Keep SDL2.dll beside tulip.exe. Check `.\tulip.exe --build-info`, then
   `.\tulip.exe -l`. Use `.\tulip.exe -d N` with the listed playback number
   or launch tulip.exe for default playback. Select MIDI input and channel
   in the MIDI menu. Start at low volume. Play and release a note, check
   the pedal, then try PANIC. Factory slots are 001-064. Use an empty
   user slot 065-128 to save, wait for confirmation and check recall.
4. If output disappears, release the keys. If the app remains responsive
   use PANIC and close normally. A stalled renderer or excessive backlog
   can close the session with an error. A driver sending audio elsewhere
   may escape detection. Check routing, free the output, then restart.
   There is no automatic reopen. Unsaved changes can be lost.
5. To roll back, close the new version, keep its data separately and use
   the previous folder with its verified matching backup. Never merge
   records by overwriting the only copy.

## TULIP4_R11 Writes

**Do not install the preview BIN.** It contains only an application.
It cannot initialize a blank board or safely convert an arbitrary Tulip.
An interrupted write can erase files or leave the board unable to boot.
No general installer is approved. The trial covered one ESP32-S3 rev 0.2
R11 with 32 MiB flash, 16 MiB PSRAM and GT911 rank 1 at 1024 x 600.
Do not substitute another revision, partition layout or touch configuration.

1. Before any change, export readable presets, preferences and user files.
   Check that exports open. Wait for writes to finish. In Modula hold STOP
   until sound stops and menus become inactive. Keep power stable.
2. With a qualified operator, confirm the board identity, unencrypted
   flash, secure boot off, boot chain, partition map and active OTA slot.
   Confirm independent ROM access via the PC serial connection. Hold BOOT,
   pulse EN/RESET, then release BOOT. Keep all other serial clients closed.
   Obtain two independent full 32 MiB reads of **this board**. Compare
   lengths (33,554,432 bytes) and SHA-256, preserve copies off the device
   and verify readable files and a bootable return image. Archive this
   controller's original GT911 ID and configuration separately, twice,
   with checksum and resolution. Without those safeguards, stop.
3. Only use a future approved kit for the exact starting state. A blank
   install needs matched loader, table, OTA metadata, app and initialized
   volumes. This destroys data. An upgrade must preserve the running
   fallback and shared data, verify the exact target and read back every
   written sector including padding before boot. Never infer the active
   slot from a filename. Avoid generic IDF flash commands.
4. On first verified boot check version, touch centre and edges, MIDI TRS
   or USB-KEY (one input), channel, sound, release and saved user contents.
   Check Hold STOP and restart. A remembered USB source waits grey until
   connected. A manual TRS or Unassigned choice overrides it.
5. After interruption or failed boot, stop repeated attempts. Re-enter ROM
   as above. Have the operator verify identity and reconcile changed data
   before restoring the same board's known-good backup and checking the
   entire flash hash before boot. To return to Tulip, restore the original
   GT911 block separately using a compatible controller tool while that
   tool can still run. Verify two matching reads and check again after
   cold power. Restoring ESP flash alone leaves GT911 unchanged. Check
   Tulip files, touch, sound and a cold restart. Neither fault recovery
   path has been physically qualified for general use.

### Check a portable kit without a board

Private trial for TULIP4_R11 only. Leave the instrument disconnected.
Use a trusted copy of the checker. Before extracting a future ZIP, compare
its SHA-256 with the value from a separate trusted source, including the
script in this check. Stop if it differs. In the extracted folder next to
`modula_install.py` and the `kit` directory, run in PowerShell with Python
(tested on Windows with Python 3.11.9, standard library only)

```powershell
python -I -B modula_install.py verify
```

With no arguments the script also verifies. If you have an independently
published manifest digest, add `--manifest-sha256` followed by those 64 hex
digits. Without it, "origin unchecked" means the files agree internally.
Even a matching manifest cannot authenticate the script itself.

**Clean installation preview only.** These commands show what a clean
installation would discard. They use simulated memory and cannot install
anything. The second example assumes the identical firmware and a changed
user volume. Neither example identifies your hardware.

```powershell
python -I -B modula_install.py install --preview blank --erase-user-data
python -I -B modula_install.py install --preview compatible --erase-user-data
```

**Update and recovery previews.** With a second verified kit, use
`update --preview ota0 --previous-kit PATH` to simulate staging a different
version in OTA1. Substitute `ota1` for the reverse direction. For simulated
application repair use `recover --preview ota0 --previous-kit PATH --repair-app`.
PATH is the older kit directory containing its manifest. Both examples
assume compatible data and a verified backup. Neither changes boot selection.
Add `--select-trial` to the OTA0 update example to rehearse the first trial
including readback and the second selection sector in RAM.

### Read-only inspection on Windows

Only use this
procedure on the confirmed R11 profile above, with permission to stop
playing. Finish Save, complete Hold STOP, close serial monitors and enter
ROM manually as described above. Use the exact local port shown by Windows.
ROM operations need esptool 4.14.0 and its pyserial dependency.

```powershell
python -I -B modula_install.py inspect --port PORT --model TULIP4_R11 --rank1 --rom-ready
```

Replace PORT before running. This checks ROM identity and security without
automatic reset. Confirm the board and touch configuration independently.
Only with permission to load temporary code into RAM, add `--ram-reader`
for flash identification, boot chain, OTA records and slot comparisons.
Add `--dry-run` as well to preview update, recovery and clean installation
in that session on the matching reference configuration. Use one of
`install`, `update` or `recover` instead of `inspect` with both flags to
preview only that operation. An unknown state stops the plan. The printed
ranges are hypothetical. The script closes the port without restarting.
For a known good system, resume manually with EN and BOOT released.

Never substitute clean installation for update. Back up sounds and settings
before any future change. Use [recovery guidance](R11_RECOVERY_001.md#execution-and-recovery)
if startup fails. Never restore another unit's dump. The following private
procedure remains restricted to the original lab unit.

### Private programming interface

One [supervised OTA1 update](R11_RECOVERY_001.md#supervised-ota1-result)
passed on the lab R11. General use remains unqualified. Keep the board
disconnected during offline review.
For any future supervised session, independently verify both kits, board MAC,
running slot, current backups and shared formats before granting any consent.
See the [first trial limits](R11_RECOVERY_001.md#first-ota-trial).

* A physical comparison uses the inspection port, model, rank, ROM and RAM
  flags above with `--dry-run`. Use `update --previous-kit PATH --running 0
  --backup-verified --storage-compatible` with the candidate kit. Add
  `--select-trial` only for a separately approved selection. Without this
  flag, update stops after staging.
* Programming replaces `--dry-run` with `--execute --device-id HEX12
  --manifest-sha256 DIGEST`. Update and recovery also require
  `--previous-sha256 OLD_DIGEST`. Use independently trusted SHA-256 values.
  Trial programming accepts only the reviewed pair. The script does not reset.
* `recover` requires the same source and compatibility evidence plus
  `--repair-app`. Live repair only completes recognized inactive sectors.
  `install` requires `--erase-user-data` instead of migration arguments.
  It can destroy all sounds and settings. Never use it to retry an update.

### Private clean installation on the development unit (#13)

This supervised trial requires the known R11, rank 1 touch, the local
recovery archives and the workspace IDF Python. It cannot convert an
arbitrary Tulip. Only the owner of this development board waived retention
of current data for this trial. The safeguards above still apply to users.

1. From the repository root prepare the [pinned private kit](R11_RECOVERY_001.md#current-writes-kit)
   or extract it to the indicated folder. Run the offline check.
2. With stable power, finish pending saves and complete Hold STOP on RC2.
   Connect the known CH340K bridge alone, close monitors and keep BOOT
   released. The command enters ROM automatically on this unit.
3. For a deliberately destructive clean install only, use the matching
   starting state below. The explicit erase option discards all user data.

```powershell
$py = '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
& $py -B tools/r11_install.py
if ($LASTEXITCODE) { throw 'Kit refused' }
& $py -B tools/r11_install.py --clean rc2 --port COM7 --erase-user-data
if ($LASTEXITCODE) { throw 'Stop and inspect before any retry' }
```

Use `--clean blank` instead of `--clean rc2` only for an already erased
unit. The tool verifies blank media. It never erases an unknown layout
to make it pass. Wait for verified readback and first boot. Check WRITES,
7d826f2139ce, touch, MIDI and sound. Save a test sound and check recall
after a clean stop and restart.

**Updating an existing installation.** Never run either clean command.
Retain compatible exports and independent recovery copies. The intended
update writes only a verified inactive slot, preserves fallback and shared
data, and confirms the trial only after health and storage checks. No
end-user update command is qualified. Preserve data before any rollback.

**If interrupted or unable to boot**, keep power stable and use BOOT and
EN as above. Do not retry a partial layout as blank. A qualified operator
must reconcile the ranges and preserve recoverable data before restoring
a verified same-unit image or separately preparing verified blank media
for a fresh install. See [recovery](R11_RECOVERY_001.md) for the separate
Tulip and touch procedures. Neither clean command modifies GT911.

## R11 development maintenance (#55)

Offline candidate for the known development board only. No flash is
authorised by this guide. Keep the accepted 1.0.0 ZIP, known-good image,
board recovery material and [115200 baud USB procedure](R11_RECOVERY_001.md)
available. The stock private 1.0.0 does not listen for network updates.

Build from a clean checkout using the pinned Windows environment.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes -Maintenance
python -B tools/test_r11_maintenance.py
Get-FileHash tulip/esp32s3/build/wifi-writes/modula.bin -Algorithm SHA256
```

1. The initial supervised USB installation must target inactive OTA1 after
   verifying that OTA0 still contains VALID 1.0.0. Keep the loader, partition
   table and volumes unchanged. Do not use a full IDF flash command. Boot
   normally once, check the revision and verify automatic confirmation before
   using maintenance. Pending trials always take the music path.
2. After Hold STOP, press and release RESET with BOOT released. Immediately
   press BOOT for about two seconds, then release. GPIO0 is sampled for
   200 ms after a 650 ms delay at application startup. Holding BOOT during
   reset enters ROM instead. A normal start never starts the AP.
3. Use only in a trusted local session. Join MODULA-MAINT on Windows using
   the temporary WPA2 key on the screen. Disable automatic connection and
   forget the network afterwards. One station, one POST, three minutes.
   Never log the key. Use the displayed address if different.
4. **A second physical write needs separate approval.** The first Wi-Fi
   transfer from OTA1 would replace 1.0.0 in OTA0. Retain the archived
   original and a verified fallback. Check the intended BIN hash and revision.
   The example sends the locally built maintenance image. Use a distinct
   reviewed revision for an observable change of version.

```powershell
curl.exe --noproxy "*" --fail --max-time 150 -H "Expect:" -H "Content-Type: application/octet-stream" --data-binary "@tulip/esp32s3/build/wifi-writes/modula.bin" http://192.168.4.1/update
```

HTTP 202 confirms RAM receipt only. Keep power connected through the blank
screen and restart. Verify the displayed Git revision, MIDI, sound, stop and
VALID state. On uncertainty inspect by USB before attempting another write.

The AP runs before mounting volumes, NOJU and audio. Only compatible R11
Writes maintenance builds carry the required descriptor. The complete upload
must fit one slot and contiguous PSRAM. The embedded SHA-256 checks integrity
without authenticating the author. Anyone with AP access can submit firmware.
Use only trusted local builds. The server and Wi-Fi stop before flash access.
IDF verifies the inactive image and its digest before selection. The existing
Writes startup owner confirms it. Rejection or expiry restarts without
selection. Physical transfer, timing and memory margins remain unmeasured.

## Saved sounds on both systems

MIDI programs 0-127 select positions 001-128. Startup remembers the last
successfully recorded selection independently of MIDI preferences. Recall
the saved slot to check its actual values. EMPTY or INVALID plays Init.
Older v1/v2 records load with Noise off. Saving writes v3. Older versions
cannot read those saves. Restore compatible pre-upgrade data with the old
software. Rolling back firmware alone does not roll back shared files.

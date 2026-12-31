# Modula for musicians | installation and recovery

**Private preview, 0.0.0-dev. Distribution is on hold.** These steps describe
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

## Saved sounds on both systems

MIDI programs 0-127 select positions 001-128. Startup remembers the last
successfully recorded selection independently of MIDI preferences. Recall
the saved slot to check its actual values. EMPTY or INVALID plays Init.
Older v1/v2 records load with Noise off. Saving writes v3. Older versions
cannot read those saves. Restore compatible pre-upgrade data with the old
software. Rolling back firmware alone does not roll back shared files.

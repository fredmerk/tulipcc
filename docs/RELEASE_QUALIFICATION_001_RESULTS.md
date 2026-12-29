# RELEASE-QUALIFICATION-001 — internal RC1

[Scope and hardware boundaries](https://github.com/fredmerk/tulipcc/issues/32) · [Release contract](../ROADMAP.md#release-contract-and-remaining-work) · [RC1 evidence](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8193584358)

**Internal review only. Physical qualification remains open.** Started on clean main `14cbe6c8ea505cb1a5e52be50ce6edf3d0f0913d`. Only README, banner and inventory changed since the clean Windows x86-64 Release and TULIP4_R11 Writes lot `9478f97b8a3632885b99b3f47982f9d0e4693b79`, embedded `0.0.0-dev`, AMY `a3bd14b6`. Local harness changes during the checks, no production changes. Reused Full `38ab8c58-2e0e-42e0-8636-1a10363988a7` (24 passed, zero failures or skips, 528.736 s). No firmware or desktop product rebuild.

## R11

Verified 27 lot checksums including manifest, ZIP and Writes. The ESP-IDF 5.4.1 image is 1,308,128 bytes, SHA-256 `2c52f0eafd5ec089a11fe11a0159b4b67b71c5d0f5fe483681de0a90679a61cb`. Checked descriptor against ELF, build profile, embedded revision, image digest and partition table. Static DRAM is 48,404 bytes. The reviewed OTA1 range is [0x3a0000, 0x730000), payload end 0x4df5e0 and sector end 0x4e0000 exclusive. The archived records have valid CRCs, sequences 1 and 2 and VALID states.

**Physical preflight suspended before opening the UART.** The expected bridge was present. No current confirmation of completed writes and clean shutdown was available. Opening the port can itself restart the target. No ROM entry, live identification, recent snapshot, OTA selection check, flash, activation or GT911 change. The current screen and application are unknown. The [previous Writes session](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191375006) and favorable endurance observations belong to `dea6d9c2` only. No measured duration. Live stack, internal heap, PSRAM, CPU, render intervals, MIDI queues, save and reboot counters are unavailable.

Resume with a clean stop or confirmed idle ROM. Check same board and security profile, ROM access, both OTA records, geometry, fallback and previous Writes or exact RC1. Preserve current data with verified private copies. Reuse an identical image or write only the authorized OTA1 sectors. Verify full readback, FF padding and protected regions before starting. Startup logging through platform readiness is partial. Check READY/Disk and the WRITES build card showing `9478f97b8a36`.

### Voluntary stop capture

After the first RC1 trial, use corrected Volatile only with the operator present. Keep the verified UART session open through the single controlled startup, 115200 8N1, no transmit or further DTR/RTS changes. Capture unedited bytes privately from startup until at least five seconds after the platform result. Keep USB-KEY empty. Play and sustain TRS notes, hold STOP intentionally, then check silence, inert parameters and menus. Record the live stack and heap minima with any faults. End the capture before any intentional reset. If shutdown is uncertain, stop there.

Run `python -B tools/test_noju_controls.py --stop-log $capture` offline. It requires ordered, clean owner, TRS, MIDI, release and platform reports in a single trace. The parser passed on both host profiles and rejected six variants each (UART deletion failure, missing start, reversed order, duplicate, reboot and nonzero first fault). Host zero resource fields are stubs. A log alone cannot establish a deliberate gesture or audible silence.

## Host evidence

- Windows Debug and Release and the linked R11 Volatile and Writes simulations passed. The new checks send every Program Change 0–127 individually, then verify the cursor, sound and visible title 001–128, including 064/065. Windows covers empty, invalid and occupied slots with duplicate names. Both R11 simulations also walk 128 steps each way through LVGL. Existing checks cover press admission during loading, outside dismissal, PANIC, six voices, sustain, all 24 edits, Save, Reset, faults, disconnect and restart.
- After saves to other slots and a module restart, a previously stored Windows fixture at 068 retained its name and all 24 parameters. The Writes fixture recovers the committed level after restart and Reset following a failed write. Physical Save was excluded because no vacant slot was verified and reserved. No user records were used for these tests.
- Two initial test assumptions failed. The Windows fixture already included invalid 066/067 and occupied 068. The first TRS sweep also shifted the starting preset of the dense test. Quiet blocks occurred on Pluck, Wood Pluck and Bell Dust, all zero-sustain patches, with the key still held. The sweep now ends on its starting program. The original per-block PCM assertion remains active. These checks establish behavior for the tested sequence only.
- All 24 simulated Hold STOP scenarios passed, including injected failures. [#29](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8192273556) still needs one voluntary stop on corrected Volatile, TRS playing and USB-KEY empty. Capture before the gesture through durable silence and inert controls and menus. Require `audio=1 usb=1 first_fault=0 trs=1` and `Play platform shutdown result=0` in that same run. Restore verified RC1 Writes after the temporary trial if safe. No temporary profile was activated.

| Linked host workload | Blocks | Peak render / 5,805 µs | Max start gap | MIDI loss | CPU, one core | Peak private KiB |
| --- | ---: | ---: | ---: | --- | ---: | ---: |
| Windows Debug | 1,063 | 618.3 µs | 6.724 ms | 0 of 336 RX and 16 TX | 3.80% | 6,080 |
| Windows Release | 1,061 | 301.0 µs | 6.474 ms | 0 of 336 RX and 16 TX | 0.76% | 6,084 |
| R11 Volatile simulation | 512 | 282.7 µs | unpaced | 0 of 3,072 RX | unmeasured | unmeasured |
| R11 Writes simulation | 512 | 328.9 µs | unpaced | 0 of 3,072 RX | unmeasured | unmeasured |

No render overrun in these runs. During stalled storage, PANIC produced a silent first 256-frame block in 39.2 µs on Release. Two paced asynchronous runs peaked at 225.7 and 235.0 µs, queue 18. Combined workload handles returned to 129. The earlier RC1 saturation run peaked at 32 RX and 224 TX with 5 TX rejections in 2,240 attempts. No claim of lossless saturation, acoustic latency or sustained play.

ZIP CRCs, executable and SDL2 hashes passed. Both files match the local Release outputs. Reused ZIP startup with default playback only, synthetic MIDI, alternate output, close during a note and explicit working duplex. Default capture was unavailable on that PC. Real playback quality, representative physical audio endpoints and two physical MIDI inputs including held notes, pedal, loss, reconnect and preference restoration still need acceptance.

## Recovery rehearsal

[Existing packages](R11_NATIVE_002_RESULTS.md) contain the reviewed audio-off `eaf752ab` image. Both canonical packages, deterministic empty volumes and 51 negative cases passed using disposable copies. Two matching 32 MiB Tulip originals, original GT911 and 1024 × 600 rank 1 archives verified. The native host mounted both captured volumes in memory with zero write or erase attempts and no pending preset replacement. Expected corrupt-directory diagnostics came from negative fixtures.

In RAM, simulated interruptions at erase, byte 1, sector 1, halfway and one byte short in each slot all failed the package digest check. Complete transfers passed. Undo restored the entire starting buffer. Nine host startup cases and eight platform/OTA cases passed, including corrupt user volume, failed UI, service failure, slot mismatch and aborted trial. The simulation does not execute the hardware bootloader. Seven incompatible snapshots were rejected. An OTA1-only Tulip rehearsal preserved synthetic newer NVS, system, user and drum bytes. Current capture comparison was skipped.

Before any physical return, obtain a separate decision under [#13](https://github.com/fredmerk/tulipcc/issues/13). Renew same-device backups and separate user exports, verify newer file and NVS compatibility, review the original GT911 profile separately, and verify ROM recovery, cold boot and data reconciliation with the operator. The tool emits no restore image. A lab application write cannot qualify standalone installation. B3C instrumented measurements → B4 → B5, both physical targets, timed endurance, provenance and release sign-off remain open.

## Reproduce from the repository root on Windows

Use the approved local lot, existing [Windows objects](WINDOWS.md#validation-profiles), audited package folders and workspace IDF Python. Supply private paths through local variables. Never commit captures.

```powershell
python -B tools/test_noju_controls.py debug
python -B tools/test_noju_controls.py release
$py = '.idf/tools/python_env/idf5.4_py3.11_env/Scripts/python.exe'
$lot = '.idf/artifacts/Modula-1.0.0-rc.1-interne-9478f97b8a36'
$bin = (Get-Item "$lot/*Writes*.bin").FullName
& $py -B tools/r11_packages.py verify
& $py -B tools/test_r11_recovery.py --original $originalA $originalB --gt $gtOriginal $gtRank1 --writes $bin
python -B tools/audit/check_licenses.py
git diff --check
```

Append `--recent $recentA $recentB` only for two separately verified current copies. File equality cannot prove board identity, acquisition date or independence of media. The tool checks the known Writes transition, protected ranges and volume mounts. It cannot establish that Tulip understands newer data.

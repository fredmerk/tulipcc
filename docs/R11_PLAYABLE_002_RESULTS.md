# R11-PLAYABLE-002 • Offline NOJU candidate

**Human review pending on [#29](https://github.com/fredmerk/tulipcc/issues/29).** Start any separately approved evaluation with **Volatile**. Writes is for a supervised disposable-data check only. No hardware was accessed, flashed, rebooted or activated. No integration, packaging, distribution, boot confirmation or physical qualification.

## Reproduce

Modula 0.0.0-dev, TULIP4_R11 (ESP32-S3, IDF 5.4.1) and native Windows x86-64. Source [bb080bd8](https://github.com/fredmerk/tulipcc/commit/bb080bd840bb1ba51ba89999cf8ab758c53758c5) on `task/29-r11-playable-002` from synchronized main and origin/main `a76228bf`. Git reported dirty because of a pre-existing untracked `.vscode/settings.json`, left untouched. All tracked code was committed. The reporting commit changes only documentation. Existing pinned dependencies and [Windows prerequisites](WINDOWS.md) apply.

From the repository root in Windows PowerShell, each command builds or tests offline with respect to the R11.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native -Playable Volatile
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native -Playable Writes
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Full
```

The Playable switch selects normal audio and Direct PSRAM. It excludes the validation workload, lab commands and qualification hooks. Omitting it explicitly passes OFF. The wrapper rejects flashing. Existing default and Direct LOCAL qualification build directories and packaging inputs stay separate. No standalone plain validation image was exercised in this run.

## Three milestones

**A • Instrument.** [Main](../tulip/esp32s3/native_main.c) owns control on core 0. The existing renderer, instrument and 16 factory sounds are unchanged. The [play adapter](../tulip/esp32s3/native_play.c) binds the shared LVGL header, MIDI chooser, 24 parameters, master, live recall and PANIC to the same [request and snapshot implementation](../tulip/shared/modula_ui/noju_owner.h) used on Windows. All widgets stay on the display task. The bottom label shows RAM or Disk. Holding STOP requests shutdown. The top-layer PANIC remains independent of Save. No startup notes, timed exercises or continuous logging. The shutdown summary reports RAM counters and, if teardown reaches that step, main stack and internal heap minima outside rendering. It does not measure DMA underruns.

Each ordinary task notification prompts a check of persistent state. One ingress pass consumes at most 64 bytes before servicing control and worker completion. MORE causes another pass through the fault checks. PANIC closes admission and drops queued attacks, pedal and per-channel ownership. UI failure and deliberate stop suppress restart. For an audio fault the owner silences, drains and joins the writer, detaches the session and then uses [#23 recovery](R11_RUNTIME_001_RESULTS.md) with the existing two restarts and three release attempts. A new session restores the RAM sound and master and starts unassigned. Unknown ownership or unconfirmed silence prevents dependent teardown. A stuck writer can keep shutdown pending indefinitely with input closed. A stopped session requires a separately authorized restart.

**B • Keyboard.** One [IDF task](../tulip/esp32s3/native_usb_midi.c) handles library events and asynchronous client events with one IN transfer. Internal OTG uses the PHY only in the two experiments. Both retain UART0 and disable secondary USB Serial/JTAG. The application never needs the console to play. The UI can run without a keyboard. Select USB MIDI explicitly. No automatic association by name, address or VID/PID. Refresh republishes the current hotplug catalog. Reconnection requires a fresh selection.

[Descriptor and event checks](../tulip/esp32s3/native_usb_packets.h) limit admission to direct full-speed Audio/MIDIStreaming, alternate zero, protocol zero, one bulk IN, cable 0, 8/16/32/64-byte packets and the configured 256-byte IDF control transfer limit. Only notes, bank CC0/32, pedal CC64, CC123 and Program Change reach [M2-001F](M2_001F_RESULTS.md). The [shared router](../tulip/shared/modula_ui/midi_route.h) handles channels 1–16 and Omni, tracks shared keys and pedals, and dispatches bank-zero programs in order. Slots 000–015 are factory, 016–063 reserved and 064–127 user. No SysEx, dump, file command, TX, UART MIDI, hub or multi-device path.

When input is lost, overflows, changes channel or receives PANIC, the owner closes admission, performs PANIC, discards ingress and reopens with a fresh producer token. USB checks the token recorded at submission. Outstanding old reads are halted and flushed or retired on disconnect. Only the callback returns the buffer. A release failure retains uncertain resources. The USB task cannot free the device during the silence barrier. Malformed voice frames also trigger this path. Actual host timing and physical cable behavior remain unknown.

**C • Persistence.** Volatile binds no store, disables Save and starts on channel 1. Writes uses the existing no-format mount, 128-slot bank, asynchronous cache, two record copies and catalog commit, explicit overwrite consent and one writer shared with channel preferences. Preference records with a Windows identity or bad encoding are protected. No USB identity is persisted. A missing worker falls back to RAM. The [storage guard](../tulip/esp32s3/native_storage.c) refuses pre-existing scratch files and conflicting inactive records. Legacy reads still use the existing decoder. Replacement of a differently shaped inactive record can fail conservatively. Preserve it for review. No automatic repair or deletion of an unknown file.

A Save request acknowledgement denotes admission or refusal. Only matching post-commit completion indicates success. Later edits and selections survive completion. Failed writes leave the last good cache available. On clean activation, the existing preset and channel loaders restore committed state. PANIC and disconnection stay independent of the writer. Physical flash/cache stalls, wear and interrupted-power durability have no offline acceptance.

## Evidence

- Quick during development passed 6/6 in 123.49 s. One final Full passed **24/24 in 545.594 s**, zero failures and zero skips (#25 had 22 steps in 624.27 s, build costs vary). The gain test covered 2,670 cases with zero soft, hard or rail samples. The suite includes 45 UI/audio-off cases, 12 ingress and 11 TX scenarios, I²S fault handling, shutdown, Windows smoke and license inventory. The local Full evidence directory is `.idf/validation/67bb0274-e2da-4103-b153-36a62d1b3fe5`. The two additional experimental builds exited 0. Build logs are in `tulip/esp32s3/build/runtime/finalVolatile.log` and `finalWrites.log`.
- [New linked test](../tools/test_esp32_midi/test_play.c) runs both modes in the Debug NOJU suite. It drives the actual adapter, ingress, owner and AMY PCM with mock IDF calls, simulated event ordering, Windows worker and memory store. It covers descriptor truncation and duplicate IN, malformed lengths, unsupported packets, stale callbacks, CC and program filtering, six voices, sustain, the 64-byte budget, queued PANIC, recovery, overflow, disconnect while transfer retirement is pending, explicit reassignment and failed release. Each mode deliberately generated one overflow, two malformed completions and one disconnect. PCM fell below the fixture threshold (absolute sample ≤8) after each fence and fresh notes played.
- Writes additionally holds a Save across continued playing, PANIC and loss, verifies silence before a timed-out drain, rejected deactivation, matching completion, subsequent edit, clean reactivation and restored slot, failed overwrite and cached Revert. A second blocked Save exercises the terminal UI fault path with held notes. The harness invokes quiescence and drain directly. The [existing backend harness](../tools/test_esp32_amy.py) separately exercises #23 UI/audio failure, retry, overload and retention. These tests leave actual FreeRTOS scheduling open. The [LittleFS fixture](../tools/test_esp32_storage/test_storage.c) uses RAM partitions for no-format failures, remount, write errors, channel persistence and protection of a WinMM record, foreign inactive file and temporary file.
- A separate local LVGL probe built the R11 UI in both modes at 1024×600. STOP labels measured 155×20 (RAM) and 152×20 (Disk) at (674,570). A click did not stop. A long-press event latched stop and closed admission. This probe is in ignored `build/runtime/touch.c`. Physical readability and GT911 targeting remain open.
- During development the strict host compiler exposed a Windows macro collision and unused parameters. A later test linked stale objects after a snapshot layout change and failed a request assertion. Recompiling the affected Windows objects resolved it and the focused suite passed. IDF still warns about legacy XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND defaults and an existing unused view local. No dependency changes.

### Host measurements

[Accepted #25 baseline](CLEAN_BASELINE_001_RESULTS.md) and this Full are individual Windows runs. The block period is 5,805 µs at 44.1 kHz / 256 frames. Scheduling gaps and CPU render durations measure different things.

| Probe | #25 | #29 |
|---|---:|---:|
| Release PE / .text bytes | 12,057,601 / 747,632 | 12,061,381 / 747,792 |
| Release .data / .bss | 68,192 / 3,072 | 68,192 / 3,072 |
| Combined MIDI Release render mean / max µs | 40.3 / 313.3 | 22.8 / 117.3 |
| Longest start gap µs / gaps >1.5 periods | 6,639.2 / 0 | 13,093.6 / 1 |
| Coverage mixed edits render mean / max µs | 78.82 / 264.60 | 89.88 / 395.80 |
| AMY core / steady heap bytes | 90,284 / 117,876 | 90,284 / 117,876 |
| Mixed edit allocations / MIDI-only and mixed delta peaks | 0 / 108 and 120 | 0 / 108 and 120 |
| Windows lines | 3,900/4,690 | 3,926/4,709 (83.4%) |
| Functions | 342/380 | 353/391 (90.3%) |
| Branches | 2,953/4,272 | 2,979/4,290 (69.4%) |

Release combined MIDI ran 1,063 blocks, zero over period, 336 RX and 16 TX with zero drops, handles 129 → 129. The single long gap warrants physical timing observation. The independent synthetic WinMM burst received 2,240/2,240 (p95 0.081 ms) and dropped 3/2,240 TX at the 128-item limit, zero TX errors. R11 USB has no TX. The Release controls probe rendered 376 blocks at 50.64/164.10 µs mean/max, zero overruns. Mean/max readback across 64 ten-control batches was 36.49/50.94 ms. Save submission took 2.90 µs and the blocked-Save PANIC probe produced its first silent block in 62.90 µs. Host LVGL tracked a 75,089-byte peak. Windows coverage includes 212/224 lines of the shared owner and 59/62 of the router. It excludes R11-only code. No inference of an audio speedup or real I²S deadlines.

## Offline application artifacts

Local, ignored outputs are `tulip/esp32s3/build/<directory>/modula.bin`, `modula.elf`, `modula.map`, `sdkconfig` and `compile_commands.json`. Only the application is a candidate. Do not use the SDK's generated multi-image commands. The project excludes the version string from the app descriptor. Use the commit, build configuration and hash together.

| Profile directory | BIN bytes | Δ vs default | .flash.text / .flash.rodata | .iram0.text | .dram0.data / .dram0.bss |
|---|---:|---:|---:|---:|---:|
| native | 1,177,792 | 0 | 475,176 / 620,952 | 68,859 | 11,372 / 15,160 |
| native-validation | 1,188,944 | +11,152 | 483,232 / 623,272 | 69,571 | 11,448 / 19,528 |
| play-volatile | 1,300,016 | +122,224 | 540,776 / 676,320 | 69,875 | 11,612 / 36,680 |
| play-writes | 1,301,904 | +124,112 | 542,644 / 676,352 | 69,875 | 11,612 / 36,680 |

Both experiments use 48,292 bytes in the two named DRAM sections (+21,760 vs default, +17,316 vs qualification). Xtensa nm includes a 4,576-byte NOJU view, 4,436-byte session, 4,236-byte MIDI catalog, 2,312-byte preferences and 1,412-byte published snapshot. Static storage is reserved for either mode. Writes adds 1,888 image bytes. Both images use under 35% of a 0x390000-byte app slot and round to 0x13e000 bytes at 4 KiB granularity. Recheck the actual selected partition and exact image before any future operation.

**SHA-256 of modula.bin**

| Directory | Digest |
|---|---|
| play-volatile | `42345dc68c4e5ece22a9cccd1ffa5071765184c15c1e4f91ec5af5103db84047` |
| play-writes | `26c2a82da29d9767cdb3a76d8a8f7a0a9d7e0fc7532d1fc864295157f4a526ea` |
| native | `af6f17e8f4265ee855dee70ed2377df8d4f5e1431e58ade6830615cbebd78a6c` |
| native-validation | `c636522f8abef4d1e8463324617aa8423164a05d228c14ee894f234c4f591b00` |

Compared each rebuilt reference BIN byte by byte with its archived #25 image. Only the build time, embedded ELF digest, image checksum and trailing digest changed. Verified both old and new checksums and trailing digests. Reference BIN sizes and static RAM are unchanged.

Checked image header, appended digest, matching ELF SHA-256, partition table equality, compiler flags, UART/PHY configuration and linked symbols across the four builds. Both playable ELFs contain the NOJU view, ingress and host library. Neither has qualification polling or timed validation notes. Only Writes among the two links native_preset_store. The existing confirm-boot API stays linked and uncalled. SDK-generated build-local bootloader outputs are excluded from the candidate. No changes to bootloader sources, partitions, OTA, security or eFuses.

**Stack and heap.** Main reserves 16,384 bytes, the existing display task 8,192, USB 4,608, and the optional writer 8,192. USB and writer stacks add up to 12,800 bytes before TCBs, IDF USB resources, DMA and allocator overhead. Replayed the Writes compile commands with GCC `-fstack-usage` into separate ignored objects. Individual frames in bytes include owner_service 2,512, owner_started 2,368, finish_job 1,456, exchange 400, view_sync 1,520, USB run 96 and receive 64. The worker can nest midi_settings_write 1,200, replace_preset 1,472 and midi_settings_load 1,216 before filesystem calls, motivating the experimental writer stack. These are single-frame estimates. Physical high-water marks, heap minima, DMA margin, USB and GT911 behavior, audible continuity, wall-clock hours, underruns and recovery timing remain unmeasured.

## Future supervised preflight

1. **Recovery first.** Follow the [accepted unit-specific recovery conditions](B3C_RESUME_001_RESULTS.md) and [#28 audit](R11_PLAYABLE_001_RESULTS.md). Verify the existing full 32 MiB originals, current Tulip/user exports, CH340 ROM access on USB-TTL, target revision, security, partition table, bootloader and stable OTA 1 selection. Recheck the exact app hash and rounded range. Stop for any discrepancy, pending trial or missing recovery. Require separate approvals for access, app replacement, activation/reboot, data writes and recovery. NVS initialization may itself write.
2. **Power and input.** Verify independent supply margin and 5 V under actual keyboard load, USB-KEY data cable, no backfeed, descriptors, host claim and fresh selection. Keep an independent monitoring mute. Stop on brownout, heat, enumeration instability or unusable touch.
3. **Sound and loss.** Begin in RAM at low monitoring volume. Confirm quiet boot, usable level (the earlier Init note was very quiet), six voices, sustain, live changes, touch under load, PANIC during interaction, silence on cable loss, explicit reassignment and fresh notes. Hold STOP and verify sustained silence and confirmed cleanup. Stop on stuck notes, resets, stalls, unexpected writes or uncertain shutdown.
4. **Writes only under separate supervision.** On disposable data, verify consent, Save while holding notes and interacting, continuity, PANIC, selection, orderly drain, restart and readback. Compare unrelated files. Keep free play volatile until coexistence succeeds and writable use is approved.
5. **Then play naturally.** No attached PC, scripts or schedule required. Optional observations include sound, response, interruptions, unexpected resets and end counters. Keep formal B3C physical timing, wire silence and synchronized resource evidence, B4 transports, B5 combined operation and [#13](R11_NATIVE_001_RESULTS.md) open. #26 and #27 stay independent.

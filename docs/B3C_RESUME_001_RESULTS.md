# B3C-RESUME-001 — current NOJU on TULIP4_R11

[Issue #20](https://github.com/fredmerk/tulipcc/issues/20) · 2026-12-28 · Modula 0.0.0-dev · supervised development scope accepted

Main `def6dc712616a3ced08c3b2b72ae5a72408b4730`, branch `task/20-b3c-resume`, dirty with this change and a preserved untracked editor setting. The offline review preceded separate flash and runtime approvals. The candidate accepts local notes and sound changes via the qualification UART. Touch still drives the Local display test. The playable Windows header and a production R11 instrument surface are outside this result.

## Evidence decisions

| Criterion | Previous configuration and evidence | Change and disposition |
|---|---|---|
| Device and recovery | [2a reconciliation](M1_012B3B2_RESULTS.md#independent-raw-evidence-reconciliation--m1-012b3c-2a), [2b standalone](M1_012B3C2B_RESULTS.md), original R11, byte-verified restoration | Reuse the prior device record and fault, allocation, stop and retry evidence within its standalone scope. Both local 2b pre-write copies passed size and SHA-256 again. Live compatibility remains to check. |
| Integrated lifecycle and display | [2c Direct/Local](M1_012B3C2C_VALIDATION.md#qualification-results-and-stop), 1,803.674 s healthy, two audio recoveries, [shutdown and display cases](M1_012B3C2C_VALIDATION.md#r11-shutdown-continuation-results), probe-free idle | Reuse development selection and recovery. Earlier render peaks 1.032/0.687 ms, submit gap 8.547 ms and internal/DMA minima 286,344/278,856 B describe the old load. Measure again under current voices, touch and edits. No display comparison or fault campaign repeated. |
| Musical behavior | [Architecture](NOJU_ARCH_001_RESULTS.md), [editing](NOJU_LIVE_EDIT_001_RESULTS.md), [recall](NOJU_LIVE_001_RESULTS.md), [PANIC](MODULA_HEADER_001_RESULTS.md) on Windows | Reuse schema, gain, live transitions and Windows fences. Replay new owner commands with real AMY. Onboard sound, latency and continuity remain open. |
| Automated coverage | [QA profiles](WINDOWS.md#validation-profiles), [#19 Full](MODULA_HEADER_001_RESULTS.md) at `5c223efa`, dirty editor setting, Windows x86-64 and offline R11, 22/22 | Only docs and evidence changed to accepted main. Reuse unaffected Release, linked UI, coverage, legacy DMA, gain and MIDI tests including the recorded timing caveat. Rebuild both images and target the changed paths below. No repeat Full or Integration for this offline review. |
| Status | Earlier QA and robustness runs recorded a PNG failure. Historical B3C references to Juno and periodic notes describe those images. | Current inventory passes including the design PNG. Keep historical failures, Xtensa incidents and release review open as applicable. The old hash list, erase end and automatic notes do not describe this candidate. |

## Startup and scope

[Main](../tulip/esp32s3/native_main.c) initializes platform/NVS, mounts system and user LittleFS without formatting and starts display and GT911. [Audio](../tulip/esp32s3/native_audio.c) requires a submitted first block and active registered `noju` module. The main task owns control, storage and recovery on core 0. Display, touch and AMY secondary render stay on 0, fill on 1. No affinity, allocation, scanout or synthesis policy changed. Six voices × six oscillator positions, synth 1, stereo 256 frames at 44.1 kHz, 32-bit Philips slots. MIDI is NONE. USB host, AMY file hooks and OTA confirmation remain inactive.

The old Local slider changes a label or background only. The old isolated 750 ms note could interfere with held voices and PANIC. Only Direct/Local qualification now waits for manual notes. [Lab commands](../tulip/esp32s3/qualification_noju.h) use AMY events, public NOJU edit/recall and the shared voice PANIC service. The standard audio path binds the native preset store. Qualification binds NULL because even factory recall can persist the last slot. It starts with Init and has no Save or user bank. Only explicitly approved scratch I/O is proposed. NVS initialization can still change flash.

Audio faults notify the owner once per start. It preserves the first backend cause, retries release at most three times per episode and permits two restarts only after release. Unconfirmed ownership retains resources. **B5 remains blocked.** A terminal UI fault can remain local while audio continues. Require nonblocking owner notification, first cause and release status, revoked UI/touch readiness, published degraded state, explicit audio continuation or bounded acknowledged stop, then confirmed consumer and panel quiescence before dependent release. Test both retention and release. [Open gates](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation) still precede production activation and full B3C precedes B4.

## Offline verification

Run serially in Windows PowerShell from the root.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native -NativeAudio -NativeScanout DIRECT_PSRAM -NativeValidation -ValidationWorkload LOCAL -NativeQualification
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/Invoke-ModulaValidation.ps1 -Profile Quick
python tools/test_amy_core.py
python tools/test_esp32_amy.py
python tools/audit/check_licenses.py
```

Quick `9121fa52-0855-4c2d-bdae-1ff0d3b1f2f4` passed 6/6 in 53.01 s with zero skips. The final focused [Debug replay](../tools/test_amy_core.c) passed after adding checks for all six sustained onset clocks across Pad recall. It also checked pitch readback, pending-cut rejection, silent PCM, retained edit, fresh attack and pedal release. The ESP host suite exited 0 including 13 startup failures, cooperative stop, timeout retention, first cause and bounded restart cases. Inventory passed for 250 assets and one dependency. This is inventory consistency only.

Both incremental builds passed with AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471` and ESP-IDF v5.4.1 `4c2820d377d1375e787bcef612f0c32c1427d183`. Existing CMake Windows escape warnings and unknown XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND settings remain. Checked CMake caches, sdkconfig, Xtensa nm, app_main disassembly, size and esptool image_info v2. Both ESP32-S3 checksums and validation hashes passed, revision range 0.0–0.99. The esptool app version field was empty. Use the staged hash and boot banner for identification.

| Profile | BIN bytes (change vs #19) | ELF text / data / bss bytes | Slot spare bytes |
|---|---:|---:|---:|
| Native BACKGROUND_ONLY, audio/validation/qualification OFF | 1,173,696 (+0) | 542218 / 631360 / 1773249 | 2,561,856 |
| DIRECT_PSRAM LOCAL, audio/validation/qualification ON | 1,184,128 (+496) | 550286 / 633724 / 1777921 | 2,551,424 |

ELF sizes include mapped regions and do not measure heap. Both retain prepared audio symbols. Only the latter calls native_audio_start and native_qualification_poll from app_main and links native_validation_play, modula_noju_set_parameter, modula_noju_recall and amy_voice_service_panic. Production defaults remain OFF for audio and probes.

SHA-256 for local modula files under `tulip/esp32s3/build/`

| Folder | BIN | ELF |
|---|---|---|
| native | `f54ce00c689ebb387d1a6ad1eb940fca3339e5b04d6278bb83f7e3fe8174b6fa` | `ce7e19d5a420983b444f77fe33a16eb1f06ca9322fca6a7efa43dc8743220266` |
| b3c-resume-001/qualification | `1c0da43b3247d7d4ae9413de71ff88eb873211bad8c68c6de21aba8a67ed2cf4` | `1d97c75a373d2e0f90094db4481ca71dfcf87fc668b61b270100ff304f6e3c64` |

## Proposed session — stop for approval

1. Obtain human review of this image, range and recovery risk. On the same unchanged TULIP4_R11 only, confirm stable power, CH340 port and ROM access. Keep identifiers and logs local. Follow the [short preflight](M1_012B3C2C_VALIDATION.md#read-only-preflight-and-proposed-write) using the **new** folder, hashes and erase end above/below in place of the historical profile block. Recheck recovery copy hash, live identity, revision 0.2, 16 MiB PSRAM, 32 MiB octal flash, known security flags zero, no secure boot/encryption. Compare both short reads to the recorded digests. Boot/table [0,0x9000) and OTA [0xd000,0xf000) must match exactly, selecting stable OTA 1 (sequences 1 and 2). Stop on any unknown, mismatch, pending selection or missing valid recovery.
2. **Separate flash approval required.** Reconfirm device and BIN immediately before the app-only 115200 baud write using the linked keep-mode procedure and no reset afterwards. OTA 1 [0x3a0000,0x730000), payload ends exclusively at 0x4c1180, erase [0x3a0000,0x4c2000), last byte 0x4c1fff. Require the exact erase range and esptool `Hash of data verified.` Never use default flash arguments (OTA 0), modify metadata, bootloader, partitions or security, or automatically restore. Stay in ROM. Verification failure stops the session.
3. **Separate runtime approval required before reset.** Audio starts at boot. A healthy approved lab image may remain. On failure preserve evidence and return to ROM. With separate recovery approval and unchanged preflight, [restore original OTA 1](M1_012B3C2C_VALIDATION.md#on-demand-recovery) from the verified private backup, verify and review before reboot. Escalate any broader damage. No routine full backup, readback or restore. Public installation and rollback stay with #13.

### Short operator check after both approvals

Use the guarded UART capture at 115200, LF, low monitoring volume. Require `slot=ota_1`, local, direct-psram, console ready, `B3C-RESUME-001 NOJU lab`, successful startup, audio=1 and backend=0. Observe idle for two reports. Send **one command at a time**, waiting for its marker and next healthy report (five-second polling). Never paste a sequence or queue future attacks. The UART measures lab behavior only and cannot establish immediate user PANIC latency.

| Send in order | Check |
|---|---|
| `!I` `!N` | Init ID 1, note 60 for 750 ms, timestamp pair, clean release. Repeat for synchronized short-note capture. |
| `!H` `!E` `!S` | Hold 48/55/60/64/67/72 at velocity 0.1, raise A by seven semitones (pitch 19, edited=1), pedal down and release all keys. Check sustained sound and smooth transition. |
| `!C` `!E` `!F` `!P` | Pad ID 4 under sustain, edit again. Drag slider continuously through local, full and local redraw. Check LEVEL, edges, touch counts and sound. Only with scratch approval insert `!W` before `!P` for one 64 KiB disposable roundtrip. Require result 0 and review operation counts. Never overwrite an existing scratch file. |
| `!X` `!N` | Cut voices and pedal. Confirm pending=0, edit and preset retained, silence then fresh note. On -2 retry only `!X` once after the marker. If still pending stop the workload and request `!T`. |
| `!H` `!I` `!C` `!S` `!U` | Recall while held, sustain then lift pedal. Check tails and eventual silence. Repeat during vigorous redraw for a stress window. |
| `!T` | Require audio=0, ui_released=1, platform=0 and stopped heap report. Preserve any retention and stop. |

Require result 0 and valid pitch on musical readback. Event submission lacks a delivery acknowledgement. Record command/response counts, missing notes, rejects, clicks, hangs, touch and operator verdict. Stop on unexplained errors, resets, watchdog, declining reserves or display stack ≤512 B. Preserve healthy evidence before any separately approved short-write capture (`!H` then `!A` before shutdown, check first cause, bounded recovery and fresh `!N`). No repeat of other fault cases planned.

### Measurements still due

Record per-phase timestamped deltas and lifetime maxima for both render cores, writes, submission intervals/failures, lock timeouts, display/GT911 progress, flushes, cache, IRQ, task stacks and internal/DMA/PSRAM free, minimum and largest blocks. Compare with 5.805 ms/block at 240 MHz. Separate CPU render intervals from buffered writes and deliberate gaps. The signal flag is cumulative. Exact queue drops, overrun counts and wire underruns cannot be inferred from it or maxima. Keep these open pending correlated event and deadline traces.

Equipment availability unconfirmed. Use the [synchronized measurement contract](M1_012B3C2C_VALIDATION.md#measurement-equipment-and-evidence) with UART, recorder, common-ground 3.3 V analyzer (16 channels, ≥100 MS/s for full LCD), camera or optical touch fixture and non-halting IRQ trace. Decode LRCLK/BCLK/data GPIO 2/8/5 at 44.1 kHz/2.8224 MHz, including silence within six blocks after fault, plus LCD line/frame integrity and contact-to-visible time. Correlate the isolated short note and 670.946/101.570/95.224 ms handler/flush/cache peaks with notes, redraw and scratch phases. Capture EOF-to-ISR entry and actual mask/restore boundaries separately. If equipment is missing, retain these gates and repeat just the relevant windows with the fixture. No physical verdict from UART, host tests or listening alone.

## Approved app-only write — 2026-12-28

[Owner approval](https://github.com/fredmerk/tulipcc/issues/20#issuecomment-8147438573) covered read-only preflight and the exact development image. The staged BIN and ELF hashes matched and both existing recovery copies matched. The known board, flash, security, boot/table and OTA metadata checks passed. The OTA records selected stable OTA 1.

esptool wrote 1,184,128 bytes to OTA 1 at 0x3a0000 in 72.9 s. It reported erase addresses 0x3a0000 through 0x4c1fff inclusive, verified the data hash and returned to the ROM bootloader with `--after no_reset`. Private preflight reads and the write log remain under the ignored build directory.

The owner subsequently approved the runtime session. Physical qualification and the production activation gates remain open.

## Approved runtime smoke on R11 (2026-12-28)

After separate runtime approval, the staged Direct/Local image booted once from OTA 1. The guarded UART run covered Init, single notes, six-note chord requests, held and sustained recall, pitch edits, pedal release, PANIC and a fresh note request. All 17 commands reached their expected markers. PANIC reported pending=0 and preserved edited Pad with pitch 19. The cumulative nonzero-submission flag latched during the first chord window. It cannot establish silence or recovery for individual notes. Cooperative shutdown acknowledged audio stop, UI release and platform shutdown.

| Software observation | Result |
|---|---|
| Healthy reports | 18, last at 93.035 s device uptime. 14,919 I2S submissions, zero write failures, backend faults or NOJU lock timeouts. |
| Audio timing | Core 0/1 render maxima 2.555/1.325 ms against a 5.805 ms block period. Write peak 5.617 ms and submission gap peak 5.820 ms. The latter includes buffered scheduling and does not establish a physical underrun. |
| Heap free/largest/minimum bytes | Internal 283,976/221,184/283,976. DMA 276,488/221,184/276,488. PSRAM 14,791,724/14,680,064/14,790,380. |
| Stack and display | Display low-water 4,264 B, audio 15,040/11,008 B, main 9,928 B. 36 touch changes, 76 flushes and 3,049 VSYNC events with zero writeback errors. Handler/flush/cache writeback peaks 96.339/10.500/1.588 ms. |
| Timing probes | Core 0 mask probe peaked at 84,818 cycles, with no core 1 mask samples. GDMA clear peak 691 cycles and IRQ interval peak 1,395,792 cycles. These counters leave absolute IRQ latency and actual mask boundaries open. |

The full-redraw mode commands were acknowledged, with zero background updates in that window. There was no listening or visual verdict, synchronized wire or optical capture, scratch write, or fault injection. Stress under verified full redraw, storage coexistence, the short-note observation, physical PANIC silence and all other physical gates remain open. The board is parked after the acknowledged shutdown. B4 and production activation remain gated.

The raw UART capture and host runner are local under the ignored build directory. Capture SHA-256 `6ed2b1f5b62438a80fb8c3d09827371a5675c4a4b9fe78640b3090648f4d94d0`.

## Supervised R11 session (2026-12-28)

Ran the five operator steps on the already verified OTA 1 Direct/Local development image under the [owner authorization](https://github.com/fredmerk/tulipcc/issues/20#issuecomment-8147779789). One boot, with the firmware parked after cooperative shutdown.

| Step | Operator observation | UART result |
|---|---|---|
| Boot and Init note | Silent boot. The single note was audible on replay but very quiet. | OTA 1 and audio-ready markers present. Both single-note requests logged a 750 ms interval. |
| Six-note chord, live edit, recall and sustain | Continuous transition and natural fade after pedal release. | Chord and pedal commands acknowledged, pitch changed to 19, Pad recalled under sustain, pedal release acknowledged. |
| Intensive touch while sounding | Display responsive and sound continuous. | Full redraw verified over 20.35 s with 1,005 background updates, 1,158 flushes, 116 refreshes, 690 VSYNC and framebuffer events, and zero writeback errors. |
| PANIC and fresh note | Silence, then normal resumption. | PANIC returned 0 with pending=0 and retained edited Pad at pitch 19. A fresh note was scheduled and heard. |
| Orderly stop | Clean stop followed by silence. | Audio stop, UI release, platform shutdown, and post-stop heap report confirmed. |

One live edit during the transition into the touch workload returned `NOJU_PARAM_BUSY`. The host guard closed that capture. UART was reattached to the same boot and the edit succeeded on retry. The two local UART logs preserve the capture gap and the firmware counters across it.

| Software measurements | Result |
|---|---|
| Audio | 46,455 successful submissions by the last report at 276.102 s uptime. Zero write failures or backend faults. One NOJU control lock timeout. |
| Audio timing | Core 0/1 render peaks 1.976/1.042 ms against a 5.805 ms block period. Peak write 5.618 ms and successful-submission gap 5.860 ms. Buffered submission timing alone cannot determine physical underruns. |
| Heap free / largest block / minimum, in bytes | Internal 283,976 / 221,184 / 283,976. DMA 276,488 / 221,184 / 276,488. PSRAM 14,791,724 / 14,680,064 / 14,784,680. |
| Display and stack | 2,471 touch changes across the boot. Handler/flush/writeback peaks 223.864/104.855/2.092 ms. Display stack low-water 4,200 B, audio 15,040/11,008 B, main 9,928 B. |
| Timing probes | Core 0 mask probe 84,818 cycles peak, with no core 1 mask samples. GDMA clear peak 691 cycles and IRQ interval peak 1,407,306 cycles. |

**[Accepted for supervised development](https://github.com/fredmerk/tulipcc/issues/20#issuecomment-8147984999).** The listening observations and verified redraw workload close the supervised checks above. The quiet Init note needs a level reference if pursued. Physical I2S and LCD continuity, post-fault wire silence, touch-to-visible and user PANIC latency, absolute IRQ latency and masking duration, display timing tails, and the historical short-note observation still need synchronized measurements. Scratch storage and deliberate fault cases were outside this approval. The next measurement is a synchronized capture through the same redraw and PANIC sequence. Full B3C acceptance and B4 remain gated.

Raw captures are retained locally. SHA-256 `a2857c25210f20824346a0026a306e068fbcfe85cc2401f5064666f5ee39899e` and `a96ed19c0ea50de6a9a7f3d59f9ca445bb8c27fcab9069fb74602860b8e3de9f`.

[Published results](https://github.com/fredmerk/tulipcc/issues/20#issuecomment-8147932106).

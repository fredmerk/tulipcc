# NOJU-001D3B5 | Global MIDI preferences

[Issue #21](https://github.com/fredmerk/tulipcc/issues/21) · 2026-12-28 · Modula 0.0.0-dev · [accepted in software scope](https://github.com/fredmerk/tulipcc/issues/21#issuecomment-8149417244) at `83492fdd2725cb9393aaafb5566176852842ee9c`

Base `23dfd4a3d4e920c8389d1cd5b3769112546e666c`, verified local and remote main. Tested `551ec2a5ec1d31722784b538a92dcfaf699f9282` on `task/21-midi-preferences`, dirty with the pre-existing untracked editor setting. Documentation follows separately. Targets are Windows x86-64 and offline TULIP4_R11.

## What the musician can expect

| Event | Live and durable behavior |
|---|---|
| First run, missing, unreadable, invalid or unsupported file | Unassigned and channel 1. No automatic repair. A read I/O error raises a storage warning. |
| Ordinary startup | Restore the acknowledged channel, including Omni. Try the preferred input once if the complete interface identity uniquely matches a usable entry. The UI can start before that attempt completes. |
| Explicit `--midi-in N` | The requested ordinal takes priority for this session and keeps the existing startup failure policy. The saved channel still applies. A subsequent channel change preserves the prior preferred input. Only a successful explicit popup choice changes it. Output selection stays session-only. Diagnostic `--native-midi-test` bypasses settings. |
| Absent, ambiguous, unsupported or failed preferred input | Leave admission closed for that input. Show the unavailable preference in the common MIDI popup. Ambiguous and unsupported rows are disabled. Refresh updates availability. Reconnect requires explicit selection until next startup. |
| Failed replacement or matched removal | Preserve the preference. A stale request may leave the old input playing. Failure after retirement leaves Unassigned. Unconfirmed release still prevents replacement. |
| Explicit Unassigned | Clear the preference after acknowledgement, even if no input is active. Preserve the channel. |
| Failed write | Show **MIDI unsaved** and popup feedback. Keep the live configuration. Restart reads the prior durable file. A subsequent different acknowledged choice submits the latest configuration. There is no timer retry. |

See the [Windows guide](WINDOWS.md#remembered-midi-settings) and [prior WinMM qualification](NOJU_001D3B4_RESULTS.md).

## Record and ownership

The [portable codec and coalescing policy](../tulip/shared/modula/midi_settings.c) use one file, `data/midi-v1.bin`. Bytes 0–7 contain ASCII MM, version 1, channel (0 Omni or 1–16), transport (0 empty or 1 WinMM), label byte count and a little-endian 16-bit identity unit count. Next come up to 511 UTF-16LE units, up to 127 UTF-8 display bytes, and the shared four-byte little-endian record checksum. Total 12–1,161 bytes. No terminators on disk. The reader requests one extra byte, verifies exact sizes and checksum, rejects invalid transport, channel, ID/label combinations, embedded zeros and malformed surrogate pairs. Windows validates UTF-8 before use. The checksum detects accidental corruption. No bank keys, controller profiles, sound format or AMY code changed.

The startup control owner reads before servicing musical requests under the existing readiness deadline. The [WinMM worker](../tulip/windows/win_midi.c) matches the full opaque interface with case-insensitive ordinal comparison. A display name or scan ordinal cannot establish preference identity. A catalog over 32 inputs cannot prove uniqueness. The existing sequential switch repeats identity checks, gates RX, releases keys and sustain, retires the old handle, and verifies and starts the new one before admitting it. The one-shot restore request is consumed even on a miss. Refresh and removal cannot schedule a restore.

The input lock protects acknowledged choices. A successful explicit admission or unassignment changes the identity. The control owner changes the channel after releasing prior sources. A wake and bounded polling drive the existing [storage worker](../tulip/shared/modula/preset_worker.c). Its single job slot now accepts a function for either settings or preset work. Current settings and one immutable copy are bounded. Intermediate choices collapse into the latest one. Completion never writes back to live state. A successful snapshot that matches the latest choice needs no repeat. A stale failure cannot cancel newer work.

The [Windows control owner](../tulip/windows/win_noju.c) alternates ready sources. Settings also work without a sound bank. Only the writer uses the shared temporary path during play. It flushes and replaces the target using the existing Windows adapter. Closing admission and PANIC precede the 1 s storage drain. A timeout preserves the session and error exit while main retries cleanup after joining the control owner. A permanently stuck device can hold process exit. Interruption before replacement can lose pending changes.

## Automated evidence

[Full](WINDOWS.md#validation-profiles) ran once on `551ec2a5`, run `0e4a58eb-3b06-4c77-a36a-ce2307b97d27`. **22/22 passed in 349.41 s**, no skips or retries. Both linked configurations, 17 lifecycle scenarios, seven Windows smoke tests, instrument and storage checks, WinMM burst, coverage, host ESP audio/I2S/legacy DMA, 12 MIDI ingress and 11 TX scenarios, gain, inventory and both offline builds passed. Measured Windows coverage was 64.6% lines, 72.6% functions and 48.2% branches. The gain probe reported zero soft, hard and rail counts. Injected driver/storage errors and retained-shutdown exit 1 are expected evidence. Targeted Debug and mock tests also passed during development. The only later build change affects R11 link retention, verified separately below.

- [Record and driver mocks](../tools/test_win_midi.c) cover first boot, empty input, Omni, corruption and invalid fields, truncated and oversized data, I/O faults, restart, duplicate labels, reordered ports, case-equivalent duplicate IDs, absent or unsupported IDs, open/start failures, CLI priority, removal before Refresh, unrelated removal and explicit clear. The linked popup verifies disabled unavailable readback, failed persistence, successful replacement and restored assignment.
- [Linked storage and PCM](../tools/test_noju_controls.c) freeze an Omni write and force it to fail after 16 newer channels. A named Save, Program Change, Revert and PANIC run while blocked. The second settings write persists channel 16. Disk readback confirms both the independent sound and the channel.
- [Native shutdown](../tools/test_windows_display_shutdown.c) runs the original stalled preset case and a separate stalled settings case. The latter restores channel 16, selects Omni and queues a sound Save. Held and pedal-sustained notes become silent on the first rendered block. All six initial and 32 post-timeout blocks are zero. Restart is refused during retention. Release permits both disk readbacks and one cleanup with the expected timeout exit 1.

## Windows resources and timings

Release PE and section sizes measured with the same Windows toolchain before and after. The [#12 data](PRESET_ASYNC_001_RESULTS.md) supplies the earlier timing comparison.

| Bytes | Main | D3B5 | Change |
|---|---:|---:|---:|
| Release PE file | 12,029,411 | 12,055,593 | +26,182 |
| .text | 744,432 | 747,568 | +3,136 |
| .rdata | 4,423,648 | 4,423,808 | +160 |
| .data + .bss | 68,480 | 71,264 | +2,784 |

Each in-memory MIDI value is 1,154 bytes. Current and frozen copies use 2,308 bytes before flags, 2,312 with flags and alignment. No new thread, queue, handle or worker stack reservation. The shared thread keeps its 64 KiB reserve. GCC `-Os -fstack-usage` isolated frame estimates were unchanged for WinMM worker (39,312 bytes), control service (2,560), storage worker entry (64), dispatch (48) and stop (80). New frames are 1,264 for Windows startup settings, 1,296 for decoding and 1,248 for writing. These are individual frames, excluding callees and driver stack. No physical high-water measurement.

| Single host sample | Debug | Release |
|---|---:|---:|
| Added startup read and load of a channel-only record, µs | 582.0 | 388.8 |
| Channel change and asynchronous submission, µs | 19.3 | 4.4 |
| Paced test under settings barrier, ms | 1,127.9 | 1,122.4 |
| Peak route / render, µs | 49.6 / 208.7 | 70.3 / 177.9 |
| Handles before / active / after | 204 / 208 / 204 | 204 / 208 / 204 |

The baseline did no MIDI settings read or write. The startup sample includes dispatch of the loaded values to preference state, excluding driver discovery and open time. Each replay drove 40 notes and pedal messages and 200 timed blocks plus sustain and tail checks. Sampled AMY queue peak stayed at 18. The instrumented thread made zero wrapped malloc calls during submission, 20 during the replay (same as the unblocked baseline), zero in timed renders. The count excludes library-internal allocations and other threads. Release alternating user recall averaged 3.99 µs (previously 4.21), sound Save submission 3.4 µs (previously 4.7).

The separate combined WinMM test used a mock driver with real MIDI routing and AMY, **without an attached sound bank**. The first settings replace remained blocked through 16 cycles of device switches, channel changes, six-note chords, sustain, rejection of late traffic and final removal. Only two writes occurred. The frozen A/channel 1 record was followed by B/channel 2, which restored on restart.

| Combined workload | #12 Release | D3B5 Release | D3B5 Debug |
|---|---:|---:|---:|
| Elapsed ms / blocks | 6,165.3 / 1,063 | 6,159.6 / 1,062 | 6,148.1 / 1,060 |
| RX / TX / drops | 336 / 16 / 0 | 336 / 16 / 0 | 336 / 16 / 0 |
| Render mean / peak µs | 41.1 / 267.4 | 33.8 / 273.6 | 72.8 / 352.0 |
| Maximum start gap ms | 8.224 | 6.762 | 6.610 |
| CPU, % of one core | 2.03 | 1.01 | 2.29 |
| Sampled peak private KiB | 6,040 | 6,068 | 6,072 |

Both D3B5 configurations returned to 129 process handles, with zero renders over 5.805 ms and zero start gaps over 1.5 periods. A separate synthetic burst offered 2,240 messages each way. The earlier combined test did not write MIDI settings. Sampling, host scheduling and the changed workload prevent attributing CPU or latency differences to the implementation alone. These measurements do not establish end-to-end audio latency.

A supplemental local GCC -Os probe called the real Windows file adapter and decoder 100 times per case in an isolated data directory. Mean/peak µs were 36.82/78.80 for missing, 248.35/504.00 for 12 bytes and 251.02/931.80 for 1,161 bytes. The maximum record round-tripped with 511 identity units and 127 label bytes. Appending one byte produced the expected corruption result and channel 1 fallback. This repeated-read sample excludes discovery and is sensitive to filesystem caching.

## R11 and remaining gates

Post-build symbol inspection found that section garbage collection dropped the unused MIDI codec and the previously linked `preset_execute` when the worker switched to a generic callback. The Full images measured 1,175,216 and 1,186,064 bytes. Commit `eaf752ab86afb436dd82f39329aef0488fff8b3f` adds those prepared entry points to the existing R11 retention list. Rebuilt both native profiles offline and checked the final ELFs with Xtensa nm and size. The code is inactive and allocates no running MIDI preferences session on R11.

| R11 bytes | Main BIN | Final BIN | Delta | Final ELF text / data / bss |
|---|---:|---:|---:|---:|
| Native default | 1,175,328 | 1,176,176 | +848 | 544674 / 631392 / 1773361 |
| DIRECT_PSRAM LOCAL qualification | 1,186,192 | 1,187,008 | +816 | 553142 / 633756 / 1778041 |

Both builds passed. Both contain `preset_execute`, the storage worker entry points, settings load/write and preference stage/complete. Static bss stayed unchanged and ELF data grew 16 bytes in each. Both offline builds warn about unknown Kconfig symbols `XTAL_FREQ_AUTO` and `SPIRAM_CACHE_WORKAROUND`. The Windows build also emitted pointer conversion warnings in AMY instrument code. SDK configuration and dependencies were left untouched.

Physical two-input WinMM switching and recovery, actual driver and audio endpoint behavior, R11 transport identity, USB/MIDI, flash/cache interference, stack margin and power-loss recovery remain open. [B3C physical evidence](B3C_RESUME_001_RESULTS.md), B4 and B5 gates are unchanged. No hardware operations, external MIDI or production activation, OTA confirmation, integration or release.

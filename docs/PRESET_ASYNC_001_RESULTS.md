# PRESET-ASYNC-001 | Saving while playing

[Issue #12](https://github.com/fredmerk/tulipcc/issues/12) · 2026-12-28 · Modula 0.0.0-dev · accepted in software scope

Base `46dd839fea9c10c4f7a38b73bf8bc364236eaeb7` after verified local and remote integration of [#20](B3C_RESUME_001_RESULTS.md). Initial Full candidate `04c138347bec59cdafe3b649f510d813d8270b57` on `task/12-preset-async`, dirty with the existing untracked editor setting. Documentation follows separately.

## Ownership and persistence

The musical owner must service MIDI, the display must process input, and the existing WinMM worker must handle device I/O and release. None can safely wait for disk. The [worker](../tulip/shared/modula/preset_worker.c) waits for one detached job and signals completion. No per-request thread, heap buffer or growing queue is needed. The [generic session](../tulip/shared/modula/preset.h) uses the existing [bank and storage format](PRESET_001_RESULTS.md).

1. Restore before play. With exclusive access, read and validate all 64 user records into a fixed cache with per-slot status. Factory records remain read-only. During play, browsing, live recall, Program Change and strict Revert use committed in-memory data. Startup repair never replaces an invalid record. External modifications require reopening the bank. This trades startup reads and RAM for bounded live access.
2. The [control owner](../tulip/windows/win_noju.c) checks the source generation and revision and accepts one immutable snapshot (NOJU uses 52 sound bytes plus 12 name bytes). The session retains the target, bank and active job identity. Another Save or a recall of the pending destination returns BUSY. Browsing still sees the prior commit. UI edits, other selections and PANIC remain available.
3. Only the worker uses the store after startup. It writes the inactive record then publishes the catalog, without touching the live instrument, MIDI, AMY or display. The owner polls completion without waiting and checks job and bank identity. Failure preserves the prior record and reference. A separate completion token survives intervening MIDI and UI publications. A Save error takes priority over a startup-reference warning.
4. Success updates the destination cache. Without intervening recall, the saved bytes become the reference without reapplying them. Later edits remain audible and determine the star. Any accepted recall, even away and back, prevents completion from changing the live selection or reference.
5. A single pending slot coalesces startup-reference changes. Save has priority over queued metadata. A newer selection is persisted after the Save. Until that follow-up commits, interruption can restore the just-saved slot. A failed metadata write warns the player and leaves the last durable catalog in effect. Normal shutdown drains the final selection.
6. Stop closes admission and drains outside the render and mailbox locks. Windows allows 1 s initially. A timeout retains the session, store and worker, reports failure and prevents premature deactivation. After the musical owner exits, the main thread pumps events and retries until cleanup is confirmed. A permanently stuck filesystem can therefore hold process exit.

## Automated evidence

Ran [Full](WINDOWS.md#validation-profiles) once, run `89d5995b-f1fe-420c-9757-bc1491c4b6db`. **21 of 22 steps passed, one failed, no skips.** Windows coverage failed in the sandbox. Playback device open returned -1 in one test and another missed MIDI readiness. The targeted `tools/Measure-WindowsCoverage.ps1` retry on the same revision with Windows desktop access passed all seven smoke tests and the WinMM scenario. Measured scope reached 63.0% lines, 71.2% functions and 46.9% branches. The original Full result remains failed. The remaining steps passed including shutdown, host ESP audio/I2S/MIDI and legacy DMA, license inventory, NOJU gain (zero soft, hard and rail counts) and both offline builds.

The [generic tests](../tools/test_preset.c) inject record and catalog failures, check old data before publication and after failure, reject cross-bank completion, switch away and back, and reopen the bank. The [linked tests](../tools/test_noju_controls.c) cover named overwrite, 128-slot navigation, strict recovery, editing, PANIC, Save/MIDI ordering and delayed UI readback. A blocked write preserves the old name. Editing 31 to 35 during Save keeps 35 starred until returning to 31. In a separate race, Program Change to Pad survives completion and restart while slot 064 contains the captured value 32. A 10 ms stop times out, deactivation refuses, and retry succeeds after release.

### Windows x86-64 timing

The harness drives the real router and AMY serially with the control thread joined. A separate storage thread waits at catalog publication. Ten cycles each send note-on, sustain down, note-off and sustain up in order. Each message gets five timed blocks plus separate held PCM checks and a final release tail. All intermediate idle states, sustained sound and final silence passed.

| Probe | Debug | Release |
|---|---:|---:|
| Save submit including service, µs | 5.4 | 4.7 |
| Paced interval inside blocked write, ms | 1,145.1 | 3,118.7 |
| Peak route time, unpaced / blocked, µs | 13.3 / 71.0 | 13.1 / 141.1 |
| Peak render time, unpaced / blocked, µs | 27.0 / 125.0 | 11.6 / 212.8 |
| AMY delta queue sampled peak, both runs | 18 | 18 |
| Wrapped owner malloc calls per run / timed render | 20 / 0 | 20 / 0 |
| Process handles before / active / after | 206 / 210 / 206 | 212 / 216 / 212 |

Submission and BUSY handling had zero wrapped malloc calls. Counts exclude other threads and library-internal allocators. The 200 timed renders per run stayed below 5,805 µs. Sleep pacing varies with Windows scheduling. The unpaced control run and blocked replay compare work and resource use, without establishing input-to-output latency or continuous real-time scheduling.

The historical [synchronous probe](PRESET_001_RESULTS.md) peaked at 139 ms. Submission now ends before durable completion. Release storage counters across the linked test recorded 70 reads in 14.09 ms total and 53 writes in 244.89 ms total. Alternating user recall averaged 4.21 µs with a 4.70 µs peak, previously 3,593.59 / 4,117.50 µs in the [#19 baseline](MODULA_HEADER_001_RESULTS.md).

In the separate combined WinMM workload, both configurations received 336 and sent 16 with zero drops or over-period renders. Release recorded 1,063 blocks, mean/peak 41.1/267.4 µs, maximum start gap 8.224 ms. **Debug had one long start gap** of 12.422 ms despite a render peak of 896.2 µs. Release process CPU was 2.03% of one core and private memory peaked at 6,040 KiB (prior 0.76%, 3,308 KiB). These process-wide samples include host variability and cannot isolate worker cost. Release handles returned to 129. The separate synthetic burst offered 2,240 events each way.

## Resource budget

Windows session 4,448 bytes including the 64-byte Save buffer and 4,096 record bytes, job 88 bytes, UI snapshot 1,412 bytes. One thread reserves 64 KiB stack and adds four handles. Release PE file 12,029,411 bytes (+33,614), text 744,416 (+3,200), rdata 4,423,648 (+128), data plus bss 68,480 (+4,752) against #19.

Offline TULIP4_R11 sizes against [#20](B3C_RESUME_001_RESULTS.md), in bytes. Xtensa nm confirmed session, dispatch, execution, completion and worker symbols in both ELFs.

| Image | BIN (delta) | text / data / bss |
|---|---:|---:|
| Default | 1,175,328 (+1,632) | 543830 / 631376 / 1773361 |
| DIRECT_PSRAM LOCAL qualification | 1,186,192 (+2,064) | 552334 / 633740 / 1778041 |

Default ELF DWARF gives 4,436 bytes per session and 56 per job. Budget these separately when activating, plus a 4,096-byte task stack and FreeRTOS overhead. The proposed worker uses priority 1 on core 0, task notifications and a static semaphore. Neither target has a measured worker stack high-water mark.

## Shutdown regression and acceptance

[Conditional approval](https://github.com/fredmerk/tulipcc/issues/12#issuecomment-8148541533) required a stalled shutdown with active voices. The [Windows lifecycle test](../tools/test_windows_display_shutdown.c) uses the real native MIDI entry point, SDL quit, MIDI quiescence, control owner and storage worker. It substitutes the audio device callback and WinMM output, renders real AMY PCM and writes to an isolated disk bank.

- **Reproduced** on `60ca28b603feb895f2303ef0f7c541226ad158cb` with the new probe. All six blocks contained nonzero PCM at the start of the storage drain. The probe first renders past the startup bleep and verifies silence. It releases note 60 under sustain for 200 blocks, holds note 67, saves to 064 and verifies audible PCM with catalog publication blocked.
- **Correction** in `f685f08ad92268c67a710bc1fd1e325c11e57f52`. The Windows owner requests and services existing PANIC before waiting for storage. The render hook also observes pending PANIC on contention. No added render wait or worker.
- **Passed** with MIDI admission closed. The first block and all six checked blocks were exactly zero, with the allocator idle. One block is 256 frames or 5.805 ms of rendered audio at 44.1 kHz. After the real 1 s timeout another 32 blocks were zero with the barrier still closed. These offline samples do not measure wall-clock output latency.
- The writer was still live, the session pending and restart refused. Releasing the barrier produced one catalog commit, successful token 2, clean slot 064, worker exit and disk readback of Shutdown after detachment. Instrument unload, audio and display teardown occurred once. The child reported the timeout and exited 1 as required.
- **Targeted validation** on Windows x86-64, Modula 0.0.0-dev, existing untracked editor setting. Debug and Release built at the correction SHA. All seven Release smoke tests passed. All 16 Debug lifecycle scenarios passed with the harness at `84da55cd009a1b254756b5395e326386ac18270c` linked to those Debug objects. The only follow-up change flushed buffered diagnostics before checking marker order, after a false ordering failure. The initial probe also needed the explicit silent baseline to isolate the startup bleep. Reused the earlier Full and coverage retry above. R11 code was unchanged.

## Remaining gates

The R11 qualification interface is volatile. The FreeRTOS adapter is linked offline only. Before enabling a writable instrument on R11, open the session after mount, give the worker exclusive bank access and drain before unmount. Measure task stack margin, heap, scheduling, flash/cache interference during rendering, MIDI release and display load, and interrupted writes under real power loss. Host barriers and injected failures cannot establish these physical results.

All [#20 physical measurements](B3C_RESUME_001_RESULTS.md) remain open, including the quiet Init observation, synchronized I2S/LCD and fault silence, user latency and IRQ timing. No hardware, production or external MIDI activation, B4/B5, distribution or #12 integration.

## Development observations

A premature link used stale objects. Building first resolved it. The new probe initially supplied an out-of-range edit and inherited a prior sound whose tail failed a silence assertion. It now uses a valid value and establishes silent Init explicitly. A recursive allocation probe overflowed the stack and was replaced by a thread-ID counter. A failed selection write could obscure a subsequent Save failure. The UI now prioritizes Save failure and the test isolates both writes. Targeted generic and linked Debug tests passed after correction.

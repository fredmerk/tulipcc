# STABILITY-001 initial diagnostic review

26 December 2026, within the 45-minute investigation window starting at
10:47:58 local. Branch `modula/stability-001` from accepted D2
`17f27d32251e070d1a86bc90c4178aef08f62bba`. Tracked tree clean during
testing, existing untracked editor settings left alone. Modula
`0.0.0-dev`, Windows x86-64 GCC 15.2.0, R11 ESP32-S3 IDF 5.4.1,
Xtensa GCC 14.2.0 esp-14.2.0_20241119, ccache 4.10.2 and Ninja 1.12.1.
The Windows D2 tests used the accepted precommit builds identified in
[D2 results](NOJU_001D2_RESULTS.md). AMY remains at a3bd14b6.

## Startup and restart

The [synthetic instrument](../tools/test_esp32_amy/test_backend.c)
failed to acquire the render lock within 100 ms. This explains the three
initial reproductions. The earlier [C1 and C2 reports](TECHNICAL_DEBT.md#r11-host-lifecycle-startup-assertion)
lack return codes, so attribution of those exact runs remains open.

In a build-local copy, logged the owner startup result, state, first fault,
backend fault and mock lock expiry. Ran the owner cycle followed by the
runtime fault test in one process (pair), and the scripted
`main-restart-failure` separately. Each trial starts a fresh process.

| Polling mock | Pair failures | Script failures |
| --- | ---: | ---: |
| Sequential | 2/50 | 0/50 |
| Eight concurrent processes | 1/120 | 0/120 |

- Sequential trial 31 failed reactivation at line 901 after 109 ms.
  The earlier intentional activation failure in this case is expected.
- Sequential trial 39 and concurrent trial 93 failed line 911 on restart
  one and two after 109 and 125 ms respectively. The original injected
  short write remained first fault -16.
- All three unexpected returns were module error -30 with owner stopped
  and backend fault zero. The backend had reached readiness. No evidence
  implicates a 500 ms backend startup deadline or a stuck renderer here.

A further trace recorded 1/100 pair failures sequentially and 0/240
with six workers. All 340 scripted runs passed. Sequential trial 70
failed on restart two with -30. Seven failed polls spanned 109 ms while
six more blocks were dispatched, with no injected fault at the timeout.
The fill thread releases the lock between blocks. This confirms missed
acquisition opportunities while rendering progressed. See
`trace/1-pair-70.txt`. Across the two polling experiments, 4/510 pairs
failed and 0/510 scripted cases failed. Concurrency varied between runs
and did not reliably provoke the issue.

The mock polls a critical section with Sleep(1) while simulated DMA uses
Sleep(2). A sleeping poller can miss unlocks. The R11 implementation
uses a timed FreeRTOS semaphore. A diagnostic Windows mutex with a timed
wait replacing only the mock locking mechanism passed both scenarios
50/50 sequentially and 120/120 concurrently each. The full nine-case
suite passed on the original executable and on the timed variant, including
stalled render, retained resources, bounded restarts and terminal stop.
The exact historical scripted assertion remains unresolved.

**Proposed minimal fix** — use a timed mutex in the ESP host mock,
including the worker's zero-time ownership check and handle cleanup.
Keep 100 ms, fault injection and all assertions. Record stage, return,
fault and state on unexpected failure. No production change proposed.
The Windows AMY implementation also uses polling. Exercise actual Windows
activation separately on recurrence before changing its synchronization.

## Windows reliability

The Miniaudio lifecycle mock passed 50 sequential and 50 four-worker
launches. The checked AMY core passed six of each. The D2 probe passed
40 fresh launches and both real Release playback regressions passed.
The D2 idle batch assertion and its pan ordering reproduction are
documented separately in the D2 results. One historical exit 3 lacked
diagnostics. A deliberate failing diagnostic build printed an assertion
before hitting the runner's 30 s limit. Preserve stderr even on timeout.

A prior simulator publication failed at Simulate-Tulip.ps1 line 68 copying
an in-use SDL2.dll. This is a file sharing conflict after linking. Serialize
publication and simulator/test execution against the shared output.
The sandbox playback device failure cleared with interactive access.

## Xtensa compilation

Replayed 12 qualification translation units from the saved compile database
in separate Ninja output directories. Included the six units involved in
the C4 qualification cache errors and six AMY files. Fresh caches were
warmed at one job count and read at the opposite count.

| Seconds for 12 objects | One job | Eight jobs |
| --- | ---: | ---: |
| Direct compiler | 7.86 | 2.75 |
| Empty cache | 14.00 | 4.42 |
| Warm cache | 0.83 | 0.33 |

All 72 outputs matched by SHA-256 across modes per source. Both warm
passes had 12 direct hits. Six unchanged reruns did no work. These are
selected compiler replays, with no full clean SDK rebuild.

The documented Build-Tulip.ps1 incremental builds passed twice each
for default and NativeAudio + NativeValidation + NativeQualification
(DIRECT_PSRAM, LOCAL). The R11 project version was
`tulip-windows-baseline-89-g17f27d32`. Each pair produced identical
modula.bin SHA-256 values (prefixes ec779417b591 and a650b9477d1f
respectively). These were builds only.

C4 retry logs show ccache temporary-file permission errors. Other logs
end after bootloader steps without a compiler diagnostic. No comparable
compiler crash reproduced. The available Windows application records and
sample of up to 10,000 recent system events yielded no matching compiler
crash or common hardware/resource explanation. This cannot exclude
machine faults. The reported compiler incidents remain unresolved.

**Proposed minimal action** — verify workspace temporary/cache write
access under the invoking account. Keep current job counts and pins.
On recurrence preserve exact command, stderr, exit/exception code,
compiler path and version, preprocessed failing input and Windows fault
record before retrying the same unit directly and via an isolated cache.
No global cache purge or timeout increase is justified.

Local evidence is under `tulip/esp32s3/build/stability-001/`, including
input hashes, prior build logs and binaries in both before-* directories,
matrix.py, per-mode hashes and stats, probe.py, individual failure logs,
timed and trace variants and full-suite logs. Existing C1/C2/C4 evidence
is retained. Diagnostic variants are outside tracked sources.
[All R11 gates](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)
remain open. No flashing, dependency changes or D3 work.

## STABILITY-001B targeted stabilization

26 December 2026. Same branch, revision, tool versions and targets as
above, dirty for this host-only change. Human acceptance confirmed on
26 December 2026. Final review verified that only the host test changes
locking behavior. Production AMY locking remains unchanged. The mandatory
pre-tag stabilization milestone and all R11 qualification gates remain
open. The [Xtensa compiler crashes](TECHNICAL_DEBT.md#xtensa-compiler-crashes-unresolved)
remain unresolved.

### Lock behavior and scope

The [pinned lifecycle patch](../tools/amy_lifecycle_b3c1a_a3bd14b.patch)
and generated R11 qualification source agree. ESP-IDF uses a FreeRTOS
mutex with a timed `xSemaphoreTake` for the owner's bounded acquisition.
The caller passes 100 ms for activation and deactivation, converted to
RTOS ticks. A per-task depth count supports nesting. The sleeping polling
loop responsible for the host reproductions is absent on ESP-IDF. Real
contention can still exhaust that deadline. Hardware timing remains open.

The [host harness](../tools/test_esp32_amy/test_backend.c) now uses an
owner-checked recursive Windows mutex with a single timed wait. A zero
timeout still probes immediately. Abandoned or failed waits fail the
test. The existing fill task's exclusive acquisition is unchanged in
purpose. The secondary render worker only probes with zero timeout.
The test closes the mutex after confirming no mock tasks remain.

Native Windows AMY has its own critical-section polling implementation.
It shares the theoretical missed-acquisition risk. Neither real Release
playback test showed a production failure. No production lock, render,
shutdown, UI, dependency or timeout changes were made.

### Validation

The handoff test holds the lock through a failed zero-time probe and
signals the holder at the bounded wait call. The waiter must acquire and
release before the next block can take ownership. A build-local negative
control using repeated zero-time probes and Sleep(1) failed the handoff
as intended (diagnostic exit 42). The timed version passed. Existing
stalled-render tests still verify timeout, retention and recovery.

The original workload used fresh processes with an eight-second limit
and no retries. Each pair runs the owner cycle and runtime fault sequence
in the same process. Each scripted restart runs separately.

| Processes at once | Pairs passed | Scripted restarts passed |
| --- | ---: | ---: |
| 1 | 50/50 | 50/50 |
| 8 | 120/120 | 120/120 |
| 6 | 240/240 | 240/240 |
| 1 | 100/100 | 100/100 |
| Total | 510/510 | 510/510 |

Validated exit codes and completion markers for all 1,020 logs.
The nine-case ESP host suite passed, including 13 acquisition and
first-block faults and 325 consumer-quiescence checks. Legacy DMA
configuration and all 15 Windows display/shutdown scenarios passed.
Run `python tools/test_esp32_amy.py` for the suite or append
`pair main-restart-failure` for one paired and one scripted case.

Both physical playback regressions passed on the accepted D2 Release
executable (Windows x86-64, dirty c9964ec5). The unchanged Release
six-voice probe recorded 34.73 ms mean and 51.25 ms maximum readback,
5,360 flushed pixels for the single edit and zero of 358 render calls
over 5.805 ms. These are host observations only.

The [incident procedure](TECHNICAL_DEBT.md#capture-on-recurrence)
captured the pinned compiler version (exit 0) and stderr for an
intentionally missing input (exit 1). No compiler crash was simulated
or resolved. The original reproducibility evidence remains intact.
New local evidence is in `tulip/esp32s3/build/stability-001b/` including
repeat.py, repeat.log, individual trial outputs, suite logs and the
isolated negative control. No build or flash of R11 firmware in 001B.

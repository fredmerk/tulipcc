# WINDOWS-AUDIO-001

Windows x86-64, 0.0.0-dev, clean Debug and Release builds at b8bb5e7f2105
from 748d6152. AMY a3bd14b6 remains pinned. Subsequent changes strengthen
test assertions and the held-chord stimulus and document results only.
The negative control reused existing Release objects at e74cfc10dcc7.
Only documentation changed through 748d6152. The archived RC2 is untouched.

## Evidence and failure mechanism

The [RC2 incident](RELEASE_RC2_001_RESULTS.md#audio-interruption-before-timed-play)
ended with code 3. The local play.err confirms exhaustion of 16 blocks
of 2,048 deltas. Live was opened and closed during the incident. Neither
exclusive access nor driver callback timing was recorded.

The Windows control owner can keep accepting MIDI independently of playback.
In pinned [amy.c](../amy/src/amy.c), add_delta_to_queue walks the ordered
queue on insertion. With the audio clock frozen, equal-time events collect,
insertions become increasingly expensive and flush_due_deltas no longer
returns entries to the pool. Allocation beyond 32,768 aborts. The comparison
below establishes a sufficient mechanism for the observed failure. The
original CPU spike cannot be attributed to a specific function from its log.

The Windows-only glue arms a 500 ms deadline after device start. Completed
blocks renew it even during musical silence. Before control batches the
owner checks progress and reads queue depth under the existing AMY lock.
At 4,096 pending deltas (one eighth of capacity) or expiry, failure latches.
A batch may overshoot the threshold. The deadline covers light traffic,
the queue check covers bursts. Detection also depends on owner wake time.
A returning callback checks expiry before reading the ring, and checks
again after rendering a block. A failed session outputs silence. The
existing panic, MIDI quiescence, storage drain and teardown paths handle
shutdown, including retention on unconfirmed cleanup. The UI requests an
error dialog after cleanup and exits 1. Restart manually. No second device,
pool growth, new thread, NOJU change or upstream AMY change.

## Injection results

The [runner](../tools/test_windows_audio_loss.py) links native objects and
compiles the staged callback in the test translation unit at -O1. It wraps
device lifetime, the RX wait and the dialog. Each child uses the actual
Windows owner and MIDI route, 160 warm-up blocks, then 32 messages per
step with notes and sustain, requesting 5 ms sleeps. Callback cadence is
injected synchronously. Each callback normally renders one block.
The negative control requests quit at 30,000 pending to avoid an abort.

| Release run | MIDI messages | Calls / blocks | Added / rendered deltas | Peak pending | Pool slots | Elapsed ms | CPU ms | Private bytes |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Before normal |8192|256 / 256|101888 / 101888|398|2048|1484|453|62963712|
| After normal |8192|256 / 256|101888 / 101888|398|2048|1516|375|55828480|
| Before every eighth step |8192|32 / 32|101888 / 101888|3184|4096|1609|578|55832576|
| After every eighth step |8192|32 / 32|101888 / 101888|3184|4096|1672|703|55861248|
| Before return after 40 steps |8192|216 / 216|101888 / 101888|16318|16384|1625|609|56139776|
| After scheduled return |352|0 / 0|4378 / 0|4378|6144|110|265|55578624|
| Before loss |2432|0 / 0|30248 / 0|30248|30720|984|828|56451072|
| After loss |352|0 / 0|4378 / 0|4378|6144|63|265|55414784|

Elapsed starts after warm-up and ends at the sampled report. CPU is
cumulative process time including startup. Memory is a snapshot. Scheduling
varies, so these are observations, not throughput or leak benchmarks.
Before loss left 472 slots free in allocated blocks and 2,520 to the hard
ceiling. After loss, panic discarded all 4,378 queued deltas and all 6,144
slots were free. The scheduled return never reached step 41. A separate
late callback probe during shutdown verified zero samples and no new block.
Short delays below both limits remain normal buffered playback.

## Targeted checks

After Build-Desktop.ps1 for each configuration, run from the checkout root
with the documented toolchain. For a negative control use the two harness
files against pre-fix objects with the additional --baseline flag.

```powershell
python -B tools/test_windows_audio_loss.py debug
python -B tools/test_windows_audio_loss.py release
python -B tools/test_windows_miniaudio_lifecycle.py
python -B tools/test_windows_display_shutdown.py
python -B tools/test_noju_controls.py release
```

- Both configurations passed ten child runs each including a fresh normal
  process after failures, quiet rendering, user close during loss, and a
  callback delayed 600 ms with a held chord and pedal. All final queues
  were empty. Release stopped low traffic at 500 ms and idle loss at 531 ms.
  The error path requested a dialog and exited 1. User close exited 0.
- Miniaudio startup, partial failure, stop and restart passed. All 20 Debug
  shutdown scenarios passed including retained resources and storage stalls.
  Linked Windows NOJU and WinMM regressions passed for Release and again with
  MODULA_WINDOWS_TEST_OBJECTS=debug/tulip/obj in a separate process using the
  release selector to omit embedded fixtures.
- Local logs reside under .idf/windows-audio-001 (before.log, final-windows_audio_loss
  debug.log and release counterpart, build and regression logs).

The injected failure is contained. [Fred accepted the residual risk](https://github.com/fredmerk/tulipcc/issues/40#issuecomment-8259958116) and lifted the blocker. Reopen on recurrence.
A driver that keeps rendering to an inaudible destination cannot be detected
this way. The bench does not exercise real driver concurrency or verify a
visible dialog on the Discrete 4 setup. No additional physical trial was requested. Reuse RC2 Full and both accepted play
sessions only within their original scope. No new Full or R11 activity.

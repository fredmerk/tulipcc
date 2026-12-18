# M2-001C Event-driven Windows MIDI RX

## Implementation

The WinMM input session owns one manual-reset RX event. The producer signals
it under the RX queue lock on the empty-to-pending transition. Queue overflow
retains the signaled state because the ring is already full. Worker wait
failure publishes the loss flag and signals the event, including when the
ring is empty. The consumer resets the event under that same lock after the
last message is removed or the loss backlog is discarded. A new enqueue
after reset therefore signals again.

The native audio-control thread waits on shutdown first and RX second using
`WaitForMultipleObjects`. Each RX wake drains up to 64 results. A remaining
backlog keeps the event signaled for the next wait, which checks shutdown
before servicing it. The existing stop flag is also checked before and after
the wait. The 250 ms timeout only checks for failed event signaling and the
shutdown flag. On RX wake, the consumer waits for the short exclusive RX
queue lock, including when an enqueue is still publishing work.

The event is created before the worker starts when input is selected, and
closed after the control thread and worker have joined. Startup event creation
failure follows the existing session cleanup path. SetEvent or ResetEvent
failure latches the Win32 error and disables RX. The control wait reports
failure (on the next wake or timeout), releases notes and requests normal
shutdown with an audio failure status. The worker wait failure path still
publishes loss for the existing note-release recovery. The 256-entry rings,
32-message worker batches, TX scheduling and native shutdown ordering are
preserved. No render callback changes were made.

### Final synchronization decision

A repository-wide caller review found a single production RX consumer.
`run_native_audio` calls `tulip_win_midi_drain`, which calls `win_midi_receive`
and `pop(&rx, ...)`. The other callers are queue harness operations, with one
consumer at a time. The native audio-control thread is a distinct execution
context from the render callback and can wait for the RX queue lock. The
worker's RX lock scope contains queue copies, counters and the event signal.
The consumer's lock scope contains the dequeue or loss discard and event
reset. Both critical sections release the queue lock before returning.
`midi_worker_wait_failed` likewise releases the lock before reporting the error.
Shutdown joins the control thread and worker before clearing the queues and
closing the RX event.

The final `pop` uses `AcquireSRWLockExclusive` for RX and retains
`TryAcquireSRWLockExclusive` for TX. TX enqueue also retains its try-lock.
There is no nested RX/TX or AMY lock acquisition within the queue critical
sections. `tulip_win_midi_drain` routes messages and releases held notes only
after dequeue returns. The worker calls `midiOutShortMsg` only after TX
dequeue returns, and its WinMM open/start/stop/reset/close calls occur outside
the queue locks. The render-side MIDI output hook continues to call the
nonblocking TX send path.

The initial RX try-lock could return EMPTY on contention, immediately
re-entering the wait with a signaled event and spinning. The final blocking
acquisition removes that path. The focused regression holds the RX lock
from a different thread while a 65-message backlog is signaled, verifies that
the consumer remains blocked and the queue and event are intact, then
releases the lock and verifies a 64-message drain followed by the remaining
message. A separate TX test holds the TX lock and verifies that both send
and dequeue finish while it remains held, that the rejected send is counted,
and that the queued message is preserved.

## Build identity and methodology

- Measurement date 2026-12-18.
- Modula `0.0.0-dev`, Git `d010fb69e5fc6112ef6caaa45d8045d057da9fe8`, dirty worktree including pre-existing `.vscode/settings.json`.
- Native target `windows-x86_64`, Debug (`-O0 -g`) and Release (`-Os -DNDEBUG`), workspace w64devkit 2.4.0 / GCC 15.2.0, AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.
- Initial event-driven harness GCC 15.2.0 (`-O0`), with `WIN_MIDI_BASELINE` for timing only. SHA-256 `1889fe8774da157b181b70a1e790b968eba01fbbfc3d9486b7d3b12250b109af`.
- Final blocking-RX harness, same compiler and flags. SHA-256 `95665d38e3a2967d3e59736bda44a5299480aa84fbbeb17a0083df8faaedc842`.

The workloads, elapsed-time cutoff, sample boundaries, percentile calculation,
queue counters and process CPU accounting follow [M2-001B](M2_001B_RESULTS.md).
Approximately three seconds of traffic per case, then the same 150 ms drain
period (plus the final Note Off and second drain for real-device TX). Normal
traffic offers one Note On, CC or Note Off per 20 ms Sleep iteration. Bursts
alternate 128 and 320 messages per 300 ms Sleep iteration. Timer settings
are unchanged. The harness uses the actual session start and stop, worker,
`win_midi_wait_rx` and `tulip_win_midi_drain` used by production. MIDI routing
and note release are test stubs, without AMY. Synthetic input is posted to
the actual worker message queue, with stub input/output driver boundaries.
Real-device runs open the KeyStep 32 input 0 and output 1 and generate TX only.

Control wake counts include RX wake-ups and 250 ms failure-check timeouts,
excluding stop wakes. CPU is the harness process's percentage of one logical
CPU. All timestamp collection remains disabled in ordinary builds.

## Final synthetic measurements (blocking RX)

The same three synthetic workloads were repeated after the synchronization
change. The original polling and initial event-driven runs are retained below
for comparison. Each value comes from one observed run.

| Condition | Seconds | Offered/direction | Worker wakes (per second) | Control wakes (per second) | Failure-check timeouts | CPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Idle | 3.157 | 0 | 202 (63.98) | 12 (3.80) | 12 | 0.49% |
| Normal | 3.168 | 92 | 297 (93.76) | 92 (29.04) | 0 | 0.00% |
| Burst | 3.266 | 2240 | 298 (91.25) | 1384 (423.81) | 10 | 0.48% |

| Condition | RX accepted | RX high water | RX rejected | RX recovery discarded | RX samples | RX median / p95 / max (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Idle | 0 | 0 | 0 | 0 | 0 | N/A |
| Normal | 92 | 1 | 0 | 0 | 92 | 0.012 / 0.039 / 0.077 |
| Burst | 2240 | 80 | 0 | 0 | 2240 | 0.004 / 0.048 / 0.122 |

| Condition | TX accepted | TX high water | TX rejected | TX samples | Mock TX median / p95 / max (ms) |
| --- | ---: | ---: | ---: | ---: | --- |
| Idle | 0 | 0 | 0 | 0 | N/A |
| Normal | 92 | 1 | 0 | 92 | 0.053 / 0.183 / 0.283 |
| Burst | 2221 | 256 | 19 | 2221 | 0.801 / 1.600 / 46.876 |

All three final runs had zero outstanding records and zero driver errors.
The observed burst RX p95 decreased from 0.129 ms with the initial event
implementation to 0.048 ms with blocking acquisition. Maximum decreased
from 0.299 to 0.122 ms and high water from 139 to 80, with no RX drops in
either event-driven run. Idle control wakes remained about four per second
and normal control wakes were 29.04/s. The final burst control rate was
423.81/s versus 389.72/s initially. Wake count also reflects how frequently
the consumer empties the queue between messages and receives a new signal.
With one consumer and the blocking lock, each normal RX wake can consume
pending work even if the producer is still holding the lock. The former
contention-driven EMPTY retries are removed by the synchronization change,
independently of the aggregate wake rate. The final TX burst had 19 drops
versus five initially, and higher observed maximum latency. TX scheduling
and lock behavior are unchanged, and these short concurrent workloads are
sensitive to producer/consumer interleaving. CPU accounting remains coarse.

These final measurements are synthetic. Physical-device and Release results
below describe the initial event implementation, before the blocking-RX
refinement. The requested final revalidation covers the synthetic harness
and native Debug configuration.

## Initial event-driven measurements (RX try-lock)

Before values from M2-001B, after values from the M2-001C runs. Values are
individual observed runs rather than repeat averages.

### Synthetic RX and TX

| Condition | Seconds before / after | Offered per direction before / after | Worker wakes/s before / after | Control wakes/s before / after | CPU before / after |
| --- | --- | --- | --- | --- | --- |
| Idle | 3.161 / 3.166 | 0 / 0 | 69.28 / 65.69 | 69.60 / 3.79 | 0.00% / 0.00% |
| Normal | 3.168 / 3.167 | 92 / 90 | 93.13 / 90.94 | 64.72 / 32.53 | 0.00% / 0.99% |
| Burst | 3.299 / 3.300 | 2240 / 2240 | 90.63 / 88.49 | 65.17 / 389.72 | 0.00% / 0.47% |

After wake totals (worker/control/failure-check timeouts) were idle
208/12/12, normal 288/103/0 and burst 292/1286/10.

| Condition | RX accepted before / after | RX high water before / after | RX rejected before / after | RX recovery discarded before / after | RX samples before / after |
| --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Normal | 92 / 90 | 1 / 1 | 0 / 0 | 0 / 0 | 92 / 90 |
| Burst | 1984 / 2240 | 256 / 139 | 256 / 0 | 1024 / 0 | 960 / 2240 |

| Condition | RX median (ms) before / after | RX p95 (ms) before / after | RX max (ms) before / after |
| --- | --- | --- | --- |
| Idle | N/A | N/A | N/A |
| Normal | 16.482 / 0.013 | 17.488 / 0.037 | 18.047 / 0.105 |
| Burst | 18.045 / 0.006 | 51.821 / 0.129 | 51.867 / 0.299 |

For completeness, mock TX before/after measurements follow.

| Condition | High water | Rejected | Samples | Median / p95 / max (ms) before | Median / p95 / max (ms) after |
| --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 | 0 / 0 | 0 / 0 | N/A | N/A |
| Normal | 1 / 1 | 0 / 0 | 92 / 90 | 0.049 / 0.147 / 0.304 | 0.067 / 0.196 / 16.558 |
| Burst | 172 / 183 | 0 / 5 | 2240 / 2235 | 0.354 / 0.838 / 1.308 | 0.529 / 1.096 / 1.340 |

### Real WinMM ports, generated TX

| Condition | Seconds before / after | TX offered before / after | Worker wakes/s before / after | Control wakes/s before / after | CPU before / after |
| --- | --- | --- | --- | --- | --- |
| Idle | 3.181 / 3.168 | 0 / 0 | 63.82 / 64.40 | 63.51 / 3.79 | 1.47% / 0.00% |
| Normal TX | 3.333 / 3.333 | 92 / 91 | 65.40 / 66.01 | 65.10 / 3.90 | 0.94% / 0.00% |
| Burst TX | 3.383 / 3.401 | 2241 / 2241 | 64.74 / 64.39 | 66.22 / 3.82 | 1.85% / 0.92% |

After wake totals (worker/control/failure-check timeouts) were idle
204/12/12, normal 220/13/13 and burst 219/13/13.

| Condition | TX high water | TX rejected | Driver submissions | TX median / p95 / max (ms) before | TX median / p95 / max (ms) after |
| --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 | 0 / 0 | 0 / 0 | N/A | N/A |
| Normal TX | 1 / 1 | 0 / 0 | 92 / 91 | 0.098 / 16.682 / 17.238 | 16.044 / 17.870 / 18.114 |
| Burst TX | 256 / 256 | 319 / 320 | 1922 / 1921 | 52.251 / 131.696 / 141.066 | 53.051 / 134.437 / 138.517 |

All six after runs ended with zero outstanding records and zero WinMM
errors. Real RX counts and high water were zero in both sets of runs, since
no physical input arrived. Real RX latency is unavailable.

## Initial measurement interpretation and limitations

Idle RX control wake rate decreased by approximately 95%, with the remaining
wakes due to the bounded failure-check timeout. Normal synthetic RX median,
p95 and maximum were substantially lower. The burst workload consumed all
2240 messages after the change, compared with 960 before. The earlier burst
latencies only represent messages that survived overflow recovery. The new
burst control wake rate was higher due to immediate event-driven drains and
try-lock retries. Worker wake rates remained similar because TX polling is
unchanged. Short CPU samples are coarse and vary between runs, so the results
do not establish a CPU savings figure.

These samples measure queue delivery, with stub AMY routing. Real WinMM
measurements cover port opening, idle and driver submission of generated TX.
No physical input playing, MIDI-to-audio latency, render deadlines or
worst-case scheduling guarantees are established. No timer-resolution or
dependency changes were needed.

## Initial validation and reproduction commands

From the repository root:

```powershell
$env:PATH = "$PWD\.idf\host\w64devkit\bin;$env:PATH"
New-Item -ItemType Directory -Force .idf/m2-001c | Out-Null
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c -o .idf/m2-001c/test_win_midi.exe -lwinmm -luser32
& .idf/m2-001c/test_win_midi.exe
gcc -std=c11 -Wall -Wextra -Werror -DWIN_MIDI_BASELINE tools/test_win_midi.c -o .idf/m2-001c/baseline.exe -lwinmm -luser32
& .idf/m2-001c/baseline.exe --baseline
# Enumerate ports before selecting the real device indices.
& tulip/windows/build-standard/native/tulip.exe --midi-list
& .idf/m2-001c/baseline.exe --baseline-device 0 1
$env:M0_PLAYBACK_DEVICE = '2'
$env:M0_CAPTURE_DEVICE = '0'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
python tools/test_windows.py -v
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
python tools/test_windows.py -v
git diff --check
```

Queue regression passed three consecutive executions, including first enqueue,
reset under concurrent worker publication, a 65-message backlog, producer
and consumer lock contention, FIFO, overflow and release callback, idle and
traffic shutdown, shutdown flag fallback, worker wait failure, SetEvent and
ResetEvent failures and repeated start/stop. Release callback and route stubs
exercise the same production drain loop. The deliberate worker wait failure
logs Win32 error 6.

| Validation | Result |
| --- | --- |
| Windows MIDI queue regression | Passed 3/3 runs, compiled with `-Wall -Wextra -Werror`. |
| Synthetic and real WinMM measurements | All six cases completed. |
| Native Windows Debug build | Passed using `.vscode/Build-Desktop.ps1`. |
| Native Windows Release build | Passed using `.vscode/Build-Desktop.ps1 -Configuration Release`. |
| Debug native smoke | 7/7 passed in 9.478 s. |
| Release native smoke | 7/7 passed in 9.375 s. |
| Native Release idle with both physical MIDI ports | Passed. Started with `--midi-in 0 --midi-out 1`, observed readiness, waited one second, posted WM_CLOSE and exited with status 0. Zero input/output drops and driver errors. |
| `git diff --check` | Passed. |

Smoke tests and the additional native idle check used local device access,
playback index 2 (USB_AUDIO_6950 speakers) and capture index 0 (Discrete 4
Recording 1/2). Both builds reported the version, Git revision, dirty state
and target recorded above. Executable SHA-256 values:

| Configuration | SHA-256 |
| --- | --- |
| Debug | `a1936d9a1302e2fc969d764f144e7cc600957bbf82770715a7eeb6643d100b63` |
| Release | `b55b1174906be11c408bd53fef0683b63b7ca7051622b2f76609fa0abc3ce75c` |

Local evidence is under `.idf/m2-001c/` (`queue-final.log`, `baseline.log`,
`device.log`, `debug-build.log`, `release-build.log`, `debug-smoke.log`,
`release-smoke.log`, `native-idle.log`).

## Final blocking-RX validation

| Check | Result |
| --- | --- |
| Windows MIDI queue regression | Passed 3/3 consecutive runs, with updated RX contention and TX try-lock tests, compiled with `-Wall -Wextra -Werror`. |
| Synthetic baseline | All three cases completed with the same workloads and timing methodology. |
| Native Windows Debug build | Passed via `.vscode/Build-Desktop.ps1`. |
| Native Windows Debug smoke | 7/7 passed in 9.106 s with the same local audio devices (playback 2, capture 0). |
| `git diff --check` | Passed. |

Final Debug executable reports Modula `0.0.0-dev`, revision
`d010fb69e5fc6112ef6caaa45d8045d057da9fe8`, `dirty=true`, target
`windows-x86_64`, configuration `Debug`. SHA-256
`2f4219394beba8cf6d28540c91de5cd72723f644d101af0b2437936accd50c91`.
The Release build and real-device checks remain recorded as initial results.

Repeat the final checks from the repository root with the workspace toolchain:

```powershell
$env:PATH = "$PWD\.idf\host\w64devkit\bin;$env:PATH"
New-Item -ItemType Directory -Force .idf/m2-001c | Out-Null
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c -o .idf/m2-001c/test_win_midi_rx_blocking.exe -lwinmm -luser32
& .idf/m2-001c/test_win_midi_rx_blocking.exe
gcc -std=c11 -Wall -Wextra -Werror -DWIN_MIDI_BASELINE tools/test_win_midi.c -o .idf/m2-001c/baseline_rx_blocking.exe -lwinmm -luser32
& .idf/m2-001c/baseline_rx_blocking.exe --baseline
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
$env:M0_PLAYBACK_DEVICE = '2'
$env:M0_CAPTURE_DEVICE = '0'
python tools/test_windows.py -v
git diff --check
```

The final logs are retained separately under `.idf/m2-001c/`
(`queue-rx-blocking.log`, `baseline-rx-blocking.log`,
`debug-rx-blocking-build.log`, `debug-rx-blocking-smoke.log`). The initial
logs and harness executables are preserved.

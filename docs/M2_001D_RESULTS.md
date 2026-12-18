# M2-001D Event-driven Windows MIDI TX

## Implementation and synchronization

The selected WinMM output session owns a manual-reset TX work event. A TX
producer uses the existing try-lock and fixed ring copy, then signals the
event under the queue lock only on an empty-to-nonempty transition. The
worker waits on the stop event first, the TX event second and WinMM messages
through `MsgWaitForMultipleObjectsEx`. Each work wake services up to 32 RX
driver messages followed by up to 32 TX records, regardless of which work
source woke the worker. An RX message queue or TX ring with backlog remains
eligible for the next wait. Shutdown has priority at the wait boundary.

The WinMM worker is the sole production TX consumer. It can wait for the
short queue lock, just as the native audio-control RX consumer does in
[M2-001C](M2_001C_RESULTS.md). TX producers may run from AMY control or render
contexts and retain try-lock acquisition, returning immediately on producer
contention or a full ring. No AMY operation or WinMM driver call runs under
either queue lock. The TX consumer resets its event under the queue lock
after removing the last record. The producer and consumer therefore cannot
race an empty transition against event reset. The finalized RX event, lock,
64-message control batch and overflow recovery are preserved.

`SetEvent` is the additional operating-system call on an accepted first TX
record. It is performed under the existing producer try-lock to make the
publication atomic with the consumer reset. It can incur scheduling cost.
The producer path adds no blocking queue acquisition, allocation or logging.
The worker's previous 2 ms routine TX polling is replaced by a 250 ms
failure-check timeout. Input-only worker sessions retain the 100 ms stop
fallback. Timeout wakes check the state and latched errors, with delivery
driven by the work events and Windows messages.

If TX event signaling fails, the producer rolls back the first enqueue and
returns failure, counted once by the existing output-drop accounting. If
reset fails, the already-dequeued message can be submitted. In either case
the notification error is latched, the output direction is disabled and
the driver-error counter increments. The worker detects the error on its
next work wake or bounded timeout, reports it outside the producer path,
disables the session and publishes RX loss if input was active. This reuses
the M2-001C worker-failure recovery. Pending accepted records on worker
failure or shutdown are discarded at session teardown as before. Rejected
enqueue counts retain their existing meaning.

The TX event is created before the worker starts and closed after the worker
joins and the TX queue is cleared. Clearing under the queue lock synchronizes
with any in-flight producer critical section after the running flag has
been cleared. The existing ownership contract also requires old-session
producers to be quiesced before switching ports. Startup allocation failure
uses the session cleanup path. The 256-slot rings, worker and control batch
limits, thread counts and timer resolution are unchanged.

## Build identity and method

- Measurement date 2026-12-18.
- Modula `0.0.0-dev`, Git `5731f0bf9dc7c2d5f4a8ca47b4540df24c78116d`, dirty worktree including pre-existing `.vscode/settings.json`.
- Native target `windows-x86_64`, workspace w64devkit 2.4.0 / GCC 15.2.0, AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.
- Harness compiled with GCC 15.2.0 (`-O0`), `-Wall -Wextra -Werror`, `WIN_MIDI_BASELINE` for measurements only.
- Measurement harness SHA-256 `990990145697dbfcc170d56ac2e57fb49b987fe7eb232622da7c1b8e1f727ed1`. Polling-cost comparison harness SHA-256 `528a1a1634d87acbea2cb42472b561fdc1dcf77e121935e0022fe25544c876b1`.

The measurements follow [M2-001B](M2_001B_RESULTS.md) and the final synthetic
blocking-RX measurements from [M2-001C](M2_001C_RESULTS.md). The real-device
M2-001C measurements preceded its final blocking-RX refinement. Each case
offers traffic for about three seconds, with a 150 ms drain period. Device
TX cases enqueue a final Note Off and drain for another 150 ms. Normal
traffic offers Note On, CC and Note Off at 20 ms Sleep intervals. Bursts
alternate 128 and 320 messages at 300 ms Sleep intervals. Synthetic RX is
posted to the actual worker's message queue, and TX uses the actual
`win_midi_send` with a no-op output driver. The device cases use the same
Arturia KeyStep 32 input 0 and output 1, generating TX traffic only.

The control stand-in uses the production RX wait and drain protocol with AMY
route/release stubs. QPC observes enqueue-to-dequeue for RX and enqueue to
immediately before `midiOutShortMsg` for TX. Percentiles use the same median
and nearest-rank p95 definition as M2-001B. Worker and control wake rates
include failure-check timeouts and exclude stop wakes. CPU is process kernel
plus user time as a percentage of one logical CPU. Short runs, timer
granularity and concurrent scheduling affect counts and measurements.

Producer timing uses QPC around the entire `win_midi_send` call from the
harness producer, classified by successful empty transition, successful
backlog enqueue or rejection. A second sample measures SetEvent within the
signal path. Buffers are fixed and bounded. Instrumentation compiles out of
ordinary builds. To compare producer cost against the old polling path,
the committed M2-001C source and harness were copied into
`.idf/m2-001d/polling-cost/`, with only test-harness QPC timing around
`win_midi_send` added. The old worker source is preserved verbatim. It ran
the same six cases separately. Results below use the published M2-001B and C
latency/wake metrics and the additional C run for producer cost comparison.

## Measurements

### Synthetic workload comparison

Each cell below lists M2-001B polling / M2-001C final RX / M2-001D final TX.

| Condition | Seconds | Offered/direction | Worker wakes/s | Control wakes/s | CPU |
| --- | --- | --- | --- | --- | --- |
| Idle | 3.161 / 3.157 / 3.177 | 0 / 0 / 0 | 69.28 / 63.98 / 3.78 | 69.60 / 3.80 / 3.78 | 0.00 / 0.49 / 0.49% |
| Normal | 3.168 / 3.168 / 3.183 | 92 / 92 / 94 | 93.13 / 93.76 / 29.53 | 64.72 / 29.04 / 29.53 | 0.00 / 0.00 / 0.00% |
| Burst | 3.299 / 3.266 / 3.282 | 2240 / 2240 / 2240 | 90.63 / 91.25 / 48.74 | 65.17 / 423.81 / 326.28 | 0.00 / 0.48 / 1.43% |

M2-001D worker/control wake totals and worker/control failure-check timeouts
were idle 12/12 and 12/12, normal 94/94 and 0/0, burst 160/1071 and 10/10.

| Condition | RX accepted | RX high water | RX rejected | RX recovery discarded | RX samples |
| --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |
| Normal | 92 / 92 / 94 | 1 / 1 / 1 | 0 / 0 / 0 | 0 / 0 / 0 | 92 / 92 / 94 |
| Burst | 1984 / 2240 / 2240 | 256 / 80 / 57 | 256 / 0 / 0 | 1024 / 0 / 0 | 960 / 2240 / 2240 |

| Condition | RX median (ms) | RX p95 (ms) | RX max (ms) |
| --- | --- | --- | --- |
| Idle | N/A | N/A | N/A |
| Normal | 16.482 / 0.012 / 0.013 | 17.488 / 0.039 / 0.041 | 18.047 / 0.077 / 0.080 |
| Burst | 18.045 / 0.004 / 0.005 | 51.821 / 0.048 / 0.074 | 51.867 / 0.122 / 0.131 |

| Condition | TX accepted / samples | TX high water | TX rejected | TX median (ms) | TX p95 (ms) | TX max (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | N/A | N/A | N/A |
| Normal | 92 / 92 / 94 | 1 / 1 / 1 | 0 / 0 / 0 | 0.049 / 0.053 / 0.066 | 0.147 / 0.183 / 0.226 | 0.304 / 0.283 / 0.300 |
| Burst | 2240 / 2221 / 2233 | 172 / 256 / 206 | 0 / 19 / 7 | 0.354 / 0.801 / 0.415 | 0.838 / 1.600 / 1.376 | 1.308 / 46.876 / 1.741 |

### Real WinMM ports, generated TX

Each cell lists M2-001B / M2-001C initial real-device run / M2-001D.

| Condition | Seconds | TX offered | Worker wakes/s | Control wakes/s | CPU |
| --- | --- | --- | --- | --- | --- |
| Idle | 3.181 / 3.168 / 3.181 | 0 / 0 / 0 | 63.82 / 64.40 / 4.09 | 63.51 / 3.79 / 3.77 | 1.47 / 0.00 / 0.00% |
| Normal TX | 3.333 / 3.333 / 3.316 | 92 / 91 / 91 | 65.40 / 66.01 / 27.74 | 65.10 / 3.90 / 3.62 | 0.94 / 0.00 / 0.47% |
| Burst TX | 3.383 / 3.401 / 3.418 | 2241 / 2241 / 2241 | 64.74 / 64.39 / 21.65 | 66.22 / 3.82 / 3.80 | 1.85 / 0.92 / 1.37% |

M2-001D worker/control wake totals and failure-check timeouts were idle
13/12 and 12/12, normal 92/12 and 0/12, burst 74/13 and 10/13.

| Condition | TX high water | TX rejected | Driver submissions | TX median (ms) | TX p95 (ms) | TX max (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| Idle | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | N/A | N/A | N/A |
| Normal TX | 1 / 1 / 1 | 0 / 0 / 0 | 92 / 91 / 91 | 0.098 / 16.044 / 0.065 | 16.682 / 17.870 / 0.176 | 17.238 / 18.114 / 0.240 |
| Burst TX | 256 / 256 / 256 | 319 / 320 / 319 | 1922 / 1921 / 1922 | 52.251 / 53.051 / 14.114 | 131.696 / 134.437 / 33.027 | 141.066 / 138.517 / 39.427 |

No physical RX messages arrived in the device cases. RX high water, drops
and sample counts were zero. All six new runs ended with zero outstanding
records and zero driver errors. Driver acceptance measures submission to
WinMM, and physical MIDI delivery and MIDI-to-audio latency remain unmeasured.

### TX producer cost

The values below are sample count and median/p95/max in microseconds.
Polling values come from the additional instrumented M2-001C run. Event
values are from the M2-001D workloads above. Idle generates no producer
calls. Polling accepts have no notification cost.

| Condition | Polling accepted count | Polling accepted median/p95/max | Event first-message count | Event first-message median/p95/max | Event backlog count | Event backlog median/p95/max |
| --- | ---: | --- | ---: | --- | ---: | --- |
| Synthetic normal | 92 | 0.800 / 1.600 / 14.300 | 94 | 2.800 / 5.300 / 33.600 | 0 | N/A |
| Synthetic burst | 2238 | 0.200 / 0.500 / 37.400 | 51 | 10.400 / 12.000 / 13.200 | 2182 | 0.100 / 0.400 / 2.300 |
| Device normal | 97 | 1.300 / 3.500 / 6.000 | 91 | 7.600 / 37.200 / 222.700 | 0 | N/A |
| Device burst | 1921 | 0.100 / 0.200 / 3.300 | 11 | 11.600 / 137.800 / 137.800 | 1911 | 0.100 / 0.200 / 11.500 |

| Condition | SetEvent samples | SetEvent median/p95/max (us) | Polling rejected count and median/p95/max (us) | Event rejected count and median/p95/max (us) |
| --- | ---: | --- | --- | --- |
| Synthetic normal | 94 | 1.700 / 3.400 / 32.100 | 0, N/A | 0, N/A |
| Synthetic burst | 51 | 5.600 / 6.000 / 6.600 | 2, 0.250 / 0.300 / 0.300 | 7, 0.200 / 0.400 / 0.400 |
| Device normal | 91 | 6.400 / 35.400 / 220.300 | 0, N/A | 0, N/A |
| Device burst | 11 | 9.400 / 136.100 / 136.100 | 320, 0.100 / 0.100 / 0.100 | 319, 0.100 / 0.100 / 11.400 |

## Interpretation and limitations

- Idle worker wakes fell from approximately 64/s to four/s, almost entirely
  failure-check timeout wakes. The RX control rate remains about four/s.
- Real device normal TX p95 fell from 17.870 ms to 0.176 ms and burst TX p95
  from 134.437 ms to 33.027 ms. The real device burst still filled the ring,
  with 319 rejections. Synthetic TX already benefited from RX message wakes
  in M2-001C, so its normal p95 changed only from 0.183 to 0.226 ms. Burst
  TX maximum fell from 46.876 to 1.741 ms in the synthetic comparison.
- Final synthetic RX had zero rejections and recovery discards, with burst
  high water decreasing from 80 to 57. Normal RX p95 changed from 0.039 to
  0.041 ms and burst p95 from 0.048 to 0.074 ms. Concurrent interleaving and
  added test timing influence the observed distribution. RX synchronization
  and the control wait protocol are unchanged.
- Signaling adds measurable cost on first-message sends. The largest
  observed SetEvent time was 220.300 us, with the complete producer call
  taking up to 222.700 us in the same device-normal case. Backlogged sends
  avoid SetEvent and retain the inexpensive try-lock/copy path. The signal
  measurements include QPC overhead, also inside the queue critical section.
  The producer is a harness caller of the same API used by the render hook.
  Actual render-callback scheduling, OS call latency under other load and
  audio deadline compliance remain unmeasured.
- CPU readings are coarse short-run observations. The samples do not
  establish a CPU savings figure or a worst-case real-time bound.

## Repeat and validate

From the repository root:

```powershell
$env:PATH = "$PWD\.idf\host\w64devkit\bin;$env:PATH"
New-Item -ItemType Directory -Force .idf/m2-001d | Out-Null
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c -o .idf/m2-001d/test_win_midi.exe -lwinmm -luser32
& .idf/m2-001d/test_win_midi.exe
gcc -std=c11 -Wall -Wextra -Werror -DWIN_MIDI_BASELINE tools/test_win_midi.c -o .idf/m2-001d/baseline.exe -lwinmm -luser32
& .idf/m2-001d/baseline.exe --baseline
& tulip/windows/build-standard/native/tulip.exe --midi-list
# Confirm real device names and indices before running.
& .idf/m2-001d/baseline.exe --baseline-device 0 1
# The retained comparison sources contain only the previous harness timing addition.
gcc -std=c11 -Wall -Wextra -Werror -DWIN_MIDI_BASELINE .idf/m2-001d/polling-cost/tools/test_win_midi.c -o .idf/m2-001d/polling-cost/baseline.exe -lwinmm -luser32
& .idf/m2-001d/polling-cost/baseline.exe --baseline
& .idf/m2-001d/polling-cost/baseline.exe --baseline-device 0 1
$env:M0_PLAYBACK_DEVICE = '2'
$env:M0_CAPTURE_DEVICE = '0'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
python tools/test_windows.py -v
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release
python tools/test_windows.py -v
git diff --check
```

The queue regression exercised the original codec, RX recovery, FIFO and
contention tests, direct TX first-message signaling and last-message reset,
two simultaneous TX producers, full and contended producer drops and a
blocking TX consumer. The worker tests gated a driver submission outside
the queue lock and queued 65 further TX messages plus 64 RX messages. At
the 33rd TX submission exactly 32 RX messages had been queued, proving the
worker serviced RX between TX batches. Both directions completed the
workload. Tests also held TX reset under lock while a producer attempted
enqueue, then verified that a later successful first enqueue woke the worker.
They covered active shutdown with one in-flight driver submission, idle
shutdown, SetEvent and ResetEvent failures, worker wait failure, a failed
stop signal with fallback, and clean session restart. The deliberate
notification/worker/stop failures logged Win32 error 6.

| Validation | Result |
| --- | --- |
| Windows MIDI queue regression | Passed three consecutive runs, compiled with `-Wall -Wextra -Werror`. |
| Synthetic and physical-port measurements | All six M2-001D cases and six polling-cost comparison cases completed. |
| Native Debug build | Passed using `.vscode/Build-Desktop.ps1`. |
| Native Release build | Passed using `.vscode/Build-Desktop.ps1 -Configuration Release`. |
| Debug native smoke | 7/7 passed in 9.084 s. |
| Release native smoke | 7/7 passed in 9.437 s. |
| Native Release idle with both MIDI ports enabled | Passed. Ran with `--midi-in 0 --midi-out 1`, observed readiness, waited one second and posted WM_CLOSE. Exit status 0, zero input/output drops and driver errors. |
| `git diff --check` | Passed. |

Smoke and idle checks used local device access, playback index 2
(USB_AUDIO_6950 speakers) and capture index 0 (Discrete 4 Recording 1/2).
Both native builds report the version, revision, dirty state and target above.
Executable SHA-256 values:

| Configuration | SHA-256 |
| --- | --- |
| Debug | `02c9fea732426a837281198da9718719fe676fbb2013e0f34f5f338380b1ab21` |
| Release | `860c6fa1dff3a8a2a1100aa533acabc1f237e380fd5bac3b75c2ef61d60d96c5` |

Local evidence is under `.idf/m2-001d/` (`queue.log`, `queue-repeat.log`,
`baseline.log`, `device.log`, `polling-cost-synthetic.log`,
`polling-cost-device.log`, `polling-cost/`, `debug-build.log`,
`release-build.log`, `debug-smoke.log`, `release-smoke.log`, `native-idle.log`).
The prior M2-001B and M2-001C evidence remains preserved.

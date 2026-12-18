# M2-001B Windows MIDI polling baseline

## Build identity

- Measurement date 2026-12-18.
- Modula `0.0.0-dev`, Git `7bdcde6f9088bcb28f90e18d4e7d059b3606ed3a`, dirty worktree (including the pre-existing `.vscode/settings.json`).
- Target `windows-x86_64`, native Debug (`-O0 -g`), workspace w64devkit 2.4.0 / GCC 15.2.0, AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.
- Harness compiled with GCC 15.2.0, default optimization (`-O0`), and `WIN_MIDI_BASELINE` for measurements only.

## Method

Based on the [execution model](architecture/EXECUTION_MODEL.md), the harness
uses the original WinMM worker, 256-slot RX/TX rings, 32-message worker
budgets and 2 ms TX polling timeout. A stand-in for the audio-control thread
waits for 2 ms and consumes at most 64 receive results each iteration, as in
the native control loop and bridge. The stand-in skips AMY routing and note
release operations. The harness has no audio or UI load.

`WIN_MIDI_BASELINE` enables a fixed timestamp per queued record and bounded
sample storage (8192 samples per direction). QueryPerformanceCounter measures
from the successful queue copy to RX dequeue, or to immediately before
`midiOutShortMsg` for TX. High-water marks and accepted counts are updated
under the existing queue locks. Samples are sorted after both threads have
joined. Median is the middle value or average of the two middle values.
P95 uses the nearest-rank method. Counts represent completed samples only.
RX overflow recovery discards are counted separately from rejected enqueues.
Outstanding counts represent accepted messages without a corresponding
sample or recovery discard at shutdown. All timing code is compiled out of
ordinary builds, and the render callback was untouched.

Each case offers traffic for approximately three seconds, with 150 ms to
drain the final batch. Real-device traffic cases then enqueue a final Note
Off and allow another 150 ms. Worker and stand-in control wake counts exclude
stop wakes and are divided by elapsed wall time including start, drain and
shutdown. Process CPU comes from `GetProcessTimes` (kernel plus user time),
as a percentage of one logical CPU. Short runs and coarse accounting limit
its precision. No timer-resolution changes are made.

The workloads use alternating Note On, CC and Note Off messages on channel 1.

| Condition | Offered pattern |
| --- | --- |
| Idle | Both queue directions active, no generated traffic |
| Normal | One message per direction per `Sleep(20)` iteration |
| Burst | Alternating 128 and 320 messages per direction, `Sleep(300)` between bursts |

The synthetic mode posts `MM_MIM_DATA` to the worker's Windows message queue
and calls `win_midi_send` from the harness producer. Its TX boundary is a
successful no-op driver stub. The real-device mode opens input 0 and output 1
(both Arturia KeyStep 32), sends the same generated TX traffic through WinMM,
and receives only actual driver messages. The host does not generate physical
input gestures or establish a MIDI loopback. Exact offered counts depend on
Windows scheduling and the elapsed-time cutoff.

Run from the repository root, with the documented workspace toolchain:

```powershell
$env:PATH = "$PWD\.idf\host\w64devkit\bin;$env:PATH"
New-Item -ItemType Directory -Force .idf/m2-001b | Out-Null
gcc -std=c11 -Wall -Wextra -Werror tools/test_win_midi.c -o .idf/m2-001b/test_win_midi.exe -lwinmm -luser32
& .idf/m2-001b/test_win_midi.exe
gcc -std=c11 -Wall -Wextra -Werror -DWIN_MIDI_BASELINE tools/test_win_midi.c -o .idf/m2-001b/baseline.exe -lwinmm -luser32
& .idf/m2-001b/baseline.exe --baseline
# Enumerate and select the connected MIDI devices first.
& tulip/windows/build-standard/native/tulip.exe --midi-list
& .idf/m2-001b/baseline.exe --baseline-device 0 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
$env:M0_PLAYBACK_DEVICE = '2'
$env:M0_CAPTURE_DEVICE = '0'
python tools/test_windows.py -v
git diff --check
```

## Measurements

These are individual short runs, with elapsed time and observed counts.

### Synthetic worker and control stand-in

| Condition | Seconds | Offered per direction | Worker wakes (per second) | Control wakes (per second) | CPU |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle | 3.161 | 0 | 219 (69.28) | 220 (69.60) | 0.00% |
| Normal | 3.168 | 92 | 295 (93.13) | 205 (64.72) | 0.00% |
| Burst | 3.299 | 2240 | 299 (90.63) | 215 (65.17) | 0.00% |

| Condition | RX accepted / high water / dropped / recovery discarded | RX samples | RX median / p95 / max (ms) | TX accepted / high water / dropped | TX samples | Mock TX median / p95 / max (ms) |
| --- | --- | ---: | --- | --- | ---: | --- |
| Idle | 0 / 0 / 0 / 0 | 0 | N/A | 0 / 0 / 0 | 0 | N/A |
| Normal | 92 / 1 / 0 / 0 | 92 | 16.482 / 17.488 / 18.047 | 92 / 1 / 0 | 92 | 0.049 / 0.147 / 0.304 |
| Burst | 1984 / 256 / 256 / 1024 | 960 | 18.045 / 51.821 / 51.867 | 2240 / 172 / 0 | 2240 | 0.354 / 0.838 / 1.308 |

### Real WinMM device ports, generated TX traffic

| Condition | Seconds | TX offered | Worker wakes (per second) | Control wakes (per second) | CPU |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle | 3.181 | 0 | 203 (63.82) | 202 (63.51) | 1.47% |
| Normal TX | 3.333 | 92 | 218 (65.40) | 217 (65.10) | 0.94% |
| Burst TX | 3.383 | 2241 | 219 (64.74) | 224 (66.22) | 1.85% |

| Condition | TX accepted / high water / dropped | Driver submissions | TX median / p95 / max (ms) |
| --- | --- | ---: | --- |
| Idle | 0 / 0 / 0 | 0 | N/A |
| Normal TX | 92 / 1 / 0 | 92 | 0.098 / 16.682 / 17.238 |
| Burst TX | 1922 / 256 / 319 | 1922 | 52.251 / 131.696 / 141.066 |

No physical RX messages arrived during these runs, so real-device RX
latency is unavailable and RX high water/drop counts were zero. All cases
ended with zero outstanding messages and zero driver errors. Every sampled
TX submission was accepted by the selected driver or stub.

## Interpretation and limits

- Idle produced roughly 63–70 worker and control wake-ups per second on this
  machine despite the configured 2 ms waits. This reflects the observed
  scheduling environment and timer granularity. Preserve the same settings
  for comparison after changing the notifications.
- The normal synthetic RX median was 16.482 ms. Burst RX reached the queue
  capacity and recovery discarded 1024 accepted messages, which have no
  latency samples. Observed percentiles describe the consumed subset.
- The real device burst reached the TX capacity with 319 drops and a maximum
  observed enqueue-to-driver-submission latency of 141.066 ms. Synthetic TX
  benefited from the RX thread messages waking the worker and the no-op
  submission boundary. The real-device run generated only TX traffic.
- The control wake rates describe a stand-in for the audio-control poll loop.
  AMY routing, render scheduling and the UI may affect rates and latency in
  the full application. No audio callback timing, device delivery timing or
  physical input-playing measurement was performed. CPU readings of 0.00%
  reflect coarse process accounting during short runs.
- These are observed samples, with no worst-case scheduling or deadline
  guarantee. Instrumentation adds QPC calls and fixed sample copies. Normal
  builds omit this code and retain the existing polling and synchronization.

## Validation

| Check | Result |
| --- | --- |
| Native Windows MIDI queue regression | Passed, including FIFO, concurrent producers, overflow recovery, shutdown and deliberately injected worker wait failure (error 6). |
| Synthetic baseline | All three cases completed. |
| Real WinMM device baseline | All three cases completed with KeyStep 32 ports. |
| Windows Debug build | Passed using `.vscode/Build-Desktop.ps1`. |
| Native Windows Debug smoke | 7/7 passed in 9.308 seconds against the final build with local device access, playback index 2 (USB_AUDIO_6950 speakers), capture index 0 (Discrete 4 Recording 1/2). Earlier device-access run passed 7/7 in 9.382 seconds. Initial sandbox run passed 5/7, with two playback initialization failures. |
| `git diff --check` | Passed. |

Raw measurement and validation logs are retained locally in `.idf/m2-001b/`
(`baseline.log`, `device.log`, `queue.log`, `build.log`, `build-final.log`,
`smoke.log`, `smoke-device.log`, `smoke-final.log`). Baseline executable SHA-256 is
`97024baeb7d30f6b74be2b02b5b799128f46221b8621151f4129692d0a556431`.
Final native Debug executable SHA-256 is
`9313c34f5781d1ef6b1ade842ed2da213441378a968d5aa3a9ca23a918674b90`.

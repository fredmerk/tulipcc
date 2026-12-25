# M2-001E Windows lifecycle

Baseline `a5f9afeda5f9bddde809747839989ef7d0e49418`. Validation used dirty `0.0.0-dev` Windows x86-64 builds. The operator accepted the baseline and the lifecycle correction after the two remaining Release playback tests passed.

## Ownership and deadlines

SDL events, LVGL and frame scheduling stay on the main thread. The Windows audio control owner starts AMY and activates Juno. It signals readiness only after both succeed. The main thread waits for the readiness event, owner exit or Windows messages, taking a pending quit before accepting readiness. A 100 ms startup check covers console cancellation, which may arrive without a window message. Other SDL input stays queued until normal UI processing.

The readiness budget is **5 seconds** from the start of the main-thread audio wait. This leaves margin over the observed backend initialization times and the 1.2-second injected startup delay. Quit, timeout or startup wait failure requests cooperative stop. An atomic startup transition prevents a worker that finishes after cancellation from publishing readiness. Quit during pending startup exits successfully after cleanup if no fatal error occurs. Startup timeout and synchronization or teardown failures produce a nonzero result.

Fatal audio status is recorded separately from the startup transition. Module corruption and failed rollback remain fatal even if cancellation has already won the readiness transition. Once recorded, a fatal result survives both cancellation and successful subsequent cleanup.

The stop budget is **5 seconds** after the cooperative request. It leaves margin over the existing two-second backend liveness wait and the finite stop checks used by the control owner. The main thread sets the stop flag before signaling the event, giving the owner a fallback if notification fails. A signaled Windows thread handle confirms that the control owner exited. Main closes its synchronization handles and proceeds to WinMM and display cleanup only after that acknowledgment. If the deadline expires, main reports a fatal result, continues pumping window messages without running LVGL and retains resources until the owner exits. The process can remain resident indefinitely if ownership cannot be confirmed. An owner that later exits permits normal cleanup with a nonzero result.

## Remaining risks

- The timing budgets cover the Windows audio control handshake. Synchronous device initialization and `ma_device_uninit` can delay acknowledgment indefinitely. The pinned Miniaudio glue also closes its liveness thread handle after a two-second wait without checking the result. A control-owner exit is no independent proof of that backend helper's exit. Backend cancellation and acknowledgment require separate work.
- Opt-in WinMM startup waits indefinitely for readiness or worker exit, before the audio startup budget begins. WinMM shutdown joins indefinitely after requesting stop. A blocking WinMM driver call can therefore still prevent responsive startup or process exit. WinMM changes are outside this correction.
- Frame pacing, audio buffering, thread priorities and MIDI queue capacities are preserved. The operator's Release run completes the M2-001E playback checks. Modula 1.0.0 still requires acceptance of Windows and ESP32-S3 R11, including the remaining Windows lifecycle prerequisites above and the existing R11 B3C, B4 and B5 gates.

## Focused validation

Run `python tools/test_windows_display_shutdown.py` after a Windows Debug build. The existing standalone SDL regression now covers successful startup and normal shutdown, delayed readiness, a real Win32 close while the audio backend is starting, late readiness after cancellation, startup timeout, missing owner acknowledgment at the stop deadline, stop notification failure and fatal texture-lock failure. Startup-close tests park the worker until it observes the main-thread stop request. The timeout case checks that teardown occurs only after the stalled owner returns. Invalid-device startup failure is exercised by the native Windows smoke suite.

Windows Debug and Release built successfully. All eight focused cases passed. The startup timeout case exited with status 1 after 5.14 seconds. The shutdown timeout case exited with status 1 after 6.25 seconds, after the injected stall released the owner. WinMM MIDI, module lifecycle and checked AMY core/Juno regressions passed. The native smoke suite passed five cases with two explicit skips for audio playback and UI interaction during playback. A fresh Release probe also failed to open the playback endpoint.

The fatal-status correction added three gated cases covering cancellation before module corruption, cancellation before a failed rollback, and fatal failure before cancellation. Before the correction, the first new case returned zero and failed the regression. After the correction, all 11 lifecycle cases passed on Windows Debug. Ordinary cancellation returned zero and all three new cases exited with status 1 after cleanup. WinMM MIDI, module lifecycle, checked AMY core/Juno and the five device-independent smoke cases passed again. Playback and UI interaction during playback remained unavailable.

The operator ran the two remaining cases on the existing Windows Release build with a usable audio endpoint. `test_midi_with_native_lvgl` and `test_mouse_controls_and_close_during_note` both passed in **7.940 seconds** total with zero skips. This covers scripted Juno playback, volume controls and clean shutdown during a held note.

## Before and after

Temporary Release link probes used the real SDL display, LVGL, AMY core and Juno. The idle, synthetic mouse input and active-note runs substituted the audio device calls. Each idle and interaction sample ran about 6.5 seconds, twice per revision. CPU is percentage of one logical core. UI latency is from SDL enqueue to the event handler returning. These samples characterize the observed session and exclude audio rendering and device deadlines.

| Measurement | Baseline | With correction |
| --- | --- | --- |
| Idle frame cadence | 28.09–28.15 FPS | 28.07–28.12 FPS |
| Idle frame sleep returns | 28.25–28.30/s | 28.22–28.27/s |
| Idle process CPU | 11.78–15.35% | 14.64–15.82% |
| Synthetic UI event handler latency | Median 17.55–17.59 ms, p95 33.57–33.60 ms, worst 41.35 ms | Median 17.55–18.08 ms, p95 33.07–33.61 ms, worst 46.65 ms |
| Normal idle quit to display teardown | 50.88–51.32 ms | 51.28–51.56 ms |
| Close during a Juno note, simulated device | 50.58 ms to teardown | 51.15 ms to teardown |
| Invalid-device startup failure, exit 1 | 539–654 ms, 77–114 main-thread `Sleep(1)` calls | 509–524 ms, zero main-thread `Sleep(1)` calls |
| Close during a 1.2-second injected startup stall | 1,387 ms from close post to exit, 637 main-thread `Sleep(1)` calls, one frame after readiness | 1,307–1,317 ms from post to exit, cooperative stop requested within 84–93 ms of post in three instrumented runs, zero main-thread `Sleep(1)` calls and zero frames |
| Injected stop notification failure, exit 1 | 117 ms from quit to teardown | 139 ms from quit to teardown |

Each interaction run handled every queued event. The cadence and UI latency samples support leaving frame scheduling unchanged. The small sample does not establish a CPU improvement. Cancellation is now observed while the worker is busy, and total exit time still includes the wait for the synchronous startup call to return.

# M2-001A execution model

## Integrated native paths (2026-12-27)

At 37ad1914 both supported targets start in C. [Windows main](../../tulip/windows/main.c) binds the store for normal playback and starts the native application. [R11 main](../../tulip/esp32s3/native_main.c) initializes the native platform, storage and UI. Audio is off by default. When enabled it binds the store before starting [the owner](../../tulip/esp32s3/native_audio.c). NOJU is the current static instrument. Host CPython is tooling only. See [current MIDI](#midi-and-instrument-lifecycle), [instrument ownership](#noju-arch-001-instrument-boundary-accepted), [storage](#preset-001-storage-and-selection-accepted) and [release dependencies](../../ROADMAP.md#release-dependencies).

## R11 runtime supervision candidate

[Runtime evidence](../R11_RUNTIME_001_RESULTS.md) covers main-task supervision with the existing notifications. UI errors latch independently of wake counts. Loss of the only approved controls takes priority over restart. The panel and touch consumers must confirm release before shared teardown. The supervised AMY overload callback requests backend stop and wakes main. The serialized owner performs checked core replacement, retains the accepted NOJU sound and drops stale notes and sustain. External MIDI, USB host and production audio activation remain gated.

## Historical M2-001A snapshot (2026-12-18)

Sections 1–5 below describe that revision and its proposals. “Today” and “pending” in those sections refer to that date. Later host and board results are indexed by the [roadmap](../../ROADMAP.md#milestone-history-and-supporting-evidence).

Source snapshot `8a8b32eafa0620a90ef8fe5867b3dc6a2a1f3f10`, VERSION `0.0.0-dev`,
AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`, MicroPython
`82e69df33e379bf491bea647e217d6d56c5b8090`. The snapshot recorded pre-existing MicroPython and VS Code changes.
At that point Windows x86-64 ran standalone C with one active Juno instrument.
TULIP4_R11 booted MicroPython, using the native AMY
engine and display/input drivers. The native ESP32-S3 module host was future
work.

**Evidence.** Sections 1-3 describe code and configured capacities. The
calculations are nominal time budgets, not measured latency or scheduling
guarantees. Section 4 and the follow-up tasks are proposals. No builds, tests or timing
measurements were performed. Prior evidence includes the [M1-004A architecture audit](../audit/M1_004A_ARCHITECTURE.md),
[M1-009B MIDI isolation](../M1_009B_RESULTS.md), [M1-008C module results](../M1_008C_RESULTS.md),
[M1-011A validation](../M1_011A_RESULTS.md) and [audit findings](../audit/FINDINGS.md).

## 1. Execution contexts

| Windows native | Owner and activity |
| --- | --- |
| Main/SDL thread | Initialize storage, display, LVGL and MIDI session. Own SDL events, widgets, pointer and framebuffer. Drain SDL events, call LVGL timers, compose/present frame. Volume callbacks synchronously submit AMY events under the control SRW lock. |
| Native audio-control pthread | Start AMY/device on its own thread, load/activate the module, consume WinMM RX, serialize native control operations, deactivate/unload and stop AMY. This thread manages the engine lifetime. |
| Optional WinMM worker | Own MIDI handles, driver message queue and TX dispatch. Created only when a port is selected. Driver posts WinMM input messages to this thread. |
| Miniaudio device callback | Backend-owned execution context. Accumulate input frames and invoke AMY render blocks synchronously, then supply output samples. No per-instrument render thread. Backend selection and other driver-managed threads are runtime-dependent. Source tries DirectSound, WASAPI, WinMM in that order. |
| AMY miniaudio liveness thread | `miniaudio_run` sleeps 1000 ms while running. Separate from the callback and audio-control thread. Created and joined by the patched startup/stop code. |
| Console control handler | Ctrl-C/Break writes the atomic shutdown flag. Main thread observes it in the display loop. |

Source references include [Windows entry](../../tulip/windows/main.c), [WinMM](../../tulip/windows/win_midi.c),
[bridge](../../tulip/windows/win_midi_bridge.c), [LVGL](../../tulip/windows/native_lvgl.c),
[miniaudio](../../amy/src/libminiaudio-audio.c), [local patch](../../tulip/windows/win_miniaudio.patch).

| ESP32-S3 current firmware | Core / priority / stack argument | Owner and activity |
| --- | --- | --- |
| ESP-IDF `app_main` | SDK main task | Allocate VM heap/display, start display and await readiness, start AMY, create USB and touch tasks then VM. Returns after startup. |
| `tulip_mp_task` | 1 / min+1 / 32 KiB | VM, frozen boot and REPL, Python callbacks, apps, storage, LVGL. 2 MiB GC heap. Thread/GIL support enabled. Extra Python threads can be created by applications. |
| `amy_fb_task` | 1 / max-1 / 16 KiB | AMY fill task owns block advance, delta execution, second-core render rendezvous, mix and I2S write. Capture disabled on R11. |
| `amy_r_task` | 0 / max-1 / 12 KiB | AMY renders the other oscillator half on notification and signals completion. Existing dual-core engine, shared by all voices. |
| `amy_midi_task` | 0 / max-2 / 8 KiB divided by `sizeof(StackType_t)` | UART read and AMY parser. Stack argument follows AMY source. Effective byte-unit adequacy is existing audit work. |
| `display_task` | 0 / min / 4 KiB | Set up LCD, signal startup and wait for VSYNC notifications. Compute display statistics. |
| `usb_task` | 1 / min+1 / 8 KiB | USB host library/client event processing, MIDI/HID transfer callbacks, key repeat and keyboard/mouse submissions. |
| `tscreen_task` | 0 / min+1 / 4 KiB | GT911 read and touch publication via I2C. |
| LCD callbacks (interrupt context) | LCD driver | VSYNC updates scrolling/frame state and notifies display task. Bounce-empty composes pixels into driver buffer. Both have scanout deadlines. |
| SDK interrupt/driver and service contexts | SDK owned | UART RX, USB host controller, I2S DMA and LCD interrupts feed their drivers. Idle, IPC, timer, system-event and network tasks belong to FreeRTOS/IDF. Wi-Fi and networking are conditional on use. VM-provided timer/pin callbacks are optional application activity. |

Priorities are relative to `ESP_TASK_PRIO_MIN/MAX`. R11 defaults enable AMY
multicore/multithread and use a 1 kHz FreeRTOS tick. `tasks.h` also defines
`seq_task` but the R11 entry does not create it. The sequencer advances in AMY.
The USB and touch callbacks run in their service tasks, while LCD registered
callbacks run in the driver ISR. The inventory excludes an exhaustive SDK
internal thread count. [R11 configuration](../../tulip/esp32s3/boards/TULIP4_R11/mpconfigboard.cmake),
[tick configuration](../../tulip/esp32s3/boards/sdkconfig.tulip), [startup](https://github.com/fredmerk/tulipcc/blob/8a8b32eafa0620a90ef8fe5867b3dc6a2a1f3f10/tulip/esp32s3/main.c),
[task definitions](../../tulip/esp32s3/tasks.h), [AMY defaults](../../amy/src/api.c),
[AMY tasks](../../amy/src/amy.h), [render](../../amy/src/i2s.c), [UART](../../amy/src/amy_midi.c).

## 2. Producer-consumer paths today

The subgraphs show independent targets. Solid arrows carry data or calls.
Dashed arrows indicate wake-ups. Firmware MIDI observation follows native routing.

```mermaid
flowchart TD
  subgraph W[Windows C]
    WM[WinMM driver RX] --> WW[WinMM worker]
    WW --> WR[RX ring 256]
    WR --> WC[Audio control / Juno lifecycle]
    WL[SDL / LVGL main thread] --> WA[AMY control / delta queue]
    WC --> WA
    WA --> WB[Device render callback / sequencer]
    WB --> WO[Audio ring / output]
    WA --> WT[TX ring 256]
    WB --> WT
    WT --> WW
    WW --> WD[WinMM output]
  end
  subgraph E[Current ESP32-S3 firmware]
    EU[UART driver RX] --> EM[AMY MIDI task]
    EM --> EPARSER[Shared AMY byte parser]
    EH[USB host task] --> EPARSER
    EPARSER --> EA[AMY control / delta queue]
    EPARSER --> ER[VM MIDI observer ring]
    EPARSER --> EQ[VM scheduler]
    ER --> EV[MicroPython / LVGL]
    EV -->|local MIDI| EPARSER
    EV --> EA
    EA --> EF[AMY fill task / sequencer]
    EF -. Render request .-> ES[Core 0 AMY render task]
    ES -. Completion .-> EF
    EF --> EO[I2S DMA]
    EA --> ET[UART output]
    EF --> ET
    EV -->|USB TX submission| EH
    EH -. Completion .-> EV
    EF --> EQ[VM scheduler]
    EL[LCD VSYNC / bounce ISR] -. VSYNC .-> ED[Display task]
    EL --> EQ
    EP[GT911 touch task] --> EQ
    EQ --> EV
    EV -->|framebuffer updates| EL
  end
```

## 3. Polling, wake-up and queue contracts today

Nominal AMY block is 256 frames at 44,100 Hz (5.805 ms) on both targets.
Audio deadlines derive from the device's actual callback frame count or I2S
DMA consumption, including all blocks and lock waits. This is the processing
budget per block in steady state, not an end-to-end MIDI-to-audio measurement.
Windows frame pacing targets 28 Hz (35.7 ms). ESP tick is 1 ms. With the
R11 default LCD clock (28 MHz), 1280 total pixels per line and 645 total lines,
nominal scanout is 29.49 ms/frame and 0.55 ms per 12-line bounce buffer. Actual
callback slack requires measurement. [Panel timing](../../tulip/esp32s3/pins.h) and
[display constants](../../tulip/shared/display.h).

| Path / producers -> consumer | Wake-up / interval | Ownership, capacity and synchronization | Blocking / overload / real-time constraint |
| --- | --- | --- | --- |
| Windows MIDI driver -> worker | `CALLBACK_THREAD`, `MsgWaitForMultipleObjectsEx` on stop and message queue. 2 ms timeout with output selected, else 100 ms. Up to 32 messages per iteration. | Driver posts packed messages. Worker validates and copies complete short messages. Driver queue capacity and overflow are outside Modula. | RX arrives as a message event. Timeout also services TX. `MM_MIM_ERROR` increments driver errors. Driver work should stay off render callback. |
| Windows RX worker -> control | `WaitForSingleObject(audio_stop_event, 2)` when input selected, drain at most 64 iterations after timeout. No input uses 100 ms stop wait. | 256 FIFO slots, 3 bytes/length/Windows message-post timestamp per record. Worker can acquire RX SRW lock, consumer try-locks. Full drops new, sets `input_lost`, increments counter. | On loss pop discards backlog and control queues pedal-up/all-notes-off. Try-lock failure also returns EMPTY, retry relies on polling. Timestamp currently unused for audio scheduling. Recovery depends on AMY accepting deltas. |
| Windows TX AMY hooks -> worker | Same WinMM wait above, polls TX up to 32 per wake. | 256 FIFO slots. Multiple producers copy under TX try-lock, worker also try-locks. Drops new on full/contention. Counted, invalid/inactive sends rejected. | `midiOutShortMsg` outside queue lock, may wait on driver. Successful send means queued, `output_sent` counts driver acceptance. No physical-delivery guarantee. Render hook must avoid waiting on TX lock. |
| Windows UI/input -> AMY | `SDL_PollEvent` drains each frame. LVGL pointer `LV_INDEV_MODE_EVENT` calls `lv_indev_read` on motion/button transitions. Focus loss resets state. `lv_timer_handler` each frame. Configured LVGL refresh period 33 ms. | Main thread owns LVGL. SDL queue is platform-owned (capacity/loss policy not established here). One pointer state, no extra application UI queue. Framebuffer composition and present on same thread. Volume sends AMY event under exclusive control SRW lock shared with MIDI routing. | SDL/lock calls may wait. Event drain and drawing have no proven worst-case bound. Sleep remaining frame time, pointer reports occur when SDL is pumped, not every hardware event immediately. LVGL has no OS worker (`LV_OS_NONE`). |
| Windows startup / shutdown | MIDI ready event or worker exit. Main polls `audio_status` using `Sleep(1)`. Stop uses manual-reset event, shutdown flag checked each frame. Test-only note waits 900/1100/850 ms. | Main initializes display and ports before creating control. Control opens AMY, activates Juno, sets READY/FAILED via Interlocked. One guarded 1024-byte module slot, one lifecycle owner, no module queue. | Main stops rendering before signaling control, joins control (unload, stop AMY), then MIDI worker and LVGL teardown. Driver startup/join can wait indefinitely. AMY liveness thread sleeps 1 s and stop waits 2 s (result not checked). Stop-event failure path uses atomic fallback and finite waits. Control waits `Sleep(1)` for UI acknowledgment on failure. |
| Both: MIDI / control / sequencer -> AMY delta list | Live MIDI handled on arrival, due deltas executed each render block. Normal `amy_add_event` uses sample clock plus configured latency, live routing bypasses optional command latency where specified. | AMY owns sorted list. Queue lock guards insertion/pool/flush, render lock guards block/settling. Windows critical sections, ESP FreeRTOS mutexes, render lock supports owner nesting. Documented lock order render then queue. Windows outer SRW control lock is separate. Pool starts 2048 nodes, grows in 2048-node blocks up to 16 (32,768 shared nodes, not fixed FIFO capacity). | Sorted insert can traverse queue, pool may allocate under lock. Allocation failure drops delta. Reaching maximum blocks aborts. Render holds lock through delta execution and mix. Patch/settle paths may also run in ingest context. Lock deadlines remain unmeasured. |
| Windows device callback -> AMY/output | Backend callback nominal request 20 ms, 4 periods. Negotiated period/cardinality unknown. Render whenever 256 input frames accumulate (zero fill without input). | AMY input block and static output ring 16 blocks = 4096 frames, callback owns pointers. Initially zeroed, lead calculated from negotiated playback period + 2 blocks (fallback 3 blocks if oversized). `amy_simple_fill_buffer` executes entire render under render lock. | Callback handles variable-sized buffers. No application ring-full wait/retry or occupancy check. Must meet actual callback deadline including all AMY blocks. Ring lead is not measured device latency. `amy_render_audio` spin on last-buffer pointer is not used by this path. |
| ESP AMY fill -> second render task -> I2S | Fill loop paced by I2S driver/DMA. Notify core 0 then wait binary completion semaphore `portMAX_DELAY`. Fill renders other half. Release render lock before blocking I2S write. Yield 1 tick only on specified overload condition. | AMY owns per-core mix buffers and two output blocks. I2S configured 6 DMA descriptors, 256 frames each (nominal 34.8 ms total stored frames at 44.1 kHz). Completion semaphore is not a backlog queue (one block in flight). | High-priority render tasks may block on locks, worker completion or I2S forever. Partial byte counts reported, selected driver return codes unchecked. DMA capacity is slack and buffering, not guaranteed latency. |
| ESP UART RX -> AMY parser | UART ISR/driver buffer. Task calls `uart_read_bytes` with timeout at least 1 tick (~1 ms at 1 kHz), up to 1024 bytes. | 1024-byte RX driver buffer, no UART event queue. Local 1024-byte read buffer. Driver handles FIFO interrupts (threshold 1). Parser owns global running status, partial MIDI/SysEx state. USB and local Python can also call same parser. | Blocking read yields when idle. No application-side driver-overrun counter/recovery path shown. Concurrent parse contexts are a risk. Native routing precedes VM observation. |
| ESP USB RX/HID -> AMY / VM | USB host lib and client event waits each 1 tick sequentially. Transfer callbacks invoked by client handler. MIDI IN resubmits completed transfers. HID readiness checked in loop, endpoint interval compared to timer, repeat 500 ms then 90 ms. | Client configured 5 event messages, up to 8 MIDI IN transfer buffers sized by endpoint max packet. One keyboard and one mouse transfer. Shared parser for each USB MIDI packet. Driver queue/endpoint loss behavior not established. | Error paths log. A failed resubmit can stop that transfer. USB client callback runs in task context, parse may block on AMY. No proven bounded total loop time. |
| ESP MIDI TX -> UART or USB | Engine `midi_out` calls UART write synchronously (no UART TX ring requested). Python `tulip_send_midi_out` also sends USB host if available. | UART driver/FIFO owns sending. USB uses one shared `MIDIOut` transfer, SysEx staging `MAX_MESSAGE_LEN+3` (1027 bytes). Submit, then wait for a task notification. USB completion notifies VM handle. | UART send can block. USB wait has no timeout and checks submit result after wait. Shared transfer and default notification index have no separate completion channel for concurrent controls. No application TX queue or explicit overflow policy for USB staging. Keep any blocking TX outside audio timing path. |
| ESP AMY input/overload -> VM | Native handling first, VM hook gated until boot complete. `mp_sched_schedule` publishes callbacks. VM runs pending work on bytecode/poll paths (`ulTaskNotifyTake(pdFALSE,1)` with GIL released in event poll hook). | 1024 short-message slots (1023 usable), 3 bytes + length. Shared MP cross-core atomic section around copy/head/tail. Full silently drops oldest. Python callback drains ring. AMY parser has 16,384-byte SysEx buffer, extra AMYBOARD slots disabled on R11. Tulip one snapshot (16,386 bytes) may overwrite unread payload. MP scheduler 128 entries shared across callbacks. Full rejects, several MIDI/overload callers ignore result. | Observer loss differs from native note loss. SysEx snapshot allocation/copy and VM root ownership are separate risks. Callback drain unbounded by event count. The generic scheduler hook is empty and the ISR wake helper is disabled in this port. Poll/VM progress supplies retry opportunities. |
| Both AMY sequencer / ESP VM defers | AMY sample clock checked each block. 48 PPQ, default 108 BPM (~11.57 ms/tick), minimum tick 50 us and catch-up loop, skips backlog >1 s. External MIDI follow advances two ticks per F8 in ingest context (24 PPQ). | 256 tagged slots + 256 anonymous entries by defaults. AMY queue lock protects slot updates, copies repeating wire string while locked and parses after unlock. Tagged full rejects, anonymous wrap evicts oldest. Windows does not register Tulip Python sequencer hook. ESP hook uses 8 periodic callback slots and 32 deferred slots, absolute ms deadline checked at sequencer tick. Deferred slot retained on scheduler rejection, periodic callback return unchecked. | Timing tied to AMY engine, independent of UI frame. Render-path allocation/free and callback work can add to block cost. External clock and render paths need verified ownership. No dedicated sequencer task. Defers stall if ticks cease. |
| ESP GT911 / HID / LCD -> LVGL/VM | Touch I2C poll plus 10 ms delay. Fallback releases after 150 ms without sample. VSYNC ISR notifies display task (`ulTaskNotifyTake(pdFALSE,100 ms)`) and requests VM frame work. Touch edges request LVGL, LVGL pointer read timer 5 ms serviced when VM runs. | Touch latest coordinates + held state and one down latch, no multi-edge FIFO. Frame/LVGL/hold each has atomic pending stamp, coalesced until handler starts, stale after 500 ms. Failed schedule unclaims. Touch edges independently schedule and can be rejected. Keyboard staging 64-byte C string (63 characters, drops when full), REPL byte ring array 260, overflow not counted. Concurrent producer/consumer state crosses cores. | LCD bounce compositor handles 12 lines per request. VSYNC updates 600 line offsets. Deadline derives from the configured 28 MHz pixel clock and panel timings. 100 ms statistics timeout is not frame cadence. VM execution can be delayed by GC/app work. Missed/coalesced edges and framebuffer publication need validation. |
| ESP startup / teardown | `app_main` starts display then waits startup notification forever. AMY starts I2S/render/MIDI before USB/touch and VM. `tulip_vm_callbacks_enable(true)` after frozen boot. | Startup allocation and task checks in main, AMY internally creates tasks and semaphores. USB/touch creation failure logged. Lifetime VM gate controls observer calls. | VM soft reset/fatal NLR path disables gate and calls `esp_restart`, retaining resources through reset. Current firmware uses reset for terminal shutdown. |

Source references include [WinMM queue](../../tulip/windows/win_midi.c), [control](../../tulip/windows/main.c),
[AMY locks and pools](../../amy/src/amy.c), [API](../../amy/src/api.c), [sequencer](../../amy/src/sequencer.c),
[UART and parser](../../amy/src/amy_midi.c), [USB](../../tulip/esp32s3/usb_host.c),
[display](../../tulip/esp32s3/esp32s3_display.c), [LVGL event scheduling](https://github.com/fredmerk/tulipcc/blob/8a8b32eafa0620a90ef8fe5867b3dc6a2a1f3f10/tulip/shared/modtulip.c),
[touch](../../tulip/esp32s3/gt911_touchscreen.c), [VM scheduler and HAL](https://github.com/micropython/micropython/blob/82e69df33e379bf491bea647e217d6d56c5b8090/py/scheduler.c),
[VM poll config](https://github.com/fredmerk/tulipcc/blob/8a8b32eafa0620a90ef8fe5867b3dc6a2a1f3f10/tulip/esp32s3/mpconfigport.h), [connector](../../tulip/shared/amy_connector.c),
[deferred callbacks](https://github.com/fredmerk/tulipcc/blob/8a8b32eafa0620a90ef8fe5867b3dc6a2a1f3f10/tulip/shared/tsequencer.c), [LVGL config](../../lv_binding_micropython_tulip/lv_conf.h).

## 4. Proposed minimal execution model

Keep three application responsibilities with existing engine/driver contexts.
One serialized control owner handles instrument state, startup/shutdown and
MIDI ingestion. One UI owner handles widgets and frames. Submit simple
parameter changes using the existing AMY API and lock contract. Audio runs
exclusively at the device/DMA cadence using AMY's existing delta queue and
render workers. Retain the static module registry, one guarded state slot and
one active instrument. No per-instrument threads, centralized event bus or
new scheduler. Control/driver queues carry bounded copied data and explicit
loss indications. Slow storage and device operations belong outside render.

### Windows MIDI notification

- RX: add one manual-reset event representing **work pending** (queue nonempty
  or input-loss/recovery pending). The WinMM worker publishes payload/loss and
  signals while synchronized with the RX lock. Control waits on stop first and
  RX event using `WaitForMultipleObjects`, consumes at most its existing batch
  and checks stop between batches. Clear the event under the same lock only
  after confirming no backlog/loss. Keep it set across bounded batches and
  recovery. A concurrent arrival then sets the event again. A binary event
  deliberately coalesces wake-ups. The ring preserves ordering and multiplicity.
- TX: retain the worker and its WinMM message wait. Add TX work event to
  `MsgWaitForMultipleObjectsEx` alongside stop. Signal on successful enqueue
  when transitioning from empty to nonempty, and clear under the TX lock
  only after confirmed empty. Retain bounded message/TX batches, stop checks
  and driver calls outside locks. Keep audio-side send try-lock/drop behavior.
  Measure `SetEvent` cost and lock hold time in callback callers. Keep driver calls outside render. Remove routine 2 ms TX polling after validation.
- Both consumers currently conflate lock contention and empty. In the new
  protocol consumers may briefly acquire the copy lock (they are not render
  contexts). Alternatively an explicit busy state must keep the event armed.
  Never reset on contention or spin indefinitely on a signaled event. Ensure
  producer critical sections contain only short copies/state/signal operations.
  No queue lock held across AMY or device calls.
- Preserve loss-before-more-input release behavior. Check recovery submission
  and count backlog discarded separately when validating. Signal worker
  terminal failure even without subsequent MIDI. Create notification objects
  before producer startup, handle failed wait/signal explicitly, keep them alive
  until all users are quiesced and joined. For a failed signal, publish terminal
  status without blocking the sender. A bounded status watchdog detects missed
  wake/stop signals until failure tests establish safe termination. Normal MIDI
  delivery uses events.
  Use the same lifetime ordering for restart. No event/device handle use in
  the render callback after stop.

`SetEvent` avoids a routine consumer timeout but is a kernel operation and
its cost, wake latency, fairness and maximum backlog are unmeasured. Work is
still subject to Windows scheduling and AMY's render quantum. Keep the
current frame loop initially. Later assess SDL event waits with the next
LVGL timer deadline and a shutdown wake, retaining a bounded frame cadence.
No need to wake or schedule the audio callback manually. Neither the 1 Hz
AMY liveness thread nor the existing render locks should be changed in the
MIDI task. Improvements require measurements and separate review.

### Conceptual equivalents on ESP32-S3 and a possible Cortex-M7

| Responsibility | Proposed ESP32-S3 native use of existing primitives |
| --- | --- |
| MIDI ingress and control | UART driver RX readiness and USB host transfer callbacks publish bounded data to a single control/parser owner. Use a static FreeRTOS queue or current ring plus direct task notification bits (task or `...FromISR` API according to actual producer context). Wake on data, loss and stop. Preserve per-source partial/running-status state or assemble complete messages before merging. A serial consumer alone does not make interleaved byte streams independent. Avoid duplicating ingress work or adding a task per instrument. |
| Output | Existing UART/USB service owner consumes a bounded TX queue. Completion belongs to that owner. Task notification or driver completion can wake it. No synchronous UART/USB sends from render. Decide supported transport and queue depths from tests before implementation. |
| UI and LCD | One native LVGL owner can wait on input publication, frame notification and next LVGL timer deadline. Reuse existing touch service and display task if measured budgets permit. LCD DMA/ISR keeps strict scanout work. Publish minimal readiness, keep rendering/widget work in task context. Retain touch polling until hardware evidence supports an interrupt transition. |
| Audio and lifecycle | Keep AMY fill and render rendezvous and DMA pacing unchanged initially. Use explicit ready/failed/stop acknowledgments (notification bits, binary semaphores) from owners. Distinct completion channels for unrelated work. Quiesce MIDI/USB, UI and engine producers before releasing shared state. No generic event dispatcher. |

On a potential single-core Cortex-M7 platform such as Daisy Seed, the same
ownership rules can be expressed with a hardware-driven audio callback,
peripheral interrupts publishing bounded data, and foreground processing of
control and UI deadlines. No RTOS or Windows-handle assumptions in the
instrument descriptor or AMY event semantics. Exact driver APIs, audio block
size, latency, scheduling and memory sizing would be platform-specific work.
Hardware implementation remains deferred.

## 5. Risks and focused follow-up

- **MIDI correctness.** The old shared Python short-message copy and
  unchecked-length problems have source fixes (CODE-001/002), but scheduler
  saturation, SysEx lifetime, parser concurrency and overload recovery remain
  relevant to the firmware (CODE-003, MIDI-001/002). WinMM notification must
  account for contention, full ring and shutdown races. The known CC double
  dispatch on unused mapped channels remains in ROADMAP.md. Leave mapping
  semantics for its own change. [M1-009B](../M1_009B_RESULTS.md)
- **Audio deadlines.** Existing locks, dynamic delta pools, sequence wire copies,
  callback hooks, I2S/worker indefinite waits and potentially blocking UART TX
  or mapped CV I2C writes are hazards to measure (AUD-001-006). Do not claim
  current render is allocation-free or deterministic. Preserve AMY engine,
  verify nominal workload and failure recovery before changing capacity or core
  placement. [Findings](../audit/FINDINGS.md)
- **UI and lifetime.** Current firmware atomic pending claims fix a specific
  GFX-002 race and deferred retry improves EXC-006. Retained shared latch,
  callback ownership, ISR compositor, framebuffer publication and counter
  semantics still require GFX-003-006/T-LIFE-07 checks. Startup checks improved
  (ARCH-002), display wait and AMY task creation/join issues persist. Native
  Windows teardown ordering already passes smoke. Establish deterministic
  ready/stop semantics before native ESP migration. [Audit test plan](../audit/TEST_PLAN.md)

| Follow-up | Small change and verification |
| --- | --- |
| M2-001B | Baseline Windows RX/TX and control wake counts, timestamps (arrival, enqueue, consume, render apply, driver submission), queue high water/loss and render timing under idle, playing notes and bursts. Use existing queue harness and explicit devices. Record worst observed values and test conditions. Physical delivery separate. |
| M2-001C | RX notification only. Exercise empty transition, arrival/reset race, backlog >64, contention, loss/release, worker failure, failed signal and stop/restart with no new arrival. Existing queue harness plus native smoke and timings against baseline. |
| M2-001D | TX notification only. Verify one wake can drain backlog, mixed ingress/output fairness, try-lock/full drops, stop during send and failure. Run queue harness and compare render callback cost and driver latency to baseline. |
| M2-001E | Review readiness and shutdown fallback, then measure UI/frame wait behavior before any change. Preserve close-during-note and audio-start failure smoke. Establish a bounded stop/failure result, avoid new periodic audio polling. |
| M2-001F | Establish ESP32-S3 parser ownership. Test interleaved UART/USB/local input, running status, SysEx, loss and complete-message merge using synthetic sources before hardware integration. |
| M2-001G | Validate ESP32-S3 TX ownership and completion with submit failure, disconnect and overload. Select bounded queue policy and keep render independent of driver waits. |
| M2-001H | Validate native ESP32-S3 readiness, stop and LVGL notification integration. Apply retained [ESP32 regressions](../audit/TEST_PLAN.md#m1-011a-retained-esp32-s3-regression-requirements). Measure DMA/render and LCD scanout timing before altering affinities, capacity or touch scheduling. |

Measurements and follow-up runs were pending at that snapshot. ROADMAP.md defines the
active work order. The audit procedures remain supporting evidence.

## MIDI and instrument lifecycle

The following contract reflects Windows through D3B4C. The original KeyStep failure prompted the change. A supported design or host test does not qualify either physical target.

| Operation | Approved behavior | Implemented behavior and evidence |
| --- | --- | --- |
| Change channel | The control owner releases previous keys and sustain, then accepts the new channel on the same port. Queued old events must respect the cutover. | The Windows bridge releases the built-in instrument and changes its filter without reopening the port. |
| Change input | Validate the request, gate old RX, discard old queued input, have the owner release keys and sustain, retire the old port, then open, verify, start and admit the new input. A stale request can be rejected before the break. An open or start failure after the break leaves the instrument Unassigned. | D3B4B replaced candidate staging. One worker owns at most one input handle. Unconfirmed retirement prevents opening a replacement. There is no rollback. |
| Lose a source | Confirmed loss immediately gates that session and wakes the owner for musical release, even during another transition or unconfirmed cleanup. Preserve other sources' claims on overlapping notes and sustain. | Matched PnP removal gates RX and wakes the owner even if WinMM cleanup stalls. KeyStep behavior was accepted. After reconnect, Refresh updates the catalog and the musician explicitly selects the source. [D3B5](../NOJU_001D3B5_RESULTS.md) attempts a unique preferred input at startup only. |
| PANIC (1.0.0) | An explicit local command fences pre-command events, clears instrument key and pedal claims and promptly silences sounding voices, including release tails. Keep the preset, channel and assignment available for the next fresh Note On. | [#19](../MODULA_HEADER_001_RESULTS.md) adds a local Windows action and shared engine cut. Physical stopping time and R11 integration remain open. |
| Change preset | Sounding voices transition to the latest selected timbre while preserving held keys, velocity, sustain, envelope continuity and subsequent Note Off. Keep the six voices and 36 oscillators. | [Live recall](../NOJU_LIVE_001_RESULTS.md) preserves sounding voices in the Windows implementation. Physical listening and R11 qualification remain open. |

The existing serialized control owner applies musical state changes. AMY owns voice allocation. WinMM owns its handles, callback ordering and catalog on the existing worker. Future ESP32 USB and UART adapters report source-scoped events and loss to their owner. Keep bounded queues, release acknowledgment for in-flight RX, the close fence against handle reuse, and the admission fence against early new-source events. An acknowledged release can precede the end of an envelope tail. A musically inactive source can still have a retained driver handle.

The popup reports admitted assignment, pending operation and cleanup failure separately. Driver calls stay outside shared locks, rendering and UI dispatch. Shutdown retains priority and the existing bounded waits and resource-retention policy. This contract requires no new threads, frameworks or second allocator. Physical two-device qualification and all R11 activation gates remain open under the [roadmap](../../ROADMAP.md). See the [D3B4 evidence and D3B4A procedure](../NOJU_001D3B4_RESULTS.md).

The accepted D3B4B switch gives the worker at most one owned input handle, including during retirement or failed-start cleanup. The popup consumes one authoritative assignment snapshot. The worker preserves the WinMM close and admission fences, the owner release acknowledgment and shutdown ordering. D3B4C gates RX on matching native PnP removal and wakes the existing control owner independently of driver cleanup. Only the worker registers and unregisters the listener. Successful unregistration fences callback storage reuse. ESP transports, PANIC, live preset transitions and audio recovery have separate scopes. [D3B4C validation](../NOJU_001D3B4_RESULTS.md#d3b4c-native-removal-handling)

## NOJU-ARCH-001 instrument boundary (accepted)

The Modula control owner serializes MIDI, parameter edits and recall. The UI uses immutable NOJU metadata and acknowledged snapshots. Only the owner changes the selected sound and accepted targets. The [shared AMY voice interface](../../tulip/shared/amy_voice_control.h) binds one static layout for the lifetime of a pinned core. The engine alone owns oscillator mappings, scratch replay, queue admission, envelope storage and ramps.

Parameter edits try the render lock with zero wait and only pan also tries the queue lock. Under both locks, recall uses the existing quiet replay only when idle. Otherwise it preflights and retargets both sounding lanes together. The Windows bridge consumes eligible Program Change in MIDI order and never forwards it to generic AMY patch selection. The pre-render callback completes all active ramp steps under the render lock before either core starts oscillator work. Keep the binding and pin if close times out. See [NOJU-ARCH-001 evidence and extension rules](../NOJU_ARCH_001_RESULTS.md).

[NOJU-LIVE-EDIT-001](../NOJU_LIVE_EDIT_001_RESULTS.md) keeps oscillator edits in the shared voice layer. The owner publishes targets after acceptance. Pitch and coefficient ramps step before render dispatch. Each oscillator consumes its own phase-preserving waveform transition and per-note envelope anchor under the existing synchronized render cycle. The next onset uses canonical times and clears temporary state.

## MIDI preference ownership

The startup owner reads [global settings](../../tulip/shared/modula/midi_settings.h) before musical control service. The WinMM worker consumes a single automatic lookup on a completed scan. Its existing selection state machine validates the interface again before admission. Only explicit, acknowledged changes update the preferred identity or channel. The input lock protects these updates and the handoff of one immutable snapshot. The common control owner alternates ready MIDI and sound jobs on one storage worker, including when draining after PANIC. No input lock is held across file I/O. A storage completion only updates persistence status.

R11 uses the transport byte in the same MM v1 record. Zero keeps the legacy channel-only behavior, 1 carries a WinMM identity and 2–4 select TRS, USB or Unassigned without a payload. Only an explicit request acknowledged by the owner changes the choice. USB acknowledgement requires a submitted transfer with the current ingress token. Main snapshots the choice under the mailbox before staging storage. Volatile keeps it in RAM.

On cold start, the owner checks USB presence when enabling play. Later USB notifications use the same ingress fence as manual changes. The single-device host admits one compatible input endpoint. Ambiguous descriptors stay unavailable. Loss silences notes and sustain and invalidates the token. Reconnection can restore USB while it remains preferred and no manual request is pending. Audio recovery alone leaves the input unassigned.

## PRESET-001 storage and selection (accepted)

The owner checks each incoming edit batch against the instrument schema before changing targets. Invalid requests acknowledge the previous values. Busy and queue admission remain per control. Runtime preset loads require complete valid records. At startup only, an instrument may recover an isolated value in scratch storage after structural checks. The bank validates the result again before applying it. Recovery writes nothing. See [input boundaries](../ROBUSTNESS_001_RESULTS.md).

The serialized control owner owns the [bank](../../tulip/shared/modula/preset.h) and calls the instrument validator and apply callback. The UI only submits commands and consumes snapshots. Save copies accepted targets, including targets still smoothing. Live load and strict Reset share the validated apply path. A generation fences stale edits and a revision protects the named Save snapshot. The Windows owner publishes a separate Save completion token and result alongside ordinary command acknowledgements across MIDI publications. The view consumes the completion once, independently of the latest playing state. Its browsing position and unconfirmed lookup never change the owner selection. Storage never runs under the engine render or queue lock. At startup the owner caches committed user records and their validation status. During play only the [storage worker](../PRESET_ASYNC_001_RESULTS.md) accesses that bank directory. The owner submits one immutable snapshot, coalesces selection metadata and publishes committed cache entries on completion. A recall during Save fences any change to the current reference by that Save. Keep the bank and worker alive through the last completion and join. R11 interference remains unmeasured.

One versioned catalog per instrument selects the active file copy for each user slot and the remembered startup selection. Save stages a complete inactive copy before replacing the catalog. Recall updates the startup reference after successful instrument application. Failed reference writes require an explicit warning because the running sound has changed. See [PRESET-001](../PRESET_001_RESULTS.md).

Startup may repair one independent user value in memory. Reset strictly reloads the acknowledged slot. A rejected Reset leaves the sound and edit flag unchanged. [Windows Reset evidence](../ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery). [NOJU-LIVE-001](../NOJU_LIVE_001_RESULTS.md) adds a persistent recovery indication until Save or clean recall. Hardware qualification remains open.

## Shared header and emergency cut (#19)

The LVGL owner renders the registered mark and global controls. Instrument bindings continue to use the acknowledged control snapshot and the shared 128-slot library. Metering samples the existing assignment and cumulative transport counters on the MIDI UI timer. AMY and the MIDI worker have no LVGL dependency.

1. The top-layer press latches a lock-free request inside the short RX critical section. Compact queued notes and CC64 out of RX. A previously overflowed backlog is already invalid and is discarded. Preserve any port-change release obligation. Post a numbered marker into the existing WinMM callback thread queue. Reject stale musical messages until the latest marker is consumed, even for equal posting times. Retry a failed post on the worker, keeping note admission closed. Preserve subsequent messages in the bounded queue until cleanup. No handle change or driver reset is needed.
2. If the owner is still routing a popped event or writing storage, the shared pre-render hook cuts the bound oscillator blocks before either core renders. The pending flag keeps later in-flight attacks silent. The hook takes no additional locks, allocates nothing and leaves parameter ramps running.
3. At the next control service point clear key and pedal sources. Under render then AMY queue locks, clear sustain and allocator claims, discard owned note deltas, and cut the same voices including tails. Preserve coefficient changes and bank selection. The owner retries contention with a short yield and rechecks stop. A newer press stays pending. Only the serialized consumer resumes RX. Shutdown keeps its existing priority and retention order.

A transport can only fence events visible at its admission boundary. A controller or backend delivering an older key after the marker cannot be dated reliably. PANIC leaves existing output buffers alone. Slow storage can still postpone fresh playing. The public voice API is shared. R11 hardware controls and USB/UART fences remain gated.

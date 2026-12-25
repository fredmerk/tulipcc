# M2-001G ESP32-S3 MIDI TX ownership and completion

| Item | Value |
| --- | --- |
| Version | `0.0.0-dev` |
| Base and HEAD | `5172c4beacbce28132b71146c0f2a3aaa8cfa308` |
| Task branch | `modula/m2-001g-midi-tx` |
| Worktree | Dirty with the milestone changes, existing `.vscode/settings.json`, staged MicroPython edits and untracked `mpy-cross/Makefile.bak`. The local file hashes and MicroPython index entries matched the pre-task state. |
| Targets | Windows host harness and native `TULIP4_R11` (`esp32s3`, workspace ESP-IDF v5.4.1) |

## Queue and owner contract

One existing control task owns TX dispatch. UART and USB each have a FIFO
of 32 pending short MIDI messages and one active record. Producers copy one
complete one- to three-byte message into the selected FIFO under a zero-wait
try-lock. Running-status fragments and SysEx are outside this prototype.
Contention returns `BUSY`, saturation returns `FULL`, and stale or closed
admission returns `CLOSED`. These rejections drop the new attempt and preserve
already queued records. Producers call no transport APIs. A zero-tick
FreeRTOS binary semaphore give on an empty-to-nonempty transition wakes the
owner. Completion, disconnect and stop also signal this semaphore. The rings
and completion state preserve pending work when gives coalesce.

The owner checks the destinations round-robin with a budget of 16 actions per
call. Each destination may have one outstanding transfer. A delayed UART
completion leaves USB eligible, and a delayed USB completion leaves UART
eligible. An initially idle owner waits for a signal or the earliest active
deadline, limited by the caller's wait. The next call can drain backlog
immediately after the budget is exhausted. The timeout uses unsigned elapsed
ticks. It assumes the owner services the deadline before a full tick-counter
wrap and selects a timeout at most half the tick range.

Destination tokens identify the current enqueue/disconnect admission. A
separate transfer ticket identifies each in-flight record within its
destination. The ticket is published before calling submit, allowing a
synchronous completion. The completion producer records the result once
and wakes the owner. Only the owner consumes it and makes the record reusable.
A service token scopes global stop to its session. Tokens and tickets never
wrap into reusable values. Exhaustion closes further admission at that level.

### Fault and shutdown policy

| Condition | Disposition |
| --- | --- |
| Definite submit rejection | Close that destination and discard its backlog. The adapter guarantees it accepted no bytes and holds no buffer reference. Explicit reopen uses a new admission token. |
| Partial or failed completion | Record the result, close that destination and discard its backlog. A completion confirms buffer release. No automatic replay of all or part of the message. |
| Timeout, disconnect or stop | Close admission and discard the affected queue. The owner asks the adapter once to cancel any outstanding transfer. A completion already published when the owner checks takes precedence over expiry. An already reserved submission may finish while stop or disconnect is being published. |
| Confirmed cancellation | Release that active record. Any later callback carrying its old ticket is rejected. |
| Unconfirmed cancellation | Keep the active buffer and ticket reserved. A matching late completion releases them. Global stop reports `STOP_RETAINED` and keeps the owner and callbacks alive until subsequent processing acknowledges `STOPPED`. Restart is disallowed until then. |

The adapter's submit, cancel and reporting hooks run outside the queue lock.
They must return promptly and tolerate completion racing cancellation. Driver
callbacks publish completion only after the transport has finished borrowing
the record. Readiness, descriptor teardown and producer joins remain the
hardware adapter's responsibility. A stale or duplicate callback can never
release a newer transfer through the TX service.

## Memory and execution limits

The two rings use 256 bytes of message records and the two in-flight records
use 8 bytes. Xtensa symbol sizes total 467 bytes of static TX state before
section alignment, including 328 bytes of destination state, a 92-byte
semaphore object and an 8-byte lock. This excludes stack, task and future
driver or USB DMA buffers. There is no dynamic allocation in the service.
The current R11 ELF carries no TX service symbols because startup has no caller.

The producer validates and copies at most three bytes. The zero-wait try-lock
and semaphore give avoid waiting for queue capacity or a driver, though the
FreeRTOS notification primitive can still contend on an internal spinlock
and schedule the owner. The action budget constrains owner work count. Actual
hook time, critical-section contention, scheduler latency, driver throughput
and worst-case render interference remain unmeasured on the target.

## Validation

Run from the repository root using the workspace toolchain.

```powershell
$txGcc = (Resolve-Path .idf/host/w64devkit/bin).Path
$env:Path = "$txGcc;$env:Path"
$txOut = 'tulip/esp32s3/build/m2-001g'
New-Item -ItemType Directory -Force $txOut | Out-Null
& "$txGcc/gcc.exe" -std=c11 -O2 -Wall -Wextra -Werror `
    -Itools/test_esp32_midi -Itulip/esp32s3 `
    tools/test_esp32_midi/test_tx.c tulip/esp32s3/native_midi_tx.c `
    -o "$txOut/test_tx.exe"
& "$txOut/test_tx.exe"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
```

| Check | Result |
| --- | --- |
| Synthetic TX harness | All 11 scenarios passed in 50 runs. Coverage includes copied-buffer lifetime, synchronous and delayed completion, saturation and cross-thread try-lock contention, bounded fair dispatch, publication between the empty scan and semaphore take, a coalesced wake driving both queues across multiple batches, submit rejection, partial and failed completion, deadline expiry across tick wrap, disconnect and completion during cancellation, stop with confirmed and retained transfers, and stale session and ticket rejection. |
| Independent mutations | In temporary source copies, omitting the enqueue, completion or stop give independently failed the corresponding `enqueue`, `completion` or `stop` test at the coordinator deadline. Removing the ticket match failed the `stale` test on the old ticket. Each mutation also passed an unaffected control. The original source passed the full suite. |
| Ingress and Windows MIDI regressions | The accepted M2-001F harness passed all 12 scenarios and 277 observations. The Windows MIDI queue, notification, failure, recovery and restart harness passed. |
| Native `TULIP4_R11` offline build | ESP-IDF v5.4.1 compiled the TX object and linked the firmware with native audio and qualification OFF and Stage 2D background-only scanout. The image used `0x124bc0` bytes with 68% application partition headroom. Symbol inspection confirmed the application ELF contains no MIDI TX service symbols. The initial configure reported the existing `XTAL_FREQ_AUTO` and `SPIRAM_CACHE_WORKAROUND` board Kconfig warnings. |

The notification cases park the owner at a condition-variable wait registered
under the same lock used by the mock semaphore give. Even the active-transfer
completion case waits without a timeout in the mock. Only the coordinator's
failure deadline can end a missed-wake test. A separate case advances synthetic
ticks to exercise the real timeout branch. The mock checks ordering and
ownership and leaves hardware scheduling and timing to target validation.

Two additional cases park the owner after its empty scan and before the mock
semaphore take. While the owner is parked, the test publishes to both queues
and checks that the two enqueue notifications produce one pending signal. The
burst case queues 20 messages per destination. The owner proceeds on that
signal, continues on `MORE` across multiple 16-action batches, and delivers
all messages in FIFO order per destination. Synchronous completions can post
further signals, but the harness asserts that the owner enters the blocking
take exactly once. The coordinator never calls the owner process function or
advances the synthetic clock in these cases.

## B4 prerequisites

The legacy UART path uses `uart_write_bytes` with no UART TX ring, and the
legacy USB path submits a shared `MIDIOut` transfer and waits on the VM task
notification. B4 must define nonblocking owner-side UART progress and confirm
FIFO drain or cancellation before releasing its resources. For USB, retain
the descriptor and device resources until the pinned host client completes or
confirms cancellation. Translate USB status and actual packet bytes into
logical MIDI completion, and resolve unplug, endpoint halt/flush and shutdown
ordering with the actual host client. Confirm adapter quiescence, bounded
callback work, source and destination readiness, and audio deadline margins
before any runtime wiring. Keep the ingress recovery prerequisites in force.

M1-012B4 remains blocked by full B3C validation. UART and USB hardware
activation, AMY integration and file operations remain deferred. No hardware
was activated or flashed in this milestone.

See [roadmap](../ROADMAP.md), [execution model](architecture/EXECUTION_MODEL.md),
[Windows TX validation](M2_001D_RESULTS.md), and [ingress validation](M2_001F_RESULTS.md).

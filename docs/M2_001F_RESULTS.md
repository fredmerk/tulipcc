# M2-001F ESP32-S3 MIDI ingress ownership

| Item | Value |
| --- | --- |
| Version | `0.0.0-dev` |
| Base and HEAD | `63e637f5d35e2676bab3699ef6ba4c283cda71ee` |
| Task branch | `modula/m2-001f-midi-ingress` |
| Worktree | Dirty with the milestone changes, existing `.vscode/settings.json`, and existing staged MicroPython edits and untracked `mpy-cross/Makefile.bak`. The local file hashes and MicroPython index entries matched the pre-task state. |
| Targets | Windows host harness and native `TULIP4_R11` (`esp32s3`, workspace ESP-IDF v5.4.1) |

## Ownership and recovery

One control task starts the service, opens sources and processes input. Each
source has a 128-byte static ring and owner-only framing state. UART, USB and
local publishers provide ordered byte fragments of up to 32 bytes from task
context. The ESP32-S3 cross-core lock covers publication and dequeue. A
static binary semaphore wakes the owner for input, loss, disconnect and stop.
Semaphore signals can coalesce because work stays pending in the rings and
state flags. Callbacks run outside the lock and cannot reenter processing.

The owner examines sources round-robin, one byte or notice at a time, for
up to 64 items per call. Delivery order follows message completion in that
merge and preserves byte order within each source. It carries no transport
timestamps and makes no claim about physical arrival order across sources.
Running status is channel-only. System common status cancels it. Defined
real-time bytes are delivered independently even inside SysEx, and reserved
real-time bytes are ignored without disturbing framing.

A full ring rejects the entire incoming fragment, discards undrained bytes
for that source, and publishes a loss/overflow notice. Reported transport
loss also discards that source's backlog. The owner clears partial messages,
running status and SysEx state before consuming subsequent bytes for that
source. Data without a new status is ignored. A notice can coalesce several
events. Disconnect additionally closes the source and invalidates its token.
The owner can reopen after processing the notice, with a fresh token. A byte
already dequeued can produce a callback before the owner observes a loss or
disconnect. Other sources keep their framing and backlog.

Global stop closes admission immediately and wakes the owner. An in-flight
callback may finish. `MODULA_MIDI_STOPPED` acknowledges that processing and
callbacks for the session have ended and queued bytes were discarded. The
next session resets the parsers and issues fresh source tokens. The wake
semaphore has firmware lifetime, so a producer that published just before
stop can finish signalling safely. A future transport adapter must still
stop and join its producers before releasing driver resources.

SysEx payload is never stored or sent to the message sink. The owner tracks
framing, cancellation and a 256-byte accounting limit. It issues one overflow
notice per oversized frame and discards through EOX or a new non-real-time
status. This policy blocks all SysEx, including AMY wire commands, transfers
and dumps. The offline sink receives complete short messages and notices.
The native build compiles the ingress object without a startup caller or an
AMY adapter. Windows MIDI, the AMY engine, Juno, audio scheduling and the
legacy build sources were left untouched.

## Validation

Run from the repository root in PowerShell with the existing workspace tools.

```powershell
$midiGcc = (Resolve-Path .idf/host/w64devkit/bin).Path
$env:Path = "$midiGcc;$env:Path"
$midiOut = 'tulip/esp32s3/build/m2-001f'
New-Item -ItemType Directory -Force $midiOut | Out-Null
& "$midiGcc/gcc.exe" -std=c11 -O2 -Wall -Wextra -Werror `
    -Itools/test_esp32_midi -Itulip/esp32s3 `
    tools/test_esp32_midi/test_ingress.c tulip/esp32s3/native_midi_ingress.c `
    -o "$midiOut/test_ingress.exe"
& "$midiOut/test_ingress.exe"
& "$midiOut/test_ingress.exe" input-wake
& "$midiOut/test_ingress.exe" stop-wake
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
```

| Check | Result |
| --- | --- |
| Focused Windows host harness | Passed 50 runs. Twelve scenarios per run checked 277 messages and notices. Coverage includes parser framing and SysEx rejection, separate input and stop wakes, a publication between the empty scan and semaphore take, three gives coalescing to one pending signal across multiple drain batches, concurrent UART/USB/local producers, overflow and disconnect during an in-flight callback, and rejection of old UART/USB/local tokens after restart. |
| Independent wake mutations | Removing the input give made `input-wake` fail at its coordinator deadline while `stop-wake` passed. Removing the stop give made `stop-wake` fail at its coordinator deadline while `input-wake` passed. Both isolated checks and the full suite passed against the original source. Mutations ran from temporary copies. |
| Existing Windows MIDI queue harness | Passed RX/TX notifications, backlog, contention, fairness, failure recovery, shutdown and restart. Driver failures in the output were injected by the harness. |
| Native `TULIP4_R11` offline build | Passed compilation and firmware link with audio and qualification OFF and Stage 2D background-only scanout. The image fit with 68% application partition headroom. The Xtensa ingress object exported the seven ingress functions. The final ELF contained no ingress symbols because the service had no caller. The build reported two unrecognized board Kconfig symbols (`XTAL_FREQ_AUTO`, `SPIRAM_CACHE_WORKAROUND`). |

The Windows mock models the binary semaphore with a protected pending bit and
a condition variable. The wait-registration barrier holds the semaphore lock
until the wait releases it atomically. A second barrier parks the owner after
its empty scan and before the semaphore take. The owner waits indefinitely in
the two wake-specific checks. Only the coordinator has a deadline, and missing
it fails the test. These cases verify the software synchronization contract.
Physical transport loss, USB cable/CIN decoding, UART error events, cross-core
delivery latency, supported traffic capacity and real-time deadlines remain
unmeasured.
The prototype accepts one ordered byte stream per source. B4 must define the
USB cable/device policy before multiple independent USB streams can be used.

## M2-001G and B4 prerequisites

- M2-001G owns bounded TX, submit/completion ownership, timeout, overload and
  disconnect recovery. Keep driver waits off the audio render paths.
- B4 remains blocked until full B3C-1 and B3C-2 validation. Before connecting
  hardware, report actual USB host and client readiness, map transport errors
  and disconnects to ingress notices, and establish producer quiescence and
  acknowledged owner stop before releasing resources or tearing down AMY.
- Assign global stop and restart to one serialized lifecycle authority. Global
  stop has no session token. Retire old stop callers before restart so a late
  request cannot stop the new session.
- Measure callback duration and target spinlock contention under representative
  concurrent input and audio load. The 64-item batch and bounded fragment copy
  constrain work counts. Confirm the resulting owner, interrupt and audio
  deadlines on the target.
- Define and validate source-specific note release after loss or disconnect,
  including overlapping notes from different sources and sustain behavior.
  Validate short-message mapping and external clock/transport side effects
  against the pinned engine before wiring a sink to AMY. Keep SysEx file
  commands and AMY file operations disabled until the corresponding ownership,
  error handling, and timing gates in the debt register are closed.

See [roadmap](../ROADMAP.md), [technical debt](TECHNICAL_DEBT.md) and the
[execution model](architecture/EXECUTION_MODEL.md#conceptual-equivalents-on-esp32-s3-and-a-possible-cortex-m7).

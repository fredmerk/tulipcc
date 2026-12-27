# NOJU-001D3B4 · Windows MIDI service consolidation

Review target is native Windows x86-64, Modula `0.0.0-dev`, GCC 15.2.0,
with a dirty task tree based on `7a849c1205d7eaa2734d1014a8af82012d22e4da`.
The original physical disconnect test failed. D3B4A then qualified native removal notifications on the KeyStep host. The operator accepted D3B4B physical transitions with one Arturia KeyStep. Physical two-device switching remains open. [Diagnostic results](#d3b4a-final-physical-results) · [Sequential switching](#d3b4b-sequential-switching) · [Native removal handling](#d3b4c-native-removal-handling)

The prior evidence covers [catalog and active port discovery](NOJU_001D3B1_RESULTS.md),
[channel filtering and sustain cleanup](NOJU_001D3B2_RESULTS.md),
[the input handoff and driver fault paths](NOJU_001D3B3A_RESULTS.md),
and [popup behavior and single-device KeyStep acceptance](NOJU_001D3B3B_RESULTS.md).
D3B4 adds a disappearance and reconnection test plus a combined workload
that changes the channel during a pending port switch. Existing focused
tests remain relevant when checking the changed worker and lifecycle.

## Confirmed gap and correction

The pre-change mock reproduced a stuck-source path. The active interface
disappeared, a second interface took its ordinal, and manual Refresh
completed without waking the control owner to release held notes and
sustain. The regression exited at the RX wake assertion.

The worker now remembers the admitted WinMM interface identity. Manual
Refresh can retire that source when it is absent from a complete,
identified catalog and the count is stable. Retirement reuses the RX
gate, control-owner release, close confirmation and popup readback. A
WinMM close notification for the active handle also gates admission and
wakes the control owner. The application leaves the input unassigned and
requires an explicit choice after reconnection. [WinMM close notification](https://learn.microsoft.com/en-us/windows/win32/multimedia/mm-mim-close) · [WinMM interface identity](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/obtaining-a-device-interface-name)

An incomplete, oversized or unidentified catalog cannot establish
disappearance. If a driver is silent and the selected device cannot be
shown missing, the operator can select **Unassigned** and refresh after
reconnecting. A driver can delay the worker during a synchronous call.
The existing unconfirmed-close policy retains the callback target and
disables further switching when release cannot be confirmed.

## Combined Windows workload

Run the documented Windows build and then `python tools/test_noju_controls.py debug`
or `python tools/test_noju_controls.py release`. The linked test runs 16
cycles with the actual LVGL popup, AMY and MIDI control path, the existing
WinMM worker, and a mocked driver. Each cycle uses six notes, sustain,
partial note release, a blocked candidate open, a channel change during
that open, late traffic on the prior port, RX and TX traffic, and input
retirement. The final cycle uses manual Refresh after disappearance
while notes and sustain are live. The test checks silence after the
release tail, retained-session handling in the separate WinMM harness,
and a clean stop and restart.

| Measurement | Debug | Release |
| --- | ---: | ---: |
| Measured wall time | 6.159 s | 6.171 s |
| Process CPU time and share of one core | 171.9 ms / 2.79% | 109.4 ms / 1.77% |
| Process private KiB, start / sampled peak / stopped | 6,004 / 6,004 / 5,932 | 6,008 / 6,008 / 5,936 |
| Process handles before and after stop | 129 / 129 | 129 / 129 |
| MIDI messages received / sent | 336 / 16 | 336 / 16 |
| RX / TX queue drops | 0 / 0 | 0 / 0 |
| Render blocks | 1,062 | 1,064 |
| Render execution mean / maximum | 88.0 / 391.5 µs | 43.6 / 457.2 µs |
| Render executions over the 5.805 ms block period | 0 | 0 |
| Maximum observed gap between render starts | 6.534 ms | 6.577 ms |
| Gaps over 1.5 block periods | 0 | 0 |

WinMM worker CPU rounded to 0.0 ms in the Windows thread counters in both
runs. Memory peaks were sampled once per cycle. These are single paced
offline runs, with the harness servicing UI and control work between
render calls. They measure host workload and PCM behavior within that
scope. They do not establish WASAPI output continuity or physical
driver deadlines.

The WinMM queue, disconnection, and retained-session regressions passed.
The native Debug and Release builds and their focused popup, channel and
PCM tests passed. All 15 SDL lifecycle cases passed. Three targeted native
smoke cases passed per configuration, covering audio startup failure,
playback and close during a held note. Playback used system-default
endpoints outside the managed shell sandbox.

## Physical failure investigation

The operator reported that unplugging during an active note left it sounding.
Reconnecting and refreshing produced errors and did not restore operation.
The operator report did not include numeric WinMM errors or callback order.

The diagnostic build used the existing Windows app and instrumented a copy
of the MIDI worker outside production sources. Windows reported build
26300.10253 and the disconnected Arturia KeyStep 32 used Microsoft's
`wdma_usb.inf` driver version 10.0.26100.10248. The app started with
`midiInGetNumDevs() == 0`, no input handle, and audio ready. The separate
catalog watcher also saw zero inputs. With the KeyStep absent, this run
could not capture an open handle across a live unplug and reconnect.
The physical WinMM return codes, callback order, and interface identity
before and after reconnection remain unknown.

### What the host evidence establishes

- **Once the normal loss path gates RX, release does not wait for driver
  cleanup.** A new linked PCM regression blocks the mock inside reset and
  then fails close. It observes the control owner consume the RX fence
  and acknowledge release while reset is still blocked. Held and sustained
  notes decay to silence during that block. After close fails, late input
  stays gated and the worker retains the handle. The Release focused suite
  passed with this regression.
- **Confirmed absence can still depend on prior cleanup state.** A
  characterization run retains an unsuccessfully closed candidate while
  the old input is active. When Refresh subsequently confirms the old
  input is absent, the worker is in `CHANGE_BLOCKED`.
  `retire_missing_input()` checks for `CHANGE_IDLE` before it calls
  `gate_input()`. The run published an empty catalog with the old port
  still admitted. The control owner got no RX wake and the held key and
  sustain remained set. This is a confirmed defect in the mock using the
  current production worker. It has not been tied to the physical run.
- **A silent disconnect followed by the same interface identity can
  go undetected.** A separate characterization modeled silence followed
  by a refresh that found the same interface. The worker kept the old
  assignment and never gated RX. The current code only recognizes loss
  from the active handle's close notification or a complete refresh
  that establishes absence. WinMM documents `MM_MIM_CLOSE` as the
  notification for a handle closed via `midiInClose`. A spontaneous
  USB-removal notification is not guaranteed by that contract.
  [WinMM recording messages](https://learn.microsoft.com/en-us/windows/win32/multimedia/managing-midi-thru)

The blocked-state defect can explain why a confirmed absence fails to
release notes, but it is not evidence that the KeyStep entered that state.
The same-identity run tests a hypothesis, not an observed KeyStep replay.
No production changes were made during this investigation.

### Capture still needed

From an ordinary desktop PowerShell, run
`python .idf/noju-001d3b4-disconnect/run_trace.py`. If needed,
`python .idf/noju-001d3b4-disconnect/build_trace.py` rebuilds the
diagnostic copy from the current worker and existing Release link inputs.
The app records each WinMM call and callback with its timestamp, as well
as the catalog, RX gate, release acknowledgment, close, and admission
state. A separate PowerShell can run
`python .idf/noju-001d3b4-disconnect/watch_catalog.py 90` to capture
catalog identity while the app holds the input.

First repeat unplug → reconnect → Refresh and attempt reassignment.
Record any error before forcing recovery. If the note still sounds,
select **Unassigned** to capture stop, reset, and close. In a separate
run, press Refresh while the cable is still disconnected. Comparing
these passes distinguishes a missed loss signal from a failed release or
retirement after loss was confirmed.

## Physical qualification

The earlier KeyStep acceptance applies to D3B3B. D3B4's disappearance,
reconnection and mixed workload tests use deterministic WinMM inputs.
The Release `--midi-list` probe listed one physical input, **Arturia KeyStep 32**.
Physical disconnection failed operator validation. Two-device switching
qualification remains open.
To check physical loss, hold a note and sustain on the assigned input,
disconnect it, and record what happens before and after pressing
**Refresh**. Reconnect, refresh, and explicitly select the input. Check
that a fresh note plays and that the previous sustain state is cleared.
Record the build identity, device, driver, and whether WinMM reported
the close before refresh.

All R11 qualification and activation gates remain in force.

## D3B4A physical capture

Windows native Release diagnostic, Modula 0.0.0-dev, dirty D3B4 worktree based on `7a849c1205d7eaa2734d1014a8af82012d22e4da`. The existing instrumented executable exercises the current transactional switch. Sequential switching and PANIC are approved design only.

**Capture status, 2026-12-27.** The previous baseline ended with a null live handle and confirmed shutdown. On the new launch, `key-step-20261227-131341.log` recorded a null handle, empty remembered interface, `midiInGetNumDevs() == 0`, revision 1 and zero rows. The independent watcher also sampled zero inputs. Zero here is a device count. Neither physical pass has been captured at this checkpoint. No unplug-time MMRESULT, per-handle callback order, reconnected interface or release acknowledgment can be inferred from startup.

### Operator procedure

1. Use one diagnostic window and one watcher. If already open, use the current window. Otherwise, from the repository root in ordinary desktop PowerShell, run `python .idf/noju-001d3b4-disconnect/run_trace.py`. In a second shell run `python .idf/noju-001d3b4-disconnect/watch_catalog.py 300` if the watcher has expired. It samples every half second and appends changes to `catalog-watch.log`. The app prints its timestamped log path. Keep other MIDI apps closed.
2. **Before each pass**, connect the KeyStep to the same USB port. In the MIDI popup press **Refresh**, select **Arturia KeyStep**, and check the acknowledged assignment. Use the Init sound and the keyboard's transmit channel. Play and release a test note. Then press two different keys, depress sustain, release one key and keep the other key and pedal down until unplugged. Verify both still sound. If assignment or sounding notes cannot be established, record the error and stop that pass.
3. **Pass 1 — Refresh while disconnected.** Unplug USB. Listen for three seconds before touching the popup. Press **Refresh** once while unplugged. Record the sound before and after Refresh, the exact popup text and active assignment. Release the key and pedal while unplugged. Reconnect, refresh, explicitly reselect the KeyStep if available, and try a fresh note and Note Off. Record whether the old sound or pedal state persists.
4. Close the diagnostic normally to capture cleanup. Once it exits, start a fresh diagnostic for pass 2 and repeat step 2. Keep both app logs. If shutdown hangs, record the time and last visible status and stop there.
5. **Pass 2 — Reconnect before Refresh.** Unplug, wait three seconds, release the key and pedal while unplugged, then reconnect to the same USB port. Leave the popup untouched throughout that interval. Note whether sound stops at unplug or reconnect. Now press **Refresh** once, record the exact status and acknowledged assignment, try selecting the KeyStep and test a fresh Note On/Off. If a note is stuck, record the error first, then try **Unassigned** once to capture forced retirement. Close normally.
6. Return the two app log filenames, watcher log and a short note for each pass with approximate times of unplug, Refresh and reconnect, sound changes, UI errors and fresh-note outcome. Logs are under `.idf/noju-001d3b4-disconnect/`.

For analysis, align app and watcher uptime ticks and retain the raw interface strings, ordinal, handles and numeric results. Order the posted and dequeued WinMM messages against each driver call's begin/end, RX gate, owner release acknowledgment, retirement, admission and shutdown. A call with only a begin record has no observed return code. The watcher can see an absence the application never observes. The trace covers the worker's WinMM recording messages and does not capture every Windows PnP notification. Evaluate whether a usable signal reached this implementation in each pass and whether it preceded Refresh or explicit close. Two passes can characterize this driver run only. Physical two-device and R11 qualification remain open.

### Physical result and detection recommendation

The operator heard active notes continue after unplug and release on Refresh. The completed local trace `key-step-20261227-131341.log` identifies the trigger as the application's catalog scan. The diagnostic lacked a native PnP listener. The watcher expired before the playing interval. Reconnection before Refresh was not captured.

| App trace uptime (ms) | Event |
| --- | --- |
| 11939562 | Open and start returned 0. Port 0 was admitted on handle `000001dfa4b5ad20` with WinMM interface `\\?\usb#vid_1c75&pid_0288&mi_00#6&118c224f&0&0000#{6994ad04-93ef-11d0-a3cc-00a0c9223196}\global`. |
| 11968046 | Last recorded callback before Refresh was short MIDI data, channel pressure. No recorded error or close intervened. Physical unplug time was not timestamped. |
| 11973703 | Refresh found zero devices and confirmed the known interface missing. RX closed. The owner consumed the fence and acknowledged note and sustain release. |
| 11973703, continued | Stop and reset each returned WinMM 6 (MMSYSERR_NODRIVER). Close returned 0. The worker then dequeued MM_MIM_CLOSE for the retiring handle and published Unassigned with release acknowledged. |
| 11979578 / 11986234 | Another refresh found zero inputs. Shutdown confirmed no live input. |

**Recommendation for review.** Qualify a Windows device-interface removal notification as the primary signal. Use a window-independent Configuration Manager registration, armed before validating and admitting the input. Match the opaque interface path to the admitted session. The bounded callback should latch loss for that session and wake the existing owner without calling WinMM, enumerating devices, touching AMY or waiting on the worker. Make the latch effective at RX admission and consumption, preserve the existing in-flight release fence, and keep its context alive until callbacks quiesce. A later arrival must never cancel that session's loss or admit a replacement. The WinMM worker retains exclusive cleanup responsibility and the existing close fence and shutdown ordering. Keep Refresh catalog-only. [Configuration Manager registration](https://learn.microsoft.com/en-us/windows/win32/api/cfgmgr32/nf-cfgmgr32-cm_register_notification) · [WinMM interface identity](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/obtaining-a-device-interface-name)

Existing WinMM notifications have no polling cost but provided only an application-initiated close fence here. Periodic identity checks incur recurring queries, can miss removal and reappearance of the same interface between samples, and stall if scheduled on a blocked worker. Polling the audio or UI path would couple those paths to device queries. Native notifications have no periodic scan cost and can preserve a removal event across a quick reconnect. Delivery latency and identity matching still need measurement on the KeyStep. Capture native interface removal and arrival alongside WinMM in both physical passes, including a held key and CC64 sustain. Confirm release before Refresh and while cleanup is delayed, and verify that an unrelated device removal cannot release this instrument. Treat registration failure or an unmappable identity as an explicit monitoring limitation. Never infer loss from a quiet MIDI stream. ESP32 transports can publish the same source-session loss directly from their own transport mechanisms.
### Native notification qualification setup

The D3B4A diagnostic in `.idf/noju-001d3b4-disconnect` supports `build_trace.py --pnp` and `run_trace.py --pnp`. Only the diagnostic copy links Cfgmgr32. It observes interface arrivals and removals across classes so that both the MIDI interface and unrelated USB interfaces can be compared. Each record contains callback-entry uptime, callback thread, action, full UTF-8 path if available, and a completeness flag. Compare a complete path against the WinMM identity at admission using case-insensitive ordinal comparison. A similar USB parent or friendly name is insufficient. Correlate within the admitted session, since a reconnect may reuse the same path.

Registration precedes port open and admission. The OS callback reserves a fixed slot, copies the bounded payload, and publishes the slot with an interlocked operation. It neither logs to disk nor consults the catalog or instrument. The worker prints published records later. Use `entry_ms` for notification timing. The line prefix records drain time and can be much later. The 512-slot capture never overwrites a record. Incomplete paths and overflow invalidate affected comparisons. The worker unregisters outside the callback and outside shared locks, then drains remaining records. Storage lasts for the diagnostic process. An unregister failure leaves quiescence unconfirmed. Windows waits for pending callbacks on unregister, so a future implementation must keep callback state and wake handles valid until successful unregister, even during shutdown or blocked cleanup. [Microsoft unregister contract](https://learn.microsoft.com/en-us/windows/win32/api/cfgmgr32/nf-cfgmgr32-cm_unregister_notification)

Windows Release diagnostic `key-step-pnp-20261227-133446.log` registered successfully (CR_SUCCESS) with zero inputs at startup. An isolated lifetime check separately registered and unregistered the same callback successfully, drained one explicitly synthetic unterminated path with `complete=0`, and reported zero drops. This exercises registration and teardown only. Physical delivery, identity, latency and concurrency still require external device events.

**Operator passes.** From the diagnostic directory use `python mark_pnp.py before-unplug` immediately before physical removal and `python mark_pnp.py after-unplug` immediately afterward. Use distinct labels per pass. With before/after ticks B and A and callback-entry tick E, report a latency interval from max(0, E−A) to E−B ms, subject to Windows tick resolution and correct event identification. An entry before B cannot be attributed to this action. An unmarked unplug yields ordering only.

1. Admit the KeyStep, confirm fresh Note On/Off, then unplug an unrelated USB peripheral. Record its identity and check that another KeyStep note plays and releases under the same assignment.
2. Hold a key and sustain a second note. Bracket unplug, reconnect the KeyStep before Refresh and record both removal and arrival before refreshing. Compare each complete path with the admitted WinMM interface. The observer never releases notes or reassigns a port. Refresh or Unassigned can still be used afterward for recovery.
3. In a fresh admitted session run `python mark_pnp.py stall`. The existing worker logs a diagnostic WinMM count-wrapper begin and pauses for 12 seconds. Bracket a physical unplug inside that window. Compare callback entry and thread ID to worker begin/end, even if the printed event appears after end. This models worker unavailability. A real driver-blocked interval requires a separately observed slow driver call.
4. Close normally, preserve the app log and `pnp-operator.log`, and check unregister result, printed count and overflow. Reopen with `python run_trace.py --pnp` for another pass. No production loss handling or automatic recovery is enabled by this observer.

The completed native capture recorded a full PnP removal path matching the admitted KeyStep interface by case-insensitive comparison. Callback entry was 13001687 ms on thread 28540, worker drain was 13001718 ms on thread 3584, and Refresh was submitted at 13008500 ms. The matching removal reached the process 6.813 seconds before Refresh. The 31 ms interval is callback-entry-to-drain. Cable-to-callback latency remains unknown without an operator marker. Registration and unregistration succeeded and all 14 records were printed with zero overflow. This file contains initial arrival followed by removal. A subsequent arrival before Refresh, unrelated USB removal and a removal during the marked worker stall remain unverified. The separate operator report of silent USB audio after reconnection is recorded under [Windows audio recovery debt](TECHNICAL_DEBT.md#usb-audio-reconnect-during-playback).
## Simplification audit baseline

Modula 0.0.0-dev, native Windows x86-64, dirty D3B4 worktree based on `7a849c1205d7eaa2734d1014a8af82012d22e4da`. The comparison starts with the uncommitted transactional switch. Design approval does not qualify the sequential implementation. Record the same target, configuration, revision, dirty state and manifest after implementation.

| Dedicated production source | Physical lines | Git blob prefix |
| --- | ---: | --- |
| tulip/windows/win_midi.c | 939 | d14f47c3 |
| tulip/windows/win_midi_bridge.c | 160 | 601099e9 |
| tulip/windows/win_midi.h | 90 | 81a2b1cc |
| tulip/shared/modula_ui/midi_input_view.c | 302 | ed2d06e6 |
| tulip/shared/modula_ui/midi_input_view.h | 16 | 3a2fe247 |
| tulip/shared/modula_ui/midi_inputs.h | 42 | 71feef11 |

Use `(Get-Content -LiteralPath $file).Length` and `git hash-object -- $file`. Count comments, blanks, guards and conditional instrumentation in these files. Total **1,549**. Count any new dedicated MIDI source in the after total. Report additions/removals in mixed-purpose files separately so moving code cannot create an apparent saving. Exclude tests, diagnostics and generated files. The unchanged ESP ingress and TX C/header pairs total 741 lines (266 + 71 + 322 + 82).

| Measure | Baseline | Approved direction / estimate |
| --- | --- | --- |
| Source change | 1,549 lines | Estimated 70–120 removed and 80–160 added for the scoped switch, snapshot and loss changes. Comparable range 1,509–1,639. Exclude PANIC, preset and audio work. |
| Worker phases / changes on successful assigned A → distinct B | 13 named enum phases / 12 phase changes, idle to idle | About 8 logical phases / 7 top-level changes. Afterward count actual named phases and trace the same route. List driver substeps separately on both sides, including any hidden in helpers. Exclude wait-loop repeats. |
| Input handles | Four role fields, at most two concurrently owned inputs | One concurrently owned input, including failed-start cleanup. Count pending callback fences separately. |
| Persistent fixed payload | 2 × 256 × 8-byte RX/TX records = 4,096 B. Key and pedal masks = 258 B. Published and UI catalogs = 2 × 4,232 B. | Preserve capacities. Report new identity, generation and notification state separately. A separate 512-WCHAR identity copy would cost 1,024 B before metadata. |
| Worker stack | Catalog + interface table + active identity = 4,232 + 32,768 + 1,024 B, excluding other locals and padding. | Repeat the same field calculation. Separate stack storage from static data and process memory. |
| Runtime resources | One MIDI worker, two queues, up to four MIDI events and four relevant SRW locks including AMY control. No per-message heap allocation in switch/queue code. Up to 33 popup rows. | Preserve these counts. Budget one Windows PnP registration and a bounded loss latch. OS and LVGL heap costs remain unmeasured. Exclude the diagnostic recorder. |
| Platform scope | WinMM/Win32, SDL/LVGL, AMY. ESP has three 128-byte ingress rings and two 32-record TX rings. | Cfgmgr32 on Windows only. Preserve ESP transports, their locks and completion ownership. |

Run the pinned `.idf/host/w64devkit/bin/size.exe` on the native Release objects under `tulip/windows/build-standard/native/release/tulip/obj/tulip`. The existing objects reported text/data/bss bytes of **10,632/8,848/0** for `windows/win_midi.o`, **1,436/336/0** for `windows/win_midi_bridge.o`, and **4,692/448/0** for `shared/modula_ui/midi_input_view.o`. Totals are **16,760/9,632/0**. These are historical object measurements, without a fresh rebuild tying them to the dirty source manifest. Compare like Release flags and object scope, including newly split objects. Report peak process memory and handle counts separately using the same 16-cycle workload in the combined Windows workload section. Object sections, field sizes and process peaks describe different quantities.

## Three remaining physical checks

Use one diagnostic window. In a second PowerShell window open `C:\WORSPACE\tulipcc\.idf\noju-001d3b4-disconnect`. If the diagnostic has exited, launch `python run_trace.py --pnp` from a separate window. Select the KeyStep and confirm an audible Note On and Note Off before each check.

1. **Unrelated removal.** Hold a KeyStep note and unplug a spare USB peripheral such as a mouse. Leave the audio interface connected. Release the note and play another. Record the peripheral, continuity and displayed assignment. The removed paths must differ from the admitted KeyStep interface.
2. **Reconnect before Refresh.** Hold one key and sustain another. Run `python mark_pnp.py before-unplug`, unplug the KeyStep, then immediately run `python mark_pnp.py after-unplug`. Release keys and pedal while disconnected. Reconnect to the same port before pressing Refresh. Record audible behavior. Verify matching removal and subsequent arrival precede Refresh, and calculate the bracketed latency as described above. This diagnostic observes events only.
3. **Worker unavailable.** Restore a fresh working assignment (close normally and relaunch if necessary). Run `python mark_pnp.py stall`. When the diagnostic prints the 12-second wrapper begin, unplug the KeyStep during the pause. The matching callback's entry time must fall between worker begin and end, on a different thread. Later log printing is expected. This tests a deliberate worker stall. A genuinely stalled driver call remains a distinct condition.

Close normally after the final check. Preserve each timestamped app log and `pnp-operator.log`. Record any failed precondition. Check complete identity paths, successful unregister, and zero overflow before marking a pass. Physical two-MIDI-device switching and all R11 gates remain separate.

## D3B4A final physical results

The 2026-12-27 run used the diagnostic observer and the transactional Windows worker. Times are Windows uptime in milliseconds. The full, complete removal and arrival paths in slots 12, 17 and 26 match the WinMM interface at admission (lines 37 and 4954) by case-insensitive comparison. Registration and unregistration returned 0. All 37 reserved PnP records were printed, with zero overflow.

| Scenario | Verdict | Correlation |
| --- | --- | --- |
| Unrelated USB removal | PASS | The USB print device `VID_04E8&PID_330F` disappeared at 15177937 and again at 15224906. Its paths differed from the KeyStep. On the original KeyStep assignment, pitch 62 had Note On at 15171859 and Note Off at 15222781 across the first removal. Fresh Note On/Off for pitch 64 followed the second removal. No RX gate, release fence or reassignment intervened. This establishes MIDI continuity at RX. The trace contains no audio recording. |
| KeyStep unplug and reconnect before Refresh | PASS | The active interface disappeared at 15258562 and returned at 15272671. Refresh followed at 15279359, 6,688 ms after arrival. Markers 15240750 and 15261250 bracket the unplug. Cable-to-callback latency is bounded only to approximately 0–17,812 ms at this marker precision. The earlier 15051781 marker predates the session and is excluded. |
| KeyStep removal during simulated worker stall | PASS | Operator stall marker 15295593. Worker 28048 entered the wrapper at 15295625 and returned at 15307640 with zero inputs. The matching removal callback entered on thread 27784 at 15301359, 5,734 ms into the stall and 6,281 ms before the worker drained its record. |

Local evidence under `.idf/noju-001d3b4-disconnect` (SHA-256):

- `key-step-pnp-20261227-141158.log` — `897b8e934823af781161661820081308a73884dacb82ee2739893307354ce677`
- `pnp-operator.log` — `f9164cb5efa7d2db8bad52a94aa3c143f9c4d1c3d85b1aa9367bda5d6eaee322`

The evidence qualifies the observation mechanism for this host and device. Automatic release of notes and sustain awaits production implementation and PCM/listening qualification. Exact physical latency and behavior inside a genuinely hung driver were outside the measured evidence. No physical scenario needs repeating for D3B4A. Two-device and R11 gates remain open.

## D3B4B sequential switching

The operator accepted physical transitions with the Arturia KeyStep as a group. No individual checklist verdicts were supplied. Final review found no blocker to the sequential switch. The eleven phases retain separate stop, reset, close, open, verification and start steps so the worker can process callbacks and check shutdown between steps.

Native Windows x86-64, Modula 0.0.0-dev, dirty task tree based on `7a849c1205d7eaa2734d1014a8af82012d22e4da`. A stale or ambiguous selection rejected before cutover preserves the assignment. A valid handoff closes old RX, makes the popup show Unassigned with a pending request, and waits for the control owner to acknowledge note and sustain release before stop/reset/close. The worker opens the replacement after the close fence. Open, verification or start failure after cutover leaves Unassigned. Failed close retains the resource and blocks selection. The release envelope may continue after acknowledgment. Notes arriving before admission are discarded. There is an intentional gap between assignments.

The implementation preserves D3B4's manual Refresh loss detection until D3B4C can provide independent native PnP loss. That fallback still depends on the worker and a catalog scan that observes the absence. Physical unplug/reconnect recovery, cable-to-release latency and actual two-device switching with the new implementation remain unqualified.

| Comparable measure | D3B4A baseline | D3B4B |
| --- | ---: | ---: |
| Physical lines in the six dedicated files | 1,549 | 1,514, with 125 additions and 160 deletions |
| Named phases / changes on successful A → B from idle to idle | 13 / 12 | 11 / 11 |
| Input handle roles / maximum simultaneous ownership | 4 / 2 | 1 / 1 |
| Dedicated Release objects, text / data / bss | 16,760 / 9,632 / 0 B | 16,768 / 9,616 / 0 B |
| Same-input Release executable, text / data / bss | 5,236,512 / 50,608 / 3,072 B | 5,236,504 / 50,576 / 3,072 B |
| Same-input Release executable on disk, with debug symbols | 11,815,892 B | 11,815,284 B |
| MIDI worker, queues, maximum MIDI events, relevant SRW locks | 1 / 2 / 4 / 4 | 1 / 2 / 4 / 4 |

The binary comparator relinks the current Release response file with only the captured baseline worker substituted, compiled with the pinned GCC Release code-generation flags. It reproduces the baseline worker section sizes. The file size includes debug records and is distinct from loaded footprint. The fixed RX/TX payload remains 4,096 B, key/pedal masks 258 B, the two persistent catalogs 8,464 B and the worker's catalog/interface fields 38,024 B. The switch record loses three handle roles and its temporary display-name buffer. No new allocation, event, lock, application thread or platform dependency was introduced.

The successful route is idle → identify → release acknowledgment → stop → reset → close → close fence → open → verify → start → admission fence → idle. Verification around open and start and the final message fence remain separate from resource ownership. Catalog/status readback now uses one snapshot. The split catalog and port accessors and the duplicate acknowledged port were removed.

Windows Debug and Release builds and their linked NOJU/popup, channel and PCM regressions passed. The standalone WinMM harness passed the transition, stale identity, open and start failure, deferred close, reused handle and shutdown-during-open tests. Separate retained-close, late RX, unconfirmed retirement and manual disconnect cases passed. The PCM regression confirmed silence while reset was blocked after owner acknowledgment, with a subsequent failed close. All 15 display/lifecycle cases and three native smoke tests per configuration passed, including scripted playback with Windows default endpoints and close during a held note. An initial overlapping build and test hit a shared SDL DLL copy conflict. Sequential reruns completed successfully.

| Paced 16-cycle mocked workload | D3B4A Debug / Release | D3B4B Debug / Release |
| --- | --- | --- |
| Process share of one core | 2.79% / 1.77% | 2.03% / 1.78% |
| Private KiB, start / sampled peak / stopped | 6004 / 6004 / 5932 and 6008 / 6008 / 5936 | 6000 / 6004 / 5932 and 6024 / 6024 / 5952 |
| Render execution mean / max | 88.0 / 391.5 µs and 43.6 / 457.2 µs | 88.0 / 536.9 µs and 53.3 / 757.1 µs |
| RX / TX / drops per run | 336 / 16 / 0 | 336 / 16 / 0 |
| Handles before / after | 129 / 129 in both | 129 / 129 in both |

Both D3B4B runs completed without render execution exceeding the 5.805 ms block period. The memory and timing figures are samples from offline runs. The blocked-open interval now starts after release, so it exercises the same workload with different musical ordering. These results do not establish hardware audio deadlines. PANIC, preset transitions, audio recovery and ESP32 changes remain separate. All R11 gates remain in force.

## D3B4C native removal handling

Modula 0.0.0-dev, Windows x86-64, dirty branch `modula/noju-001d3b4c` based on `fb395889f25134f212c708d1477b31866695aa1f`. The operator accepted the integrated physical behavior as a whole. No itemized physical results were supplied. The worker registers a Windows Configuration Manager interface listener before opening the selected input. The callback compares the complete interface path case-insensitively, latches removal, revokes RX, clears old queued events and wakes the existing control owner for release. Arrival cannot undo loss. Refresh only updates the catalog. The worker retains the single WinMM handle and waits for the existing release acknowledgment before retirement. It unregisters outside shared locks before reusing callback storage. Failed unregistration blocks reuse and shutdown retries cleanup. The listener adds no polling, application thread or queue.

Popup assignment needs a usable unique ID and successful registration. The legacy explicit startup index can still open an input lacking a queryable ID, with a diagnostic warning that removal monitoring is unavailable. The Windows build links the system Cfgmgr32 library. Physical latency and two-device qualification remain open.

### Host validation

Debug and Release builds passed. The standalone WinMM harness passed its default suite and `--input-disconnect`, `--input-change-unconfirmed`, `--retained-close` and `--late-rx-retained-input`. The mocks cover unrelated removal, case-insensitive identity, duplicate removal, arrival before retirement, loss during open, catalog-only Refresh, registration failure, unconfirmed unregister and shutdown retry. A first regression exposed an unintended catalog revision change on open failure. The corrected version preserves that revision and passed the immediate retry case.

Both linked control suites passed. With a mock count call already blocked, the callback gated a held note and a pedal-sustained note. The owner acknowledged release and rendered PCM decayed to silence before the count call resumed. Silence persisted through blocked reset and failed close. The 16-cycle runs each processed 336 RX and 16 TX messages with zero drops, 129 handles before and after, and zero render executions over the block period. Debug / Release maximum render times were 529.8 / 430.5 µs. All 15 display/lifecycle cases and three Release native smoke tests passed. The normal Release app opened the detected Arturia KeyStep 32 via `--midi-in 0`, reported readiness, and exited normally with zero driver errors. Scripted playback ran separately because test mode excludes physical input.

### Operator validation

From the repository root, run `tulip\windows\build-standard\native\tulip.exe -d -1 -C -1`. Release SHA-256 is `9d11c2b567d72e137473ab1baf283fd4e3775a84de07f317380f0ff81ddb78a3`. Keep the audio interface connected.

1. Select the KeyStep in the popup. Play two keys, depress sustain, and release one key. Unplug the KeyStep with the other key held. Listen for release of both notes without touching Refresh. Check for Unassigned and disconnected feedback.
2. Reconnect before Refresh. Confirm that fresh notes stay silent until explicit selection. Refresh, select the KeyStep, and verify fresh Note On/Off with the pedal up.
3. With a KeyStep note held, unplug a spare unrelated USB peripheral. Confirm normal playback and Note Off, then close normally. Record any stuck sound, selection error or shutdown delay.

The earlier diagnostic qualification covered notification delivery. The steps above are a procedure only. All R11 qualification and activation gates remain in force.

### Final review and rerun

No merge blocker found. Matching removal gates the session before musical release. Driver retirement cannot delay that release. Reattachment needs a new explicit selection. Shutdown retains resources if either callback lifetime or handle closure remains uncertain.

The focused WinMM and retention cases, Debug and Release builds and linked controls, 15 display and shutdown cases and seven Release native smoke tests passed. The linked Release workload delivered 336 RX and 16 TX with zero drops and no render overruns. These automated checks do not establish physical timing.

# NOJU-001D3B1 MIDI input discovery and status

Windows x86-64, Modula `0.0.0-dev`, GCC 15.2.0, dirty task branch based on
`4c12ef96a2910c6ee8fd2bcd781bf0caddacaeaa`. The operator accepted physical
MIDI playback, device listing, active port identification and refresh.

## Modula MIDI ownership

Select the **MIDI In** field to see the opened input and a read-only device
list. **Refresh** queries WinMM without reopening ports or changing routing.
The field shows the input name, **Unassigned**, or **Unavailable**. If the
opened handle has no readable name, the header shows its input number. The
list distinguishes a failed capability query from an empty scan, and reports
truncation beyond the first 32 WinMM entries. The CLI still lists every
queryable port and accepts the same startup arguments.

The SDL/LVGL owner submits a refresh flag and reads cached state. The
existing WinMM worker handles the driver calls and publishes after the
scan, with RX and TX batches ahead of each individual query. The active
name is queried from the opened input handle, which prevents a recycled
enumeration ordinal from relabeling that session. Active state follows the
worker's input-ready flag. The scan reports discovery results and does not
establish whether a device can be opened or whether an established handle
still has a physically attached device. [WinMM MIDI input capabilities](https://learn.microsoft.com/en-us/windows/win32/api/mmeapi/nf-mmeapi-midiingetdevcapsw)

The desktop uses the same WinMM worker entry point for discovery-only
sessions. Compared with the prior unassigned startup, that means one
resident MIDI worker with no open ports. Sessions with configured ports
retain their existing worker count. Discovery-only readiness is optional
for audio startup. A slow driver query can delay later messages on the
WinMM worker until that call returns. It runs outside AMY and LVGL, and
no MIDI driver call, discovery lock or catalog copy was added to audio
rendering. R11 activation and qualification gates still apply.

## Windows validation and resource impact

- Debug and Release built with the documented Windows wrapper. Both passed
  all seven native smoke tests, including playback, and the focused NOJU
  control and MIDI panel test. Legacy CLI enumeration reported an
  Arturia KeyStep 32 input and two outputs.
- The real WinMM probe opened input 0, acknowledged **Arturia KeyStep 32**
  from its handle, refreshed the catalog with the port still active, and
  closed it with zero driver errors. The probe used no external MIDI output.
- The mock WinMM run covered unassigned discovery, empty and oversized
  catalogs, failed capability lookup, stable active identity during a
  blocked refresh, delivery of the queued note after the query, quiesce,
  and retained sessions after failed close. All 15 display and shutdown
  cases and the checked AMY/NOJU regression passed.
- Debug and Release rendered 366 and 361 paced offline blocks during the
  six-voice workload with live UI edits and refresh requests. All six
  voice onsets remained intact through sustain. No render execution
  exceeded 5.805 ms. Observed maxima were 1.184 ms and 0.311 ms. Whole
  probe CPU was 7.5% and 7.6% of one core for those runs. These are offline
  process measurements, with no physical deadline claim.
- The discovery-only worker used 173,328 reported thread cycles in one
  idle second. In 64 synthetic refreshes of 32 entries it used 26.6 million
  cycles total, about 416,000 per scan. Windows thread CPU time rounded
  to zero for both samples, and 15.59 ms mean wall time per scan includes
  the test polling interval. Driver latency can vary.
- Compared with the pre-task Windows Release executable, linked text
  increased by 3,660 bytes and data plus BSS by 13,360 bytes, chiefly
  fixed catalog and display buffers. The MIDI view allocated 1,711 bytes
  during construction. Showing 32 mock devices added 41 live bytes over
  the first acknowledged frame. All tracked LVGL allocations were
  released on teardown. The reusable WinMM worker uses the existing
  executable defaults of 2 MiB virtual stack reserve and 4 KiB initial
  commitment, with approximately 4.2 KiB of additional scan storage on
  its stack. That reserve applies to the discovery-only worker when no
  port is open.

The Release object sections account for the 13,360-byte static increase.
The published WinMM catalog and SDL snapshot each occupy 4,256 bytes
after section alignment. The view occupies 4,704 bytes, including the
4,608-byte formatted list buffer. The lock, revision, request flag, worker
ID and discovery flag occupy 80 aligned bytes. The remaining 64 bytes
are the net linked data overhead. The scan's worker stack storage and
LVGL allocations are separate from this figure.

The native R11 component explicitly selects `native_ui.c`. The default
and qualification build graphs contained 1,273 and 1,276 compile entries
respectively and included none of the desktop discovery or view objects.
The shared MIDI catalog header declares types only. No discovery catalog,
list buffer or WinMM worker is instantiated on R11. This was a build
graph and source check.

## Follow-on review

- **D3B2 runtime switching.** Define a Modula request and acknowledgement
  around an explicit port choice. Resolve the choice against a fresh catalog
  and version the RX handoff so late messages from a retired session cannot
  reach the replacement. Close ingress to the old session, coordinate held
  note and sustain cleanup with the control owner, and publish the new
  active port only after readiness. Define failure recovery for open, start,
  stop and close, including unavailable status if no input can be confirmed.
  Validate switch and shutdown races with held notes, sustain, and blocked
  driver calls. Preserve the startup CLI and the render path.
- **D3B3 routing and channel configuration.** Confirm the exact scope before
  implementation. Keep channel assignment and filtering in Modula's MIDI
  routing state with owner acknowledgement. Define channel and system
  message behavior, note-off and pedal handling across configuration
  changes, and source-specific cleanup. Use backend-provided port identity
  and capability data so native R11 can join after qualification. Treat
  hotplug automation, persistence and MIDI Learn as separate decisions.

Neither follow-on is implemented in this change.

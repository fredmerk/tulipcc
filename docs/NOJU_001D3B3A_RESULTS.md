# NOJU-001D3B3A · Windows runtime MIDI input switching

Modula `0.0.0-dev`, Windows x86-64 Debug and Release, GCC 15.2.0.
The builds used the dirty task branch based on
`6b65a7faa15be9a53205bdee63721237757cfbd1`. The operator accepted D3B3A
for offline development subject to the final review recorded here.

## Final review

- The existing WinMM worker owns every input handle. A candidate is
  opened, checked and started with RX admission closed. Open and start
  failure leave the previous assignment live. Successful selection
  gates and flushes the old RX queue. The control owner finishes any
  dequeued message, lifts sustain, releases held voices, and acknowledges
  release. The worker confirms the old close and its close notification
  before publishing the new assignment. Unassignment uses the same
  release and retirement path.
- WinMM ordinals apply to a completed catalog of at most 32 inputs.
  Runtime assignment requires a queryable, unique interface identifier.
  Unsupported IDs and duplicates, including case-only variants, are
  rejected. The worker rechecks the catalog and the candidate around open
  and start. WinMM opens by ordinal, so these checks cannot make physical
  topology changes atomic. A rejected selection may require manual refresh.
- The worker filters notifications by admitted input handle. It consumes
  the old close notification before allowing reuse and processes the
  candidate admission marker in thread-message order. The close fence
  relies on the WinMM callback contract. A missing close notification
  blocks further changes after five seconds. Failed closes retain the
  callback target and unconfirmed handles.
- Shutdown closes admission ahead of owner teardown and cancels pending
  changes. A blocked driver call can delay the MIDI worker. Driver calls
  run outside shared locks. UI submission and readback use try-locks, and
  the control owner uses the existing event wait and bounded queue
  copies. The render callback does not wait on a device change. Shutdown
  retains the existing responsive, message-pumping wait for release.

## Validation and limits

- The deterministic WinMM suite passed all three transitions, stale and
  duplicate identity rejection, open and start rollback, close ordering,
  handle reuse, late callbacks, unconfirmed release, and cancellation
  during a blocked open. The retained-input and retained-output cases
  passed in separate processes.
- The focused Debug and Release regressions linked the real AMY and MIDI
  bridge with mock WinMM calls. PCM remained audible during blocked open.
  Sustained and held notes released to silence after the switch and after
  unassignment.
- The native Windows Debug and Release builds, seven smoke cases per
  configuration, and all 15 SDL lifecycle cases passed during D3B3A.
  Playback smoke required the system-default endpoints outside the
  managed shell sandbox. The identity hardening in final review was
  checked with the WinMM suite, both Windows builds, and both focused
  Debug and Release runs.

Physical switching between two devices remains unverified. These host
results do not qualify physical WinMM drivers, audio deadlines or R11.
All R11 qualification and activation gates remain in force.

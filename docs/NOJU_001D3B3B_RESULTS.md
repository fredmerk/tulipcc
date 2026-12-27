# NOJU-001D3B3B · MIDI input selection in the Windows popup

The existing MIDI popup lists **Unassigned** and the manually discovered
input devices. It keeps the worker-acknowledged device visible during a
pending change and reports rejection, driver failure, or unconfirmed
release. SDL reads the catalog and transition status together. Only the
existing WinMM worker calls the driver. A refreshed list can reuse an old
ordinal for a different device. The popup keeps the acknowledged device
name and highlights a row only when it belongs to the acknowledged catalog.

The review builds use Modula `0.0.0-dev`, Windows x86-64, GCC 15.2.0,
and dirty base `9d7bc2859fb1d1eada6622ab3b5c9f457d2b4a5d`.
The local Release test bundle is under `.idf/noju-001d3b3b-smoke/release`.
Its `tulip.exe` SHA-256 is
`ca5acd677bc5df54c3355e223294da471591afb0eccec95bc8a466a208e0b338`.

## Host validation

- Native Windows Debug and Release built with the documented wrapper.
- In both configurations, the focused UI tests used the real popup,
  WinMM worker and AMY bridge with a deterministic driver. Pointer
  actions exercised assignment, switching and unassignment, pending
  readback, stale and failed selection, and PCM release. The popup could
  be closed and reopened while the driver was blocked. The tests also
  covered manual refresh, an ordinal reused by another device, and
  disabled selection after unconfirmed release.
- The WinMM queue and retained-session regressions passed. All 15 Windows
  SDL lifecycle cases passed.
- All seven smoke cases passed in each configuration using system-default
  audio endpoints outside the managed shell sandbox.

## Human acceptance

The operator reported that physical validation with an Arturia KeyStep
passed and accepted D3B3B. This records the single-device result.
Physical two-device switching remains open.

Final review checked that request, catalog and acknowledged state stay
coherent across refresh and ordinal changes. Pending and failed requests
leave the popup responsive, and the worker and control owner keep their
existing responsibilities. The reviewed implementation is the one
covered by the host tests and Release bundle above.

## Remaining physical two-device validation

Use the native Windows Release build from this task. Start with two
supported WinMM MIDI input devices connected and a working Windows playback
endpoint. Use channel 1 on both devices, or select Omni. Run the app without
`--midi-in` so the first assignment exercises the popup. Record
`tulip.exe --build-info`, the Windows version, both device names and driver
versions, the playback endpoint, and the channel setting. If the app is
launched directly, keep the Release executable and its SDL2 DLL together.

| Case | Action | Expected observation |
| --- | --- | --- |
| Assign from Unassigned | Open the MIDI popup, refresh if needed, and select device A. Play A and B. | The popup acknowledges A. Only A plays. |
| Switch A to B with held notes | Hold a key on A. With sustain down, play and release a second key. Select B, then play a fresh note on B after acknowledgment. | A’s notes decay through the patch release. B sounds after acknowledgment. The previous assignment remains visible during any pending indication. |
| Late events and repeated changes | After B is active, release A’s keys and pedal and play on A while holding the same pitch on B. Repeat the switch in the opposite direction. | A’s late traffic has no effect on B. Both directions settle to the correct selection without stuck notes or sustain. |
| Unassign and reassign | Hold a note and pedal on the current input, select **Unassigned**, then reassign and play a fresh note. | The old sound releases, both keyboards are ignored while unassigned, and the reassigned input plays. |
| Stale or unavailable selection | With A active, disconnect inactive B after discovery and select its stale row. Observe the result, reconnect B, and use **Refresh** before retrying. If a second application can hold B exclusively, also try selecting it while busy. | The popup reports rejection or failure. A stays active on candidate failure. Manual refresh updates the list. |
| Responsiveness and quit | During repeated switches, open and close the popup and move the master-volume control. Close the window with a held note, and during a pending change if the driver makes one observable. | The UI continues to respond and audio rendering continues through reconfiguration. Shutdown cancels a pending change and follows the existing WinMM lifecycle policy. |

Record pass, fail, or unobserved for each case, including any audible click,
dropout, stale event, or stuck note. Very fast switches may complete before
the next visible frame. The deterministic tests cover the pending and
blocked-driver cases independently of driver speed.

Physical two-device switching remains unverified. These steps do not
qualify ESP32-S3 TULIP4_R11. All R11 qualification and activation gates
remain in force.

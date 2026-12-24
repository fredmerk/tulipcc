# M1-012B3C-2b — Standalone R11 audio validation

**Status — standalone target validation passed on December 23, 2026.**
The original flash was restored and the operator confirmed normal Tulip
operation after a manual reset. This evidence is included in the conditional
development acceptance recorded in the [later integrated consolidation](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review).
Full qualification and production audio activation remain open.

## Session identity and evidence

| Item | Recorded value |
| --- | --- |
| Target | TULIP4_R11, ESP32-S3 revision 0.2; COM7; MAC `90:e5:b1:ca:d1:14` |
| Repository | `modula/m1-012b3c-native-audio-integration`, Git `007a1dcfa21a5112c4eea53741fa1c54ef1b5350`; `tulip-windows-baseline-57-g007a1dcf`; Modula `0.0.0-dev` |
| Session worktree | Pre-existing modified MicroPython submodule and untracked `.vscode/settings.json`; no production source changes |
| Tools | Native Windows, pinned esptool 4.14.0 and ESP-IDF v5.4.1; 115200 baud for full transfers |
| Test image | Existing `amy_r11_audio_test`, 963,216 bytes, SHA-256 `89286d9f2e4a35e95348e1f39196b6d19ef6580d076d8dc30f1d431143fde140`; ELF SHA-256 `76fdc5640a02db4324043d253cfc2043d46734272d9b1dad686ffe8f0ae1db79` |
| Security and flash | Security flags zero; secure boot and flash encryption disabled; secure version zero; ordinary download enabled; 32 MiB octal flash, manufacturer `c2`, device `8039`, 3.3 V |
| Installed bootloader | SHA-256 `51883a24c23e81a0944a6b720dd7a84fca776c6d9cb42b5c789d1037b9cb17ce`; valid image checksum and digest. The exact identity received explicit approval for this session only. The general planner allowlist was unchanged. |

The ignored local evidence directory is
`tulip/esp32s3/build/m1-012b3c1c/device-20261223-141134-463/`.
It contains the independent backups, pre-write baseline, plan, payloads,
write logs, complete pre-boot and post-test readbacks, restored readback,
`log.amy_r11_audio_test.20261223184054.txt` and `test-measurements.txt`.
Flash dumps are private device data. The source of normal Tulip operation
below is the operator's confirmation, not a separate product boot transcript.
The reviewed [B3C-1c procedure and test criteria](M1_012B3C1C_RESULTS.md)
describe the test image and its limits.

## Target results

The monitor captured the correct project banner, the `BEGIN` marker, all
the following cases and both final PASS markers in one boot. The observed
ROM banner was at 18:40:54 and the final marker at 18:40:57, within the
60-second observation limit. There was no second test boot. The SDK's
injected allocation, initialization and PM-lock error messages were expected;
no panic, assertion or watchdog message appears in the captured transcript.

| Case | Observed result |
| --- | --- |
| Public SDK DMA descriptor and buffer pointer allocation faults | Both injected OOM cases passed, including pointer cleanup, bounded mutex acquisition and subsequent channel deletion/reacquisition. |
| Public SDK PM-lock allocation fault | Passed; channel cleanup, mutex acquisition and new-channel retry passed. |
| First-block readiness | Pre-submission not-ready and complete first I2S submission checks passed, including channel configuration. |
| Core allocation | Fault points 1 and 3 passed, with cleanup and successful restart/stop. |
| Backend acquisition | TX acquisition, channel enable and fill-task creation faults passed, including retirement of the suspended render worker and subsequent restart. |
| First submission short write | Error propagation, single notification, task/core cleanup and subsequent restart passed. |
| Cooperative stop | Acknowledged stop, suspended-task deletion, cleared ownership, core unpin and repeated stop checks passed. |
| Runtime short write | 39 submissions were recorded; readiness revocation, one notification, retained core, stop and release checks passed. |
| Juno render stall and recovery | Nonzero signal submission, timeout, retained resources and bounded release passed; recovery to shared Juno after quiescence passed. |
| Heap cleanup | Heap integrity and the 1,024-byte cumulative free-space tolerance passed after the fault and recovery groups. Warm-baseline and released free values were identical for all three capabilities. |
| Terminal ambiguous driver OOM | Intentional retained core/channel and terminal recovery state passed, with no audio tasks and heap integrity intact. This last case intentionally retained resources until reset into ROM. |

## Measured timing and heap

Values are microseconds and are observations from the instrumented standalone
test, not production deadline guarantees. The initial READY was 29,282 us;
the subsequent READY values were 29,694, 28,770, 29,271, 29,660, 29,533,
29,204 and 29,589 us. Initial STOP was 1,947 us with six submissions,
maximum write 5,604 us, maximum submission interval 5,809 us and maximum
half-render times 91/23 us on cores 0/1. The six startup-fault restart STOP
times were 1,705, 1,704, 1,705, 1,705, 1,705 and 1,704 us; each had three
submissions, maximum write 15 us and maximum interval 218 us. Their maximum
core 0/1 render times were respectively 92/23, 92/23, 92/23, 92/23,
92/24 and 94/24 us.

The runtime short-write observation recorded STOP 806 us, 39 submissions,
maximum write 5,608 us, maximum interval 5,809 us, and core 0/1 half-render
maxima 92/23 us. The fault callback occurred 283 us after the fault was
armed, and the owner observed it 19 us later. During
Juno signal submission the core 0/1 maxima were 498/107 us and maximum
submission interval was 11,491 us. Retained-resource release took
1,099,487 us. Render times exclude the intentional gate wait.

Heap values are bytes, shown as free / largest block / minimum free since
boot. Internal 8-bit and DMA capabilities overlap and must not be added.

| Stage | Internal 8-bit (`804`) | Internal DMA (`808`) | PSRAM (`400`) |
| --- | --- | --- | --- |
| Boot | 358900 / 294912 / 358900 | 351396 / 294912 / 351396 | 15857280 / 15728640 / 15857280 |
| Running | 316260 / 253952 / 316260 | 308756 / 253952 / 308756 | 15763780 / 15728640 / 15763780 |
| Warm baseline | 358760 / 278528 / 316260 | 351256 / 278528 / 308756 | 15857280 / 15728640 / 15733836 |
| Released after each fault/recovery group | 358760 / 278528 / 316260 | 351256 / 278528 / 308756 | 15857280 / 15728640 / 15733836 |
| Terminal intentionally retained | 345800 / 278528 / 316260 | 338296 / 278528 / 308756 | 15764456 / 15728640 / 15733836 |

## Flash and restoration

Two new independent 32 MiB backups and the fresh pre-write baseline were
byte-identical. The active stable slot was OTA 1. Both esptool write logs
show the approved sector range `[0x3a0000, 0x48c000)` (966,656 bytes),
report verified data hashes and remain in the bootloader. The test payload
SHA-256 was `d04f248a451ebe82dabcf036a2337216e9e89b94f1079ebac211b2d428036208`;
the restoration payload was
`9ea93ad6fe896e2507a67246adf1459f2bc4fde9e65c99b3813330f2c8e7c3ba`.
The original tail beyond the test image within the last sector was preserved.

The full pre-boot and post-test snapshots are byte-identical to each other,
contain the exact test payload in the approved range and match the original
everywhere else, including protected flash and OTA metadata. Their SHA-256
is `a33f608ee162972c4e01993ada66a889b2593476e517d3026d7808c52e31cddb`.
After restoration, all 33,554,432 bytes matched both independent original
backups and the pre-write baseline; each has SHA-256
`e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa`.
The operator subsequently confirmed that the original Tulip firmware
started and operated normally after one manual reset.

Opening the timestamped IDF monitor with `--no-reset` nevertheless triggered
the test boot before a manual reset. Logging was enabled at monitor opening
and captured the single boot and its final markers. The cause of the reset
was not established; future procedures must not assume `--no-reset`
prevents a boot on serial-port opening.

## Read-only flash transfer benchmark

The earlier benchmark read `[0x0, 0x100000)` twice per speed, stopping at
the first failure. At 115200 baud the reads took 95.692 and 95.654 seconds
(10.70 and 10.71 KiB/s including command/connection overhead) and both had
SHA-256 `db3a497289cd49947ce8ecb6dbd158ce09b4f47a305a2e7cf82fc7a258aaaf5b`.
The first 230400 read failed after 26.353 seconds at about 50%: esptool
expected `0x1000` bytes and received `0xfee`; no complete hash was produced.
The second 230400 read and 460800/921600 were not attempted. The highest
successfully tested benchmark rate was 115200. The raw logs are in
`tulip/esp32s3/build/m1-012b3c2b-benchmark/device-20261223-140518-174/`.
This standalone session used independent full backups and restoration checks
to verify byte-identical restoration of the full flash.
For future development sessions, use the [B3C-2c app-only procedure](M1_012B3C2C_VALIDATION.md).

## Remaining requirements

- Capture the I2S waveform, clock and post-fault silence externally and
  establish the supported interrupt and real-time margins. The standalone
  run supplies software evidence from the instrumented 200 ms observation.
- The later integrated run supplies coexistence, bounded-lock and lifecycle
  evidence within the accepted development scope. The activation prerequisites
  are tracked in the [technical debt register](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation).
  Overload and external-producer ownership remain open. External MIDI, AMY
  file hooks and OTA confirmation remain inactive. Production audio stays
  OFF by default.

This documentation review did not rebuild, rerun target tests, access the
hardware, flash, change production source, commit or push.

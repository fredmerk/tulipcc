# M1-004 — Native lifecycle

The task branch is `modula/m1-004-native-lifecycle`. The build base is
`c4b17c04d6350b7aebab0d499230c4eb829c6878`, with lifecycle changes and
existing MicroPython worktree edits. Both Windows binaries report
`windows-x86_64`, VERSION `0.0.0-dev`, and `dirty=true`. The firmware
targets `TULIP4_R11` on ESP32-S3 using ESP-IDF 5.4.1 and reports
`tulip-windows-baseline-10-gc4b17c04-dirty` through the ESP-IDF project
descriptor. The Git dependency pins, VERSION, licenses and notices were
preserved. The inventory check passed for 256 assets, 84 recursive Git
dependency entries and two direct Git links.

The [M1-004A audit](audit/M1_004A_ARCHITECTURE.md) and its exporter match
the blobs on `modula/m1-004a-dependency-audit` at `4864c4b1`. The roadmap
on `main` gained an evidence link. Running the exporter on these builds
produced 4,958 data rows per Windows configuration and 5,146 for ESP32-S3,
with zero missing Windows compiler prerequisite records.

## Lifecycle

- Windows owns the display buffers and SDL on the main thread, the AMY
  engine and WASAPI device on a native audio thread, and WinMM on its
  existing worker. The VM starts after native audio and the requested
  MIDI session are ready. LVGL setup, VFS mounting and the frozen boot
  stay in the VM. The VM enables native-to-Python callbacks after frozen
  boot and signals that SDL presentation can begin. Windows Ctrl-C
  follows the same callback admission rule.
- On Windows exit, SDL stops presenting and the VM can run `sys.atexit`
  with audio and MIDI active. The VM closes callback admission and waits
  while the main thread joins audio and WinMM. The VM can then deinitialize
  and release its heap. The main thread releases the display buffers after
  joining the VM. A rejected MIDI device exits before audio or VM startup.
- ESP32-S3 initializes NVS, the SDK event loop and display buffers before
  starting dependent tasks. The display task signals completion of panel
  setup. AMY starts with the render state initialized, before USB MIDI can
  enter the engine. The display, input and audio bridges wait for frozen
  boot before dispatching to MicroPython. The VM initializes its scheduler
  before starting console receive interrupts.
- ESP32-S3 REPL exit closes callback admission and uses the SDK system
  restart. The reset keeps the VM heap and driver state valid while
  callbacks can still be in flight. The former pre-reset GC sweep could
  finalize objects while native producers were using them. The pinned AMY
  ESP32 teardown deletes tasks and I2S resources without a cooperative
  drain, so this step uses the existing whole-system reset boundary.
  The reset path now skips Python finalizers. Buffered application files
  require an explicit close or flush before restart.

## Build footprint

The documented Windows wrappers built Debug and Release. The documented
ESP32 build script built the application image. Sizes include symbols
where the Windows executable carries them. Deltas are relative to the
[M1-003 artifacts](M1_003_RESULTS.md#footprint).

| Artifact | Bytes | Change | SHA-256 |
| --- | ---: | ---: | --- |
| Windows Debug EXE | 27,495,152 | +3,494 | `d79f483fd420089a42722f64aa99c96a5ff12922cb1ee07cb451c4a3c8b5550c` |
| Windows Release EXE | 26,475,287 | +5,093 | `03c71b905ed6e42c5e736b3e4cbc21e55a9ce90a3b3ea4312134a071662c001d` |
| ESP32-S3 application image | 3,167,360 | +288 | `6d4103aac0ac9c583ab0ba5e63d6772a718b69b677c17dbfd96bcc2892ce3a49` |

The ESP32-S3 image leaves 568,192 bytes (15%) free in its 3,735,552-byte app
partition. The size tool attributes 16,383 bytes to static IRAM and
145,699 bytes to static D/IRAM, including 21,424 bytes of data and
40,672 bytes of BSS. The VM heap reservation is 2 MiB of PSRAM. Live
ESP32 heap usage, task stack high-water marks, audio deadlines, hardware
MIDI throughput and restart behavior require on-device validation.

## Windows runtime validation

The simulator tests run with isolated user directories. They cover module
imports and exit codes, startup failure with a rejected WinMM port,
headless startup and exit callbacks, screenshots and musical app startup,
and three SDL window closes with stdin held open in each configuration.
The WinMM smoke test opens both Arturia KeyStep 32 ports and verifies that
the output driver accepts six short messages with zero drops and driver
errors. The standalone queue harness passed channel messages, queue
copying, wraparound, RX/TX overflow and shutdown under input. Physical
output delivery and physical MIDI input were outside these checks.

| Measurement | Debug | Release |
| --- | ---: | ---: |
| Simulator smoke tests passed | 9/9 | 9/9 |
| AMY clock advance over 60,000 ms of VM time | 59,977 ms | 59,977 ms |
| Intervals without AMY clock progress, sampled every 250 ms | 0 | 0 |
| Held Juno-6 note, median 10 ms peak as a fraction of full scale | 0.03543 | 0.03543 |
| Peak working set during the Juno-6 test | 66,449,408 bytes | 65,208,320 bytes |
| Maximum sampled private bytes during the Juno-6 test | 62,459,904 bytes | 62,418,944 bytes |
| Clean SDL window close during sustained playback | 0.844 s | 0.828 s |

The sustained playback test uses eight oscillators and samples the AMY
clock every 250 ms. The Juno-6 test injects a local Note On and Note Off,
checks both Python MIDI callbacks, and samples Discrete 4 USB playback 1/2
using WASAPI loopback. The median peak returned to zero after release.
The sustained-note close test also verified that the VM caught the close
interrupt and ran its audio exit callback with zero MIDI driver errors.
Raw logs and samples are under `.idf/m1-004/`.
Coarse clock samples and endpoint levels measure progress and signal
presence. Per-block execution time and deadline misses remain unmeasured.

The sandbox denied playback device initialization for the retained
baseline as well as the task build. Runs with local device access
completed the runtime checks.

## Remaining VM dependencies

Frozen boot, storage mounting, launcher and instrument apps, the REPL,
MIDI policy, and LVGL's MicroPython allocator still use the VM. Sequencer,
overload, display, input and MIDI adapters still schedule Python work.
ESP32 AMY file hooks still use MicroPython VFS. The callback gate controls
when these consumers are available. Cooperative ESP32 driver shutdown
and independent VM restart remain pending. The pinned AMY startup API
still returns `void`, and miniaudio can terminate the process on device
initialization failure.

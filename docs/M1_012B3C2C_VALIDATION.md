# M1-012B3C-2c integrated native R11 validation

The operator accepted conditional B3C development acceptance for the tested
R11 configuration. The probe-free Direct PSRAM confirmation image is installed.
Direct PSRAM is the preferred candidate for full qualification. Stage 2D
background-only bounce is the validated development fallback and native build
default. The dated sections below preserve the historical image and gate
status at each test. [The consolidation review](#conditional-development-acceptance-and-consolidation-review)
records the current disposition. [ROADMAP.md](../ROADMAP.md) tracks the open gates.

## Build and provenance

Run the Windows wrapper from the repository root.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\.vscode\Build-Tulip.ps1 `
    -Native -NativeAudio -NativeValidation
```

The wrapper builds into `tulip/esp32s3/build/native-validation/`.
The stage 1 candidates have separate saved BIN/ELF pairs below. The validation switch adds
only the lab stimulus and telemetry. Normal native builds keep audio and
validation off by default. MIDI, USB host, AMY file hooks and OTA confirmation
stay inactive in the validation build. The external CH340 serial bridge is
used for UART access.

The existing branch is `modula/m1-012b3c-native-audio-integration` at
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`. The worktree is dirty and the
[B3C-2b report](M1_012B3C2B_RESULTS.md) is uncommitted. Modula is
`0.0.0-dev`, targeting `TULIP4_R11` / `esp32s3` with ESP-IDF v5.4.1
and esptool 4.14.0.

The default `-Native` Windows build passed. Both audio and validation
cache flags were OFF. The startup object has no audio startup reference,
and the default ELF contains neither validation wrappers nor telemetry.
The default image is 1,200,896 bytes.

The audio-enabled validation build passed. esptool verified the image
checksum and validation digest. The header and flash-mapped segment
alignment match the saved OTA 1 application profile, and the generated
partition table matches the saved R11 table. The final startup object
references the validation reports and stimulus. The ELF calls both timing
wrappers. Windows detected no serial port during offline preparation.

| Installed 8 KiB image | Verified value |
| --- | --- |
| App size | 1,204,096 bytes, leaving 2,531,456 bytes in OTA 1 |
| App SHA-256 | `73a5a380ed6bdd26140f5952530919c2ad07734ce6d4eee181e4813989fe2636` |
| ELF SHA-256 | `b9d6e0c3495e55e15549f343671f1926cd63b7a51d1f84e81cd733d44940a230` |
| Expected sector erase range | `[0x3a0000, 0x4c6000)` |

The original telemetry correction explicitly converts heap sizes to R11-width unsigned
integers and formats the full signed timer value as a decimal string.
Field names, units and counter ranges are preserved. A host check
verified both complete output lines, nine timestamp cases including
both signed 64-bit limits, and full-width heap and counter values.
The incremental R11 build retained Newlib Nano. esptool verified the
checksum and validation digest, and the candidate matches the saved
live partition layout and OTA 1 image profile. Build and focused check
logs are `build/m1-012b3c2c/telemetry-fixed-build.log` and
`build/m1-012b3c2c/telemetry-format-check.log` under `tulip/esp32s3/`.

## First integrated boot result

The original telemetry image was written once at 115200 baud to COM7. Live
preflight matched the recorded MAC, ESP32-S3 revision 0.2, 16 MiB PSRAM,
32 MiB octal flash and expected security flags. The short reads matched
the reviewed bootloader/table prefix and stable OTA 1 records. Local
hashes of both sessions' verified recovery backups still match. The
storage risk review covered version-preserving LittleFS mounts and
possible NVS recovery writes during startup.

Esptool reported the expected OTA 1 erase range, all 1,203,088 bytes
written in 72.4 seconds and successful standard hash verification.
The write targeted the application range only. The bootloader, partition
table and OTA metadata were outside the erase range.

The monitor captured a single boot at 12:26:54 on December 24, 2026.
The firmware identified `ota_1` and reached the combined ready marker
at 12:26:58. This confirms platform startup including PSRAM, NVS and
the event loop, `system` and `vfs` mounts, LVGL and GT911 startup,
the first complete AMY I2S submission and Juno activation. Physical
display and touch behavior, audible output and I2S waveforms remain
unobserved in this session.

The heap lines printed literal `zu` fields and the runtime line printed
`t_us=ld` with displaced arguments. The image uses
`CONFIG_NEWLIB_NANO_FORMAT=y`. That formatter lacks the C99 `%zu`
and 64-bit integer formats used by the validation code. All numeric
runtime fields on the affected lines are unusable, including heap
availability, render and submission timing, and runtime status
counters. The capture ended after the 12:27:03 sample. It contains
no panic, watchdog or second reset. The soak and remaining hardware
gates are open.

Raw evidence is under
`tulip/esp32s3/build/m1-012b3c2c/device-20261224-122506-316/`, including
`write.txt` and `log.modula.20261224122654.txt`. The original image
remains installed. Its BIN and ELF are preserved alongside the log as
`installed-modula.bin` and `installed-modula.elf`, with SHA-256 values
`045d28ac3c442adf0ada4a1594c767ce65d7aa6903ab16cafc60ef2929bd3dbf`
and `ee066b080ede30b9540c2c8a8a83e754f337b6565395b4a362de56d043307b6d`.
The hardware session ended without a rebuild, reflash, restore, commit or push.

## Corrected telemetry hardware result

The approved corrected image was written once on COM7 at 115200 baud.
Live preflight matched the reviewed R11 identity, security and flash
configuration, bootloader/table prefix and stable OTA 1 records. Esptool
reported 1,203,232 bytes written in 72.4 seconds and successful hash
verification within `[0x3a0000, 0x4c6000)`. The procedure used the two
short preflight reads. The verified recovery backups remain in place.

At 12:34:41 the corrected build reported platform, storage, LVGL, GT911,
AMY and Juno ready from OTA 1. It produced 214 valid samples before the
fault. The last sample was 17 min 49.279 s after the first ready sample.
The slider count first became nonzero 15 min 38.749 s after ready and
reached 3,191 value changes. The following heap values are in bytes,
reported as free / largest block / minimum free.

| Stage | Internal RAM | DMA-capable internal RAM | PSRAM |
| --- | --- | --- | --- |
| Boot | 353,028 / 286,720 / 353,028 | 345,540 / 286,720 / 345,540 | 15,595,136 / 15,466,496 / 15,595,136 |
| Platform, storage, display and touch ready | 245,580 / 184,320 / 245,580 | 238,092 / 184,320 / 238,092 | 14,085,828 / 13,893,632 / 14,084,752 |
| First audio-ready sample | 203,276 / 139,264 / 203,276 | 195,788 / 139,264 / 195,788 | 13,962,304 / 13,893,632 / 13,962,304 |
| Last sample before the fault | 203,276 / 139,264 / 203,276 | 195,788 / 139,264 / 195,788 | 13,960,996 / 13,893,632 / 13,955,700 |

| Cumulative timing | Last sample before slider activity | Last sample before the fault |
| --- | ---: | ---: |
| Max render, core 0 / core 1 | 686 / 871 µs | 921 / 1,093 µs |
| Max I2S write | 5,641 µs | 5,641 µs |
| Max successful-submission interval | 12,661 µs | 12,661 µs |
| Successful submissions | 160,853 | 184,203 |

The first boot captured a nonzero Juno block and about 172.27
submissions per second during both the idle and touch samples. All
pre-fault samples reported zero write failures and zero audio and touch
errors. Physical I2S timing and underrun evidence remain open.

At 12:52:32 the FreeRTOS stack-overflow check reported
`display_task` and the firmware rebooted with `RTC_SW_CPU_RST`.
The matching ELF resolves the visible backtrace to the stack-overflow
hook and scheduler. The backtrace tail is corrupt, leaving the
triggering call path unconfirmed. The automatic reboot reached the
ready marker again. Capture then stopped, with the corrected candidate
still installed. The soak failed and the remaining hardware gates stay
open.

There are no emitted FPS, flush-duration or bounce-time readings in
this native validation build. The existing ESP32-S3 FPS and bounce-time
logging belongs to the legacy display task. The earlier operator
observations were clean audio, reasonably responsive touch and visibly
jerky color redraw. During the corrected run the operator reported one
return to a black screen. The observation has no timestamp to correlate
it precisely with the serial reset. No display or production code was changed.

Raw evidence is under
`tulip/esp32s3/build/m1-012b3c2c/device-20261224-123254-560/`, with
`write.txt`, `log.modula.20261224123437.txt` and
`display-overflow-symbols.txt`. The installed BIN and ELF are preserved
there as `installed-modula.bin` and `installed-modula.elf`, with SHA-256
values `35e3da43f64b6bd358bbe4f5930aeb91faedf37a46c53ddecc3df6b33142742e`
and `15afe5c20d565887780b71817c07e5eb9e98cf0b48a6d3ae8a317555ce5694ed`.
The session ended without a rebuild, restoration, commit or push.

## Display task stack investigation

The corrected capture records a FreeRTOS stack-canary failure in
`display_task` at 12:52:32 during slider activity. The last complete
sample had 3,191 slider value changes, zero UI, touch and audio error
fields, and zero I2S write failures. Internal and DMA heap values were
steady. The matching ELF decodes the trace to `vApplicationStackOverflowHook`
from `vTaskSwitchContext`. The failing firmware checks four 32-bit
`0xa5a5a5a5` words at the low end of the downward-growing task stack.
Its end-of-stack hardware watchpoint and core dump are disabled. The panic
confirms guard corruption at a task switch. The damaged unwind supplies
neither the originating write nor the interrupted LVGL call path. Free
heap measurements cannot establish stack headroom.

### Native and legacy workload

At the time of the crash, both firmware paths used a 4,096-byte stack
for the core 0 `display_task` via `DISPLAY_TASK_STACK_SIZE`.
The legacy task initializes the
panel and handles frame notifications and statistics. Its VSYNC path
schedules the LVGL handler in the core 1 MicroPython task, whose stack
is 32,768 bytes and also serves the VM. The native display task adds
LVGL initialization, input, event dispatch, software drawing and
flush work to its own stack. The native LVGL profile uses one
synchronous software draw unit without an LVGL OS worker.
[Task configuration](../tulip/esp32s3/tasks.h)
[Legacy scheduling](../tulip/shared/modtulip.c#L1246)
[Native task](../tulip/esp32s3/native_ui.c#L155)

The build tree contains no GCC `.su` records and the saved compile
commands lack `-fstack-usage`. Disassembly of the matching validation
ELF gives the following static Xtensa `entry` frame sizes. The values
are per-function reservations. They exclude descendants, interrupt
entry and register-window spill effects and cannot define a task limit.

| Path | Selected frame reservations in bytes |
| --- | --- |
| Native UI owner and input | `native_ui_run` 64, input reader 80, press handler 32, `lv_obj_send_event` 64, `lv_slider_event` 304 |
| Validation callback and style | `validation_slider_changed` 48, background-color setter 64, local style setter 64 |
| Refresh and draw | Refresh timer 144, `refr_obj` compiled body 256, `lv_obj_redraw` 320 per call, `draw_indic` 512, software fill 224 and border 288 |
| Validation counter and reporting | Touch counter 32 plus its atomic helper's 32-byte frame. Periodic reporting reserves 144 bytes on the main task. |

Input can synchronously dispatch a pressing event into the slider
class and then a nested value-changed event into the validation
callback. The callback changes only the parent screen's background
color. That property has no layout or inherited-style flags. The
invalidation path emits a display refresh request whose default
handler resumes the refresh timer. It does not invoke the slider
again or render synchronously from the style setter. Touch samples
are processed iteratively with a 32-sample budget. The later refresh
uses bounded object-tree recursion and can execute software draw work
inline inside the draw-event call chain. No self-reentry path was found
for the test screen and slider. Repeated changes exercise these peak
paths many times without accumulating stack frames across samples.

The framebuffer and LVGL band buffer are allocated in PSRAM. The
flush callback copies one row at a time with scalar locals. The
validation heap and audio-stat reports run on the main owner and the
audio wrappers run on the audio workers. The validation workload's
main effect on the display stack is the nested parent-style update
and repeated redraw. Its counter is a small addition.
[Display buffers and flush](../tulip/shared/display.c#L957)
[Validation counter and report](../tulip/esp32s3/native_validation.c#L63)

The leading hypothesis is a peak native LVGL call chain exhausting
the reused 4 KiB stack during slider input or repaint. The specific
path remains unconfirmed. A stray write into the canary remains
plausible. The touch FIFO has locked, bounded publication and the
log contains no reported backlog failure. Flush coordinates and
source row spans rely on LVGL's area and band-buffer contract. The
LCD bounce path likewise relies on bounded destination and source
spans. The review found no demonstrated out-of-range write in the
captured workload. Heap poisoning and compiler stack protection were
disabled, so the capture supplies limited evidence about corruption.

### Proposed follow-up for review

1. Keep the first diagnostic run at 4,096 bytes. In the display owner,
   call `uxTaskGetStackHighWaterMark(NULL)` after display/widget
   initialization and at a throttled checkpoint after
   `lv_timer_handler()` returns. The pinned Xtensa `StackType_t` is
   one byte, so the return value is bytes. Publish the lifetime minimum
   and a phase marker through validation-only shared state and print
   them in the existing main-task report. Avoid UART formatting or
   stack scanning inside callbacks or ISRs. Sampling from the owner
   also avoids reading a display task handle after retirement. The
   fill-pattern minimum can miss reserved stack bytes that were
   never written. Collect GCC `-fstack-usage` records for the display
   owner and the LVGL paths in that diagnostic build to support the
   runtime measurements.
2. Compare startup, idle and repeatable slider drags at the same
   budget. Use an A/B diagnostic where the handler records the slider
   value only, then applies the same background update outside the
   input callback on the display owner. Preserve the pending refresh
   wakeup. This isolates callback nesting while retaining the visible
   redraw workload. A later data-only callback run with recoloring
   disabled can distinguish input from repaint. Keep audio and storage
   behavior fixed during the comparisons.
3. If the guard trips before the low-water trend explains it, use a
   separately reviewed validation build with the IDF stack-end
   watchpoint to capture an earlier fault PC and stack pointer.
   Check flush and bounce bounds and use targeted heap-integrity
   checks if the PC or preserved headroom points to a stray write.
   A current-core CPU watchpoint can miss a write from another core
   or DMA. If a reproducible depth measurement instead shows genuine
   stack exhaustion after callback nesting is reduced, size only the
   native display stack from its measured peak plus margin and rerun
   memory, touch/redraw and audio timing acceptance.

The crash log, symbolized trace and validation ELF were inspected in
place. No diagnostic code, build, flash, commit or push was performed
for this investigation. The interrupted soak and existing B3C gates
remain open.

## Display diagnostics candidate

The first diagnostic build kept the display task at 4,096 bytes with the
existing FreeRTOS canary check. The display owner records its initial high-water mark
after display, LVGL, input and widget initialization. It samples again after
the first `lv_timer_handler()` return and after subsequent returns at least
250 ms apart. The task publishes the minimum. ESP-IDF counts unused fill
bytes and divides by `sizeof(StackType_t)`. The pinned Xtensa port defines
`StackType_t` as `uint8_t`, and a compile-time check guards the byte unit.

The extra `B3C-2c display` line comes from the existing main-task reporter.
It preserves the audio and heap lines. The first display report covers
startup, followed by approximately five-second reporting windows.

| Fields | Meaning |
| --- | --- |
| `stack_init_free_bytes`, `stack_min_free_bytes` | Fill-pattern estimates of minimum free space as of the initial and latest checkpoint. The sampling calls contribute to observed stack use. Unwritten reserved stack space can appear free, and a crash can occur before the next sample or UART report. |
| `handler_calls`, `handler_us`, `max_handler_us` | Completed handler count and summed wall time in the report window, plus the maximum completed call since boot. Includes input, LVGL rendering, flush work, instrumentation and preemption. The watermark scan follows the timed call. |
| `flushes`, `flushed_px`, `flush_us`, `max_flush_us` | Flush count, sum of rectangle areas and wall time in the report window, plus lifetime maximum. Times the existing software copy and flush-ready call with small probe overhead. Pixels can include repeated or offscreen areas. |
| `refreshes`, `last_refresh_gap_us` | Count of final flushes in the report window and the latest interval between final flushes. The gap may include idle time. Zero represents an unavailable gap before the second final flush, and the last value persists across idle windows. |

Display counters are fixed-width, single-writer values with relaxed atomic
publication. The main task reads each independently. Interval totals use
unsigned 32-bit differences, so a normal reporting window handles a counter
wrapping between reads. A full counter cycle between reads is ambiguous.
Microsecond timing differences wrap after about 71 minutes. Reads near a
publication boundary can attribute a call and its pixels or duration to
adjacent report windows.

Handler and flush times are software wall times. Their difference also
includes input and other LVGL work. Final-flush intervals measure LVGL
refresh completion rather than LCD scanout, VSYNC, panel frame rate or
visible latency. These diagnostics install no new display callbacks or ISR
probes and do no printing or allocation on the display path.

The focused host check covers the initial watermark, the 250 ms scan
throttle, minimum tracking, handler totals, partial and final flush counts,
timer wrap and a pixel-total wrap between reports. The incremental
audio-enabled build passed. Esptool validated the checksum and digest.
Offline comparison to the saved live R11 metadata verified the partition
table, stable OTA 1 selection and the app's header and slot alignment.
The diagnostic ELF links the stack samples and flush probe at their intended
call sites. The Xtensa display-owner and slider callback entry frames stay
at 64 and 48 bytes. The flush entry frame grows from 32 to 48 bytes,
plus a separate 32-byte recording frame at completion. Watermark sampling
adds its call frames outside LVGL rendering. These are entry reservations,
with peak hardware stack use still unmeasured. Build and host-test logs
are `build/m1-012b3c2c/display-diag-build.log` and
`build/m1-012b3c2c/display-diag-check.log` under `tulip/esp32s3/`.
The remaining acceptance criteria are open.

### Diagnostic hardware result

Live preflight matched the known R11 on COM7, its security and flash
configuration, the saved bootloader and partition table, and stable
OTA 1 selection. Esptool verified the 1,204,096-byte app-only write at
115200 baud in 72.5 seconds. Its inclusive erase range was
`0x3a0000` through `0x4c5fff`. The bootloader, partition table and OTA
metadata lay outside that range.

The host capture used a conservative 512-byte low-water stop threshold
for this run. The first ready report at firmware time 3,460,930 µs
showed 2,524 bytes free after initialization and a minimum of 508 bytes.
The guard closed the monitor at that report. The capture contains one
expected boot, ready markers for platform, storage, display, touch and
audio, and no overflow, panic, watchdog or unexpected reset. This
watermark is a fill-pattern estimate from startup. It does not identify
the deepest call path or prove what caused the earlier crash.

| First report | Measurement |
| --- | ---: |
| LVGL handler calls, total and longest | 95, 128,011 µs, 125,649 µs |
| Software flushes, flushed pixels, total and longest | 10, 806,400 pixels, 62,781 µs, 7,593 µs |
| Completed software refreshes | 1 |
| AMY maximum render, core 0 / core 1 | 199 / 66 µs |
| Max I2S write / successful-submission gap | 5,631 / 5,898 µs |
| Successful submissions / write failures | 2 / 0 |

| Heap stage | Internal RAM | DMA-capable internal RAM | PSRAM |
| --- | --- | --- | --- |
| Boot | 352,700 / 286,720 / 352,700 | 345,212 / 286,720 / 345,212 | 15,595,136 / 15,466,496 / 15,595,136 |
| Platform, storage, display and touch ready | 245,252 / 180,224 / 245,252 | 237,764 / 180,224 / 237,764 | 14,085,828 / 13,893,632 / 14,084,752 |
| First audio-ready sample | 202,948 / 139,264 / 202,948 | 195,460 / 139,264 / 195,460 | 13,962,304 / 13,893,632 / 13,962,304 |

Heap entries are free / largest block / minimum free bytes. The capture
includes a full startup redraw and zero slider changes. The stop rule
ended the run before steady idle, repeated slider activity or a separate
full-screen color refresh. A single completed refresh
provides no interval measurement. No LCD scanout or sustained audio
stability claim follows from this sample.

Evidence is in
`tulip/esp32s3/build/m1-012b3c2c/device-20261224-131024-461/`,
including `write.txt`, `log.modula.20261224131209.txt` and
`monitor-stop.txt`. The 4 KiB diagnostic firmware remains installed.
Its matching BIN and ELF are preserved there as `installed-modula.bin`
and `installed-modula.elf`.
There was no additional rebuild, restoration, commit or push. Hardware
acceptance remains open.

## Native 8 KiB display stack candidate

The native startup coordinator now requests 8,192 bytes for
`display_task`. Legacy uses the existing 4,096-byte constant.
The new linked R11 image passes 8,192 as the stack-depth argument to
`xTaskCreatePinnedToCore`. The pinned ESP-IDF port allocates the
requested depth times its one-byte `StackType_t`. This adds 4,096 bytes
to the requested stack allocation. Stack canary detection, the
display and audio telemetry, and the LVGL workload use the existing
configuration.

All 14 focused host startup scenarios and both later-startup shutdown
checks passed. The mock verifies the 8,192-byte request. When task
creation fails, the coordinator returns `ESP_ERR_NO_MEM`, clears
the display handle, releases its buffers and skips waiting for display
readiness or creating the touch task. The incremental diagnostic build
passed independently. The hardware allocation and sustained-headroom
results are recorded below. Build and host test logs are
`build/m1-012b3c2c/display-stack-8192-startup-tests.log` and
`build/m1-012b3c2c/display-stack-8192-build.log` under `tulip/esp32s3/`.

After approval, use the app-only OTA 1 procedure below and the existing
host-side UART guard. Use the matching ELF and save raw output and stop
evidence in a new session directory. The guard stops the capture on a
reported stack watermark of 512 bytes or less, overflow, panic,
watchdog, or unexpected reset. Stop the operator stimulus on any guard
event. A fault can occur between serial reports.

```powershell
$Guard = (Resolve-Path 'build/m1-012b3c2c/device-20261224-131024-461/guarded_monitor.py').Path
Push-Location $Session.FullName
try {
    & $tulipPython -B $Guard --target esp32s3 --port $Port --baud 115200 `
        --no-reset --disable-address-decoding --save-log --timestamps --open-port-attempts 1 $Elf
} finally { Pop-Location }
```

Mark the phase boundaries in the capture. Use the same slider and the
existing periodic Juno note.

| Phase | Workload and evidence |
| --- | --- |
| Startup and steady idle | Capture the startup redraw, then several complete reports without touch. Record the initial and minimum stack watermarks, idle handler timing, heap baseline and audio cadence. |
| Repeated slider activity | Start with short tap and drag bursts, checking headroom between them. Record slider value changes, redraw timing and audio submissions. |
| Full-screen color changes | Use separated slider value changes and broad sweeps. Look for completed refreshes with the full 806,400-pixel surface copied per refresh where isolated, then compare handler, flush, refresh gap and audio timing under continuous motion. |
| Small-region redraws | Press and release at the current knob position without moving it. The existing release path invalidates the slider. Use a quiet report window with an unchanged value-change counter and positive flushed pixels below one full surface to verify local redraw. A value change triggers a screen color update, so classify that window with the color phase. If no suitable sample is produced, keep small-region validation open. |

Record free internal RAM, DMA memory and PSRAM, the minimum stack
watermark, LVGL handler and flush times, pixel/refresh counts and audio
timing for each phase. Maxima are cumulative across phases, and the
latest refresh interval is meaningful only when new refreshes occur.
Use the sustained soak and remaining acceptance checks below. The
earlier overflow stays open until sustained hardware validation passes.

## Native 8 KiB hardware result

The live R11 checks matched the recorded identity, 32 MiB flash and
security configuration, bootloader and partition table, and stable
OTA 1 metadata. The diagnostic image checksum, digest and alignment
were checked offline. Esptool verified the single 1,204,096-byte
application write at 115200 baud, with erase range
`[0x3a0000, 0x4c6000)` and transfer time 72.5 seconds. The only device
reads were the documented short preflight reads. The image remains
installed.

The capture ran 30 min 4.173 s from the first ready sample to the last
complete report, with 359 complete reports. The guard did not trip.
The trace contains one expected power-on boot and zero unexpected
resets, panics, watchdogs, stack-overflow messages, audio or touch
errors, and I2S write failures. It recorded 4,657 slider value changes
and 310,800 successful audio submissions.

| Matched startup measurements | 4 KiB diagnostic | 8 KiB diagnostic |
| --- | ---: | ---: |
| Free stack after initialization | 2,524 B | 6,620 B |
| Minimum free stack after startup redraw | 508 B | 4,396 B |
| Startup LVGL handler total / longest | 128.011 / 125.649 ms | 126.670 / 124.303 ms |
| Startup flush total / longest | 62.781 / 7.593 ms | 63.739 / 7.529 ms |
| Startup flushes / pixels | 10 / 806,400 | 10 / 806,400 |
| Free internal RAM after audio startup | 202,948 B | 198,852 B |
| Free DMA-capable RAM after audio startup | 195,460 B | 191,364 B |
| Free PSRAM after audio startup | 13,962,304 B | 13,962,304 B |

The 8 KiB startup redraw left 3,888 more bytes of measured stack
headroom. The internal and DMA-capable heap figures each fell by
4,096 bytes at the matched startup checkpoint. Those capability
figures overlap. The 4 KiB capture stopped at startup, so the loaded
8 KiB measurements have no matched 4 KiB comparison.

| 8 KiB workload | Stack low-water | Handler calls / combined time | Flushes / pixels / combined time | Completed software refreshes |
| --- | ---: | ---: | ---: | ---: |
| Initial steady idle | 4,396 B | 601 / 31.522 ms | 0 / 0 / 0 | 0 |
| Repeated slider bursts | 4,220 B | 1,154 / 6.560 s | 410 / 31,472,700 / 2.924 s | 57 |
| Full cue window for color changes | 4,204 B | 1,639 / 653.412 ms | 36 / 2,664,585 / 236.612 ms | 6 |
| Isolated small-region redraw | 4,204 B | 149 / 49.568 ms | 2 / 81,795 / 7.326 ms | 1 |
| Isolated full redraw | 4,204 B | 147 / 176.835 ms | 10 / 806,400 / 76.133 ms | 1 |
| Two sustained interaction rounds | 4,108 B | 7,883 / 117.502 s | 7,400 / 573,287,925 / 54.446 s | 976 |

The isolated small redraw had no slider value change. The isolated
full redraw followed a release that changed the value. The sustained
rounds span 4 min 52.355 s in the report windows, including pauses.
Across the soak, post-startup windows containing flushes span
7 min 53.808 s. Window duration overestimates the time spent drawing
or moving the slider. Measured flush time and pixel counts quantify
the load separately.

Peak LVGL handler and software flush durations were 215.195 ms and
51.785 ms. The sustained rounds averaged 7.358 ms per flush and
recorded software refresh-interval samples from 32.776 ms to
2.410211 s, including pauses. The isolated small redraw had a
36.348066 s gap from its predecessor. These are software completion
intervals. Physical display cadence and scanout remain unmeasured.

Audio rendered on cores 0 and 1 with maxima of 935 µs and 1,133 µs.
The maximum blocking write was 5.631 ms and the largest logged
successful-submission gap was 12.661 ms. The sustained rounds
accounted for 50,362 submissions. Nonzero Juno output was confirmed
at the submission point. Driver counters and timestamps do not
establish physical underrun behavior.

The run ended with 198,852 B free internal, 191,364 B free
DMA-capable and 13,962,256 B free PSRAM. The lowest reported
free PSRAM watermark was 13,955,176 B. Internal and DMA minima
remained at their audio-ready values. All reported display stack
samples stayed above the 512-byte stop threshold. This passes the
development soak for the workload observed. It leaves the earlier
crash mechanism and the remaining B3C acceptance gates open.

Evidence is under
`tulip/esp32s3/build/m1-012b3c2c/device-20261224-131837-176/`,
including `write.txt`, `log.modula.20261224132018.txt`,
`phase-markers.txt` and `phase-summary.txt`. There was no rebuild,
restoration, display change, commit or push.

## Stage 1 display workload comparison

The validation-only workload selector defaults to `REFERENCE`.
`LOCAL` holds the background fixed and updates a fixed-size
`LEVEL 000` readout beside the slider. The readout refreshes its own
label using existing text storage. `QUANTIZED` keeps the reference
background-color workload and skips screen style writes when
`lv_color_rgb332()` gives the same effective color. All three modes
use the same centered slider geometry and range, 8 KiB display stack,
partial RGB332 pipeline and existing audio configuration. The UART
banner identifies the workload. The display report adds the cumulative
`background_updates` counter for actual slider-triggered background
writes and retains the existing audio, heap, display and stack fields.

From the repository root, build each workload with the wrapper.
Save each BIN and its matching ELF before building another mode in the
same incremental directory.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\.vscode\Build-Tulip.ps1 `
    -Native -NativeAudio -NativeValidation -ValidationWorkload REFERENCE
```

All three incremental R11 builds passed. The staged pairs and their
build and image-inspection logs are in
`tulip/esp32s3/build/m1-012b3c2c/display-stage1/<workload>/`. esptool
verified checksum and validation digest. Offline checks verified the
header and mapped segments for OTA 1 against the previously read R11
partition and slot metadata. All three need the erase range
`[0x3a0000, 0x4c7000)`, one sector beyond the installed 8 KiB image's
range. The new range requires explicit approval.

| Workload | App bytes | App SHA-256 | ELF SHA-256 |
| --- | ---: | --- | --- |
| Reference | 1,204,240 | `fcae74f6535f0c752d0c235ed6a07cf6c8fa65251b07be68bcf5bd9a5c4d73ee` | `97ebf12c892909a9c1505ec64e182583787ec989b4b279aec8a8b3f23b20a27c` |
| Local | 1,204,480 | `10180fecd6e42da8ce93000917152a6b86feab2361bfb22fff155c6ef52ee386` | `fa26fa4bbd47df85f0f0eb1837771c1a635c62813e783389ca4cc340724ed657` |
| Quantized | 1,204,320 | `f83978cef45ec3aee06151d715e1d28e165e73a082d9ddaa7bd4055c4cbded90` | `a3e9c8e2730f06273293cb3b1da7e683f895e4f386adb895660abf04fa0a6ce0` |

### Focused offline measurements

The Windows headless test uses the pinned LVGL engine, the same
1,152 × 700 RGB332 surface and an 80,640-byte partial band. It settles
startup and gives each actual workload callback the same 23 slider
values in the same order, completing each refresh before advancing.
It counts flush rectangles and checks that local and quantization-
suppressed redraws stay within the control bounds. The 13 native UI
lifecycle and FIFO cases also passed.

| Workload | Slider events | Background writes | Flushed pixels | Flushes | Pixels per event, mean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Reference | 23 | 23 | 18,547,200 | 230 | 806,400 |
| Local | 23 | 0 | 1,966,132 | 69 | 85,484 |
| Quantized | 23 | 11 | 9,851,940 | 134 | 428,345 |

Local dispatched 89.4% fewer pixels than reference. Quantized
dispatched 46.9% fewer, with full redraws when the effective background
changed. These are headless invalidation and flush-rectangle results.
The R11 copy, timing, resource, audio and physical presentation
measurements remain pending. Per-event counts are in the stage 1
`host/` logs beside the staged pairs.
[Headless test](../tools/test_esp32_ui/test_validation_workload.c)

### Matched R11 workload after approval

1. Use the selected image and matching ELF. Verify the boot workload
   tag and keep the existing UART guard and **512-byte** stack stop
   threshold. Record startup separately, then use the same steady idle
   and note cadence in each session.
2. Replay the headless test's slider waypoints in order at the same
   cadence, using the same physical position marks on the equal-width
   slider. Include a one-step tap sequence within a single RGB332 green
   bucket and a sequence that crosses bucket boundaries. Use separate
   quiet windows around each sequence. Treat manual input as a matched
   procedure and compare actual delivered `touch_changes`, rather than
   assuming identical event delivery.
3. Repeat matched full sweeps and held local interactions under the
   existing sustained graphical and audio load plan. Report flush
   count, pixels per delivered value change and timing deltas for
   each window. Include the LVGL handler and flush totals and their
   since-boot maxima, audio render maxima, submission gaps and
   failures, and internal/DMA/PSRAM and display-stack minima.
4. Where optical capture is available, use the same external camera
   setup for contact-to-first-visible-knob-motion across all three.
   Record the local value and intentional background transitions
   separately. The existing software refresh interval ends at the
   final flush and cannot establish LCD scanout or visible latency.

The current firmware stays installed pending approval of the specific
image and erase range. The previous crash and remaining B3C hardware
acceptance gates stay open.

### Matched R11 run stopped during Reference

On 2026-12-24 the Reference image booted from OTA 1 on the R11 at
COM7, MAC `90:e5:b1:ca:d1:14`. The prepared image came from the dirty
development tree at `007a1dcfa21a5112c4eea53741fa1c54ef1b5350`.
Preflight verified the staged BIN and ELF hashes, the existing recovery
backup hash, the live ESP32-S3 revision and flash identity, the known
bootloader and partition table, and the OTA 1 selection records. One
application-only write used 115200 baud and erased
`[0x3a0000, 0x4c7000)`. Standard esptool verification passed.

Platform, storage, display, touch and audio reached the integrated
ready marker. The operator completed the waypoint sequence and reported
one Juno note that seemed cut short during the sustained phase. They
also reported that the refresh remained visibly noticeable. The host
ended capture for review after 12 min 31 s of ready-state telemetry.
Reference remains installed. The Quantized and Local images were not
flashed. The 30-minute observation and five-minute sustained interaction
were incomplete, and the three-way comparison remains pending.

| Reference measurement | Startup | Steady idle | Waypoints | Sustained phase before stop |
| --- | ---: | ---: | ---: | ---: |
| Telemetry window | First ready report | 30.249 s | 55.460 s | 161.335 s |
| Delivered slider value changes | 0 | 0 | 27 | 420 |
| Background updates | 0 | 0 | 27 | 420 |
| Flush operations | 10 | 0 | 324 | 1,208 |
| Pixels flushed | 806,400 | 0 | 23,981,265 | 93,518,355 |
| Pixels flushed per value change | — | — | 888,195 | 222,663 |
| LVGL handler time, total / since-boot peak | 126.695 / 124.276 ms | 55.301 / 124.276 ms | 5,180.978 / 195.798 ms | 19,498.070 / 210.239 ms |
| Flush time, total / since-boot peak | 63.575 / 7.521 ms | 0 / 7.521 ms | 2,204.698 / 10.135 ms | 8,835.174 / 50.520 ms |
| Sampled software refresh gaps | — | — | 242.461–733.193 ms | 34.061–1,182.207 ms |

The waypoint window covers the first through last report with a redraw.
The sustained window extends from the cue to the stop, with redraws in
an 85.718 s span of reporting intervals. Pixels per delivered value
change include press/release redraws, and several changes may combine
in one refresh. Refresh gaps are between final flush callbacks, sampled
once per report with a refresh. They include input pauses. Physical
touch-to-visible latency was unmeasured.

The display stack had 6,580 bytes free after initialization, 4,596
bytes remaining after startup redraw, and a minimum of 4,196 bytes
under interaction. The 512-byte stop threshold stayed active. Runtime
heap minima were 198,844 bytes internal, 191,356 bytes DMA-capable
internal, and 13,955,176 bytes PSRAM. The first two categories overlap.

AMY render maxima on cores 0 and 1 reached 0.897 and 1.042 ms.
The peak blocking submission was 5.628 ms. The longest successful
submission interval was 12.690 ms, first recorded during idle and
unchanged through the stop. UART recorded 129,384 successful submissions,
including 27,792 during the sustained phase, with zero write failures,
UI or touch errors, recorded audio faults, or unexpected resets. No
timestamp or external waveform is available for the reported cut note.
The UART data establishes continued software submission and leaves the
physical audio event unresolved. All outstanding B3C gates remain open.

[UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-reference-20261224-142701-893/log.modula.20261224142833.txt)
[Write log](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-reference-20261224-142701-893/write.txt)
[Phase and stop record](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-reference-20261224-142701-893/phase-markers.txt)

### Local comparison against the saved Reference run

On 2026-12-24 the prepared Local image from the dirty R11 validation
tree at `007a1dcfa21a5112c4eea53741fa1c54ef1b5350` was written on COM7
at 115200 baud. The preflight rechecked the staged BIN and ELF hashes,
the existing recovery backup hash, MAC `90:e5:b1:ca:d1:14`, bootloader,
partition table and active OTA 1 records. Esptool verified the single
application-only write within `[0x3a0000, 0x4c7000)`. The `local` workload
booted from OTA 1 and remains installed. Quantized was not flashed.

Both captures include the approximately 30.25 s idle baseline with
zero flushes and approximately 12 min 31 s of ready-state telemetry.
The operator repeated the waypoint taps and the sustained sweep, stationary
hold and tap pattern. The table uses the first through last qualifying
redraw report in each marked activity phase, including intervening quiet
reports. Local activity outside the marked phases is included only in the
whole-run telemetry. Gesture timing, delivered value changes and redraw
coalescing differ between runs, so the normalized figures describe the
observed workload. The Reference soak ended early after the reported note.

| Measurement | Reference waypoint | Local waypoint | Reference sweeps | Local sweeps |
| --- | ---: | ---: | ---: | ---: |
| Redraw reporting span | 55.460 s | 50.418 s | 85.718 s | 100.836 s |
| Delivered value changes | 27 | 40 | 420 | 1,245 |
| Pixels flushed | 23,981,265 | 6,691,160 | 93,518,355 | 39,761,764 |
| Pixels flushed per value change | 888,195 | 167,279 | 222,663 | 31,937 |
| Flushes | 324 | 200 | 1,208 | 1,378 |
| Total LVGL handler time | 5,180.978 ms | 3,155.342 ms | 19,357.063 ms | 19,396.107 ms |
| Total flush time | 2,204.698 ms | 602.843 ms | 8,835.174 ms | 3,738.820 ms |
| Mean flush duration | 6.805 ms | 3.014 ms | 7.314 ms | 2.713 ms |
| Software refresh completions | 54 | 80 | 160 | 466 |
| Sampled software refresh intervals | 242.461–733.193 ms | 71.954–1,444.272 ms | 34.061–1,182.207 ms | 35.263–4,791.299 ms |

Local flushed 81.2% fewer pixels per waypoint change and 85.7% fewer
per sweep change. Whole-boot peak LVGL handler time fell from 210.239 ms
to 127.413 ms, the latter from the startup redraw. Peak flush time fell
from 50.520 ms to 10.633 ms. The operator rated Local noticeably smoother.
Software refresh interval samples include pauses between gestures.
Physical scanout and contact-to-visible latency were unmeasured.

| Whole-run audio and resource measurement | Reference | Local |
| --- | ---: | ---: |
| AMY peak render, core 0 / core 1 | 0.897 / 1.042 ms | 0.872 / 1.049 ms |
| Peak blocking audio write | 5.628 ms | 5.645 ms |
| Peak successful submission gap | 12.690 ms | 13.791 ms |
| Successful submissions | 129,384 | 129,388 |
| Display stack free after initialization / minimum | 6,580 / 4,196 B | 6,564 / 4,180 B |
| Internal heap minimum | 198,844 B | 198,828 B |
| DMA-capable internal heap minimum | 191,356 B | 191,340 B |
| PSRAM heap minimum | 13,955,176 B | 13,954,844 B |

Both peak submission gaps were already present during idle. The Local
capture recorded zero write failures, runtime faults, watchdogs or
unexpected resets and stayed above the 512-byte display-stack threshold.
The operator reported no recurrence of the cut note in the manual
phases. The earlier isolated audio observation remains open. Slider
ergonomics and dedicated touch tracing were deferred. All outstanding
B3C acceptance gates remain open.

[Local UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-local-20261224-145056-360/log.modula.20261224145227.txt)
[Local write log](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-local-20261224-145056-360/write.txt)
[Local phase record](../tulip/esp32s3/build/m1-012b3c2c/display-stage1/hardware-local-20261224-145056-360/phase-markers.txt)

## Stage 2A native physical viewport

The native R11 now uses the 1,024 × 600 panel dimensions for LVGL and
the RGB332 framebuffer, with a 1,024-byte pitch and a 60-row partial
render buffer. The GT911 still publishes calibrated, clamped panel
coordinates. LVGL uses those coordinates with zero display offset.
The Reference, Local and Quantized workload callbacks are unchanged.
The percentage-sized slider and value label lay out on the smaller
viewport. Use relative slider-track positions in future comparisons.

The existing LCD path still fills two bounce buffers in 12-row chunks.
The SDK advances in whole chunks and resets at the frame boundary.
Compile-time checks enforce RGB332, whole rows and exact frame divisibility.
Native fills each bounce row from the corresponding framebuffer row,
then applies the existing text and sprite overlays in the same order.
The native VSYNC callback keeps frame accounting and drops the inherited
600-row scroll update. The scroll arrays, row pointers and swap API have
only legacy callers and remain available in legacy firmware, which keeps
its 1,152 × 700 R11 logical surface.

| Resource | Stage 1 | Stage 2A | Expected reduction |
| --- | ---: | ---: | ---: |
| Framebuffer in PSRAM | 806,400 B | 614,400 B | 192,000 B |
| Partial LVGL band in PSRAM | 80,640 B | 61,440 B | 19,200 B |
| Scroll arrays and row pointers in internal RAM | 7,200 B | 0 B | 7,200 B |
| Pixels per full software redraw | 806,400 | 614,400 | 192,000 (23.8%) |

These are allocation payloads, before allocator overhead. The LCD still
scans the same 614,400 physical pixels. A full LVGL redraw still uses ten
bands. Hardware timing and actual heap minima remain to be measured.

Windows host checks passed using the actual native display code and pinned
LVGL host library. They covered full-screen and bottom-right partial
flushes, all 50 LCD bounce positions with buffer guards, text and sprite
overlays at panel boundaries, four LVGL touch corners, and cleanup at all
17 injected display allocation failures. The GT911 wrapper passed primary,
fallback, failure and both calibrated/clamped corner tests. The 14 startup
and 13 UI lifecycle/FIFO cases passed. The two affected legacy ESP32-S3
display translation units compiled with their existing legacy flags.
All three preserved Stage 1 headless executables reproduced their saved
23-event totals.

The existing 8 KiB display stack, canary and 512-byte diagnostic stop
threshold remain in force. The prior short-note observation and all
outstanding B3C hardware acceptance gates remain open.

### Stage 2A candidate pending flash approval

The incremental ESP-IDF 5.4.1 build targeted `TULIP4_R11` (`esp32s3`)
with native audio, diagnostics and the Local workload. Build metadata
reports `tulip-windows-baseline-57-g007a1dcf-dirty` at
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`. The build succeeded with
the compiler cache bypassed and temporary files redirected for that
process after the workspace cache and temporary directories failed.
Esptool validated the staged image checksum and digest.

| Artifact | SHA-256 |
| --- | --- |
| `display-stage2a/modula.bin` (1,204,016 B) | `5eee433a7886b41108661c4b839eaa6b11e2195e50cb8c14b15c2fdb09deae22` |
| `display-stage2a/modula.elf` | `5be30add719babdee6cf8573217e6500854780cdbf36dc6afabc2d2b85fed6df` |

With separate approval, apply the same simplified live preflight below
using these candidate hashes and the sector-rounded erase range
`[0x3a0000, 0x4c6000)`. At 115200 baud, issue a single application
write starting at `0x3a0000` and require standard esptool verification.
Keep the existing guarded UART capture for startup, screen edges, touch,
local redraws and simultaneous audio. Stage 1 Local was installed at
the build handoff.

[Stage 2A build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2a/build-temp-retry.log)
[Stage 2A image verification](../tulip/esp32s3/build/m1-012b3c2c/display-stage2a/image-info.txt)

### Stage 2A hardware result

On 2026-12-24 preflight verified the staged BIN and ELF, the recovery
backup hash, MAC `90:e5:b1:ca:d1:14`, the live bootloader and partition
table, and the stable OTA 1 selection. Esptool verified the single
1,204,016-byte application write at 115200 baud on COM7, within
`[0x3a0000, 0x4c6000)`. The candidate booted from OTA 1 and remains
installed. The operator confirmed that the background reached all four
edges, the knob and value tracked across the slider, and no visible or
audible issue occurred. Physical touch mapping outside the interactive
slider area and contact-to-visible latency were unmeasured.

| Startup and heap | Stage 1 Local | Stage 2A Local |
| --- | ---: | ---: |
| First full redraw, pixels / flushes | 806,400 / 10 | 614,400 / 10 |
| First redraw handler peak | 127.413 ms | 103.328 ms |
| First redraw combined flush time | 61.850 ms | 49.706 ms |
| Free internal RAM at audio readiness | 198,828 B | 206,160 B |
| Free DMA-capable internal RAM at audio readiness | 191,340 B | 198,672 B |
| Free PSRAM at audio readiness | 13,962,020 B | 14,173,220 B |
| Runtime PSRAM minimum | 13,954,844 B | 14,166,176 B |

The matched startup checkpoint gained 7,332 B of free internal RAM
and 211,200 B of free PSRAM. DMA-capable internal RAM overlaps the
internal heap figure. Internal and DMA minima matched the respective
audio-ready values. Both runs sampled 30.248 s of steady idle, with
zero flushes in those windows.

| Local sweep comparison | Stage 1 Local | Stage 2A Local |
| --- | ---: | ---: |
| Redraw reporting duration | 80.670 s | 80.668 s |
| Delivered value changes | 1,147 | 488 |
| Completed software refreshes | 433 | 290 |
| Flushes / pixels | 1,281 / 36,948,170 | 808 / 22,082,142 |
| Mean pixels per software refresh | 85,331 | 76,145 |
| Mean pixels per delivered value change | 32,213 | 45,250 |
| Total LVGL handler time / mean per call | 17,985.042 ms / 6.641 ms | 10,921.197 ms / 4.342 ms |
| Total flush time / mean per flush | 3,461.191 ms / 2.702 ms | 2,095.838 ms / 2.594 ms |
| Sampled software refresh gaps | 35.263–4,791.299 ms | 50.266–393.178 ms |

Stage 2A combines two marked sweep rounds, omitting the gap between them.
Stage 1 uses its first 16 sweep reports to match duration. Manual motion
and delivered changes differed. The smaller average refresh and shorter
flush demonstrate reduced work per observed refresh. The change in pixels
per value event is sensitive to input density and redraw coalescing.
Reported gaps include pauses, and the software metrics do not measure
LCD scanout. The waypoint cue window also included extra movement
(422 changes versus 40 on Stage 1), so it was excluded from the matched
sweep comparison. Its counters are retained in the raw capture.

| Whole-run diagnostics | Stage 1 Local | Stage 2A Local |
| --- | ---: | ---: |
| Ready-state observation | 751.079 s | 841.777 s |
| Peak display flush | 10.633 ms | 10.142 ms |
| AMY peak render, core 0 / core 1 | 0.872 / 1.049 ms | 0.861 / 1.074 ms |
| Peak blocking audio write | 5.645 ms | 5.535 ms |
| Peak successful submission gap | 13.791 ms | 13.602 ms |
| Successful submissions | 129,388 | 145,013 |
| Display stack after initialization / minimum | 6,564 / 4,180 B | 6,568 / 4,216 B |

Both peak submission gaps were first recorded at idle. Stage 2A
recorded zero write failures, UI or touch errors, audio faults, resets,
panics or watchdogs. The 512-byte stack stop threshold remained active.
The earlier isolated short note remains open, and all outstanding B3C
acceptance gates are preserved.

[Stage 2A UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2a/hardware-viewport-20261224-152635-937/log.modula.20261224152806.txt)
[Stage 2A phase record](../tulip/esp32s3/build/m1-012b3c2c/display-stage2a/hardware-viewport-20261224-152635-937/phase-markers.txt)
[Verified application write](../tulip/esp32s3/build/m1-012b3c2c/display-stage2a/hardware-viewport-20261224-152635-937/write.txt)

## Stage 2B framebuffer copy trial

The native RGB332 source rows are packed to the flush rectangle width.
The destination pitch is 1,024 bytes. The pinned LVGL refresh path clips
invalidations to the logical screen and applies the configured zero display
offset to the callback rectangle. At `x1 == 0` with a width of 1,024,
both pitches match and one `memcpy` can copy the entire band. Partial
rectangles still need one copy per row to preserve pixels outside the
rectangle. All payload bytes still need to be copied in this design.
The two PSRAM surfaces are allocated with 32-byte alignment. A full-width
destination row preserves that alignment, while partial-region start
addresses and source row pitches can vary. The Stage 2A ELF calls the
ESP32-S3 ROM `memcpy` at `0x400011f4` from the flush callback.

An isolated trial added the native-only full-width branch and retained
the row loop for partial rectangles. Both the current implementation
and the trial passed the pinned LVGL host tests for a full screen, a
full-width last row, a bottom-right partial redraw, and clipping beyond
the right and bottom edges. The same runs passed the bounce, overlay,
coordinate and allocation checks. Raw buffer comparisons also passed at
all benchmark sizes and alignments, including odd offsets.

The Windows host microbenchmark used the existing C library `memcpy`,
`-O2 -fno-builtin-memcpy`, and `QueryPerformanceCounter`. Each of two runs
used 11 alternating pairs per case, with warmed copies and a stream across
512 blocks in a 32 MiB allocation per buffer. Source and destination base
offsets were `(0, 0)`, `(4, 0)` and `(1, 3)` bytes from 64-byte-aligned
allocations. Positive deltas below represent time saved per flush region.

| Aligned region | Warm paired savings across both runs | Streaming paired savings across both runs |
| --- | ---: | ---: |
| 1,024 × 1 | 0.1–0.3 ns | −2.3 to −2.0 ns |
| 1,024 × 12 | 19.9–20.9 ns | 1.3–38.0 ns |
| 1,024 × 60 | 76.6–82.2 ns | 315.3–359.3 ns |

The warmed 60-row trials with offset buffers saved 59.9–153.6 ns per
region. Offset streaming tests varied from a 331.4 ns slowdown to a
388.9 ns saving. The 716 × 40 slider-like rectangle, 112 × 24 value
region and 3 × 2 edge block always used the row fallback. The largest
observed aligned saving across ten 60-row bands was about 3.6 µs on this
host. This benchmark does not establish timing for ESP32-S3 ROM `memcpy`,
PSRAM, or concurrent LCD and audio traffic.

Stage 2A Local used ten flushes for its first full-screen redraw, with
49.706 ms combined callback time. Its fixed-background interaction redraws were
local. The trial only benefits a full-width band, and the benchmark
showed no performance gain on the main Local redraw path. Keep the
current production row copy. No Stage 2B firmware image was needed.
Stage 2A remains installed and its open B3C gates are unchanged.

[Benchmark source](../tulip/esp32s3/build/m1-012b3c2c/display-stage2b/bench_copy.c)
[Isolated trial source](../tulip/esp32s3/build/m1-012b3c2c/display-stage2b/display_trial.c)
[First timing run](../tulip/esp32s3/build/m1-012b3c2c/display-stage2b/copy-host.csv)
[Repeat timing run](../tulip/esp32s3/build/m1-012b3c2c/display-stage2b/copy-host-repeat.csv)

## Stage 2C scanout review and recommendation

Stage 2A continuously scans its 1,024 × 600 RGB332 framebuffer from
PSRAM through two internal DMA-capable 12,288-byte bounce buffers. The
SDK pre-fills the buffers at panel start, refills from the GDMA EOF ISR,
and can also refill during the configured VSYNC restart. The SDK's
`pos_px` advances in 12,288-pixel increments, from 0 through 602,112.
RGB332 uses one byte per pixel, every chunk spans 12 whole rows, and
50 chunks exactly cover the frame. The SDK wraps after the last chunk.

Stage 2A already bypasses the legacy scroll tables and reads background
rows at the physical pitch. Each refill still computes row offsets and
wrap, copies 12 background rows, and checks the text and sprite layers
on each row. `display_reset_tfb` sets `tfb_active` to one and clears all
row lengths. The current image consequently reaches the text `memcpy`
with zero length on every row. The existing sprite branch skips sprite
composition because startup resets the active sprite count to zero.
The callback also reads touch state and takes two timer readings. Its
`bounce_time` and `bounce_count` are consumed by the legacy display
task. The Stage 2A native UART reports LVGL flushes, which are separate
from these refills, and provides no refill duration distribution or peak.

Native startup allocates and resets the display surfaces before starting
the core 0 display task, and the display task deletes the panel before
the coordinator frees the buffers. The native GT911 task publishes to
the LVGL FIFO. The native image excludes the MicroPython text, editor and
sprite writers and the USB cursor producer. The validation workload
uses an LVGL label, which renders into the background framebuffer.
The inherited flags and overlay row metadata allow ordinary legacy
writes and are not a synchronized native publication protocol.

After approval, choose the refill callback before panel start. Use a
native background-only callback for the current overlay-free profile,
with one ROM `memcpy` of `len_bytes` from `bg + pos_px` and no per-row
work. Keep the existing compositor available for an overlay-enabled
panel session and for legacy. Keep the selection fixed until panel
teardown. The same background is still written by LVGL while scanning,
with the existing framebuffer ownership and presentation semantics.
Treat the callback and source lifetime as part of that startup and
shutdown contract. Verify all SDK chunk offsets, first/last chunks and
wrap, and preserve the text/sprite composition tests for the fallback.

The linked callbacks and ROM `memcpy` are callable from the current
interrupt path. The whole operation is cache-dependent because the
background is in PSRAM. Both LCD RGB and GDMA cache-disabled ISR-safe
options are off in the baseline. Preserve that configuration and the
SDK restart behavior. Keep the callback free of allocation, logging,
blocking, and references to overlay data in background-only mode.

At the requested 28 MHz pixel clock with the R11 porch settings, nominal
timing is about 33.9 frames/s, 1,696 refills/s, and 549 µs for the LCD
to consume 12 active lines including horizontal blanking. These are
estimates before clock-divider effects, interrupt delay, FIFO behavior
and any restart prefill. Each background-only refill replaces 12 data
copies and 12 zero-length calls with one data copy, or roughly 39,000
fewer `memcpy` calls per second at that nominal rate. The background
traffic remains about 20.8 MB/s. Each measured microsecond saved per
refill would reclaim about 0.17 percentage points of one core at that
rate. Neither CPU savings nor end-to-end refill margin has been measured.

Keep the allocations for the first timing comparison. Later, the same
immutable panel profile could allocate or omit entire overlay resource
groups before panel start. Guard initialization, the overlay APIs and
shutdown consistently, and retain the allocation and composition path
for overlay-enabled sessions. No allocation or in-place activation
belongs in the refill callback.

| Allocations avoidable in an overlay-free session | Internal RAM | PSRAM |
| --- | ---: | ---: |
| Text pixel surface, row lengths and four text cell planes | 26,800 B | 614,400 B |
| Sprite RAM, row IDs, metadata and collision storage | 34,336 B | 0 B |
| Total allocation payload | 61,136 B | 614,400 B |

For the next approved diagnostic, use the same validation-only probe for
the Stage 2A compositor and the trial callback. Read the IRAM SDK
microsecond timer at entry and after filling. Publish fixed 32-bit
cumulative count, total microseconds and maximum in internal DRAM.
Use a bounded local interrupt mask only around the counter update if
needed to serialize EOF and VSYNC refill writers on core 0. The main
validation task can read aligned counters atomically and report deltas
without resetting counters on the ISR side. Keep the same measurement
cost on both paths and avoid duplicating the old native timer accounting.
The callback interval includes copy time and interruption inside the
callback. It excludes pending time before entry and SDK work after return.
Physical LCD timing or an external trace is needed to determine actual
deadline margin. Report idle and matched redraw windows with audio active,
including refill count, mean work, worst observed refill, per-core render
timing, submission gaps and faults. The core 0 refill can delay the AMY
worker on the same core, and both audio cores can contend for memory
bandwidth. Keep the earlier short-note observation and all B3C gates open.

### Stage 2C implementation and measurement contract

Both diagnostic configurations use the existing Local workload and all
17 display allocations. Before panel creation, the selected image sets
the callback that will be registered for that panel session. Its refill
algorithm is fixed by the build. `COMPOSITOR` uses the existing row and
overlay composition. `BACKGROUND` copies each valid 12,288-byte RGB332
chunk with one ROM `memcpy`. The native entry rejects a second start
while the panel handle is live. Teardown releases that handle only after
the SDK confirms deletion, and the startup coordinator still gates buffer
deallocation on confirmed shutdown. The legacy display timing and
compositor path are unchanged.

The two diagnostics run the same validation and timer probe. They check
the destination, the exact SDK chunk length, and that the source begins
at a whole chunk boundary within the frame. A rejected request performs
no framebuffer read or bounce-buffer write. Its cumulative `invalid`
count is reported and any nonzero value stops hardware observation.

The report line `B3C-2c refill` identifies the mode. `count` and `total_us`
are unsigned deltas since the previous successful snapshot, while
`max_us` and `invalid` are cumulative since boot. The probe uses two
IRAM SDK timer reads and 20 B of fixed internal DRAM, including the
publication sequence. Startup, EOF and VSYNC use the same probe. A short
local interrupt mask serializes counter writes on the panel core after
the measured interval. The validation task uses atomic reads and at most
four attempts to take a coherent snapshot. If it misses a stable snapshot,
it prints `snapshot_unavailable=1` and the next successful report covers
the longer window. There is no ISR printing or allocation.

The timer runs at microsecond resolution. The measurand includes range
validation, the fill operation and any preemption inside that interval.
It excludes the counter publication, IRQ dispatch and SDK work outside
the callback, so it is not end-to-end refill latency or deadline margin.
The first report can include task-context prefill and boot scanout. In
later windows, divide `total_us` by `count` for the observed mean and
by the UART reporting window for the measured callback share of a core.
Compare whole-run maxima as well as window means. The timer, checks and
publication add diagnostic overhead on both paths. Wall-clock overhead
and production audio interference remain unmeasured on the device.

The two host configurations passed all 50 chunk positions, the next
frame's first chunk, ten invalid requests with guarded buffers, timer
wrap and coherent snapshots under concurrent reading. They also passed
full and partial LVGL redraws, four touch corners, text/sprite compositor
output, and cleanup at all 17 allocation failure points. The default
startup and UI suites passed 14 and 13 cases respectively, the GT911
wrapper passed five cases, and both affected legacy ESP32-S3 display
translation units compiled with the existing legacy flags.

The conventional Windows wrapper selects `-ValidationRefill COMPOSITOR`
or `-ValidationRefill BACKGROUND` with `-Native -NativeAudio
-NativeValidation -ValidationWorkload LOCAL`. Its default `OFF` preserves
ordinary startup without the refill probe. Data collection requires
separate application-only flash approval for each staged image.

### Stage 2C candidates pending flash approval

Both incremental images target `TULIP4_R11` (`esp32s3`) with ESP-IDF
5.4.1 and build version `tulip-windows-baseline-57-g007a1dcf-dirty`
at `007a1dcfa21a5112c4eea53741fa1c54ef1b5350`. The Windows build
used process-local temporary paths and bypassed the compiler cache.
Esptool verified each image checksum and digest and matched the embedded
ELF SHA-256. Linked-symbol checks place the callback and timer in IRAM
and the 20 B of counters in internal DRAM. The valid background branch
has one call to ROM `memcpy` and the control has one call to the existing
compositor. Both use two timer calls and the same counter publication.

| Candidate | BIN size | Planned OTA 1 erase range | BIN SHA-256 | ELF SHA-256 |
| --- | ---: | --- | --- | --- |
| `display-stage2c/compositor` | 1,204,512 B | `[0x3a0000, 0x4c7000)` | `131a325d239892eaa628bb3709ea13b623bbc6f7604cc86f5e02798ce6784cb9` | `31573d68dc4e69d9202f3ebe93de8e383c31ced06966b09d682b63c82df17e95` |
| `display-stage2c/background` | 1,203,856 B | `[0x3a0000, 0x4c6000)` | `67398eb6c4e1a7f9c34c4b639bf17bacb07cfc596423dd709d10f2e3204a1d0e` | `99366b63159aeb66222873e03279ae5e820b3fdcac3fec92b99cc23546e28de0` |

After approval, use the simplified application-only procedure with
the corresponding hash and range. Capture startup separately, then
compare equal steady idle windows and the same Local input sequence
with recurring Juno notes. Require the correct `refill` mode, advancing
counts and `invalid=0`, and retain the existing 512-byte display-stack
stop threshold and other diagnostic stop conditions. The Stage 2A image
remains installed, and all outstanding B3C hardware gates remain open.

[Compositor build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2c/compositor/build.log)
[Background build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2c/background/build.log)

### Stage 2C matched hardware results

Both prepared images passed live preflight against the R11 on COM7,
MAC `90:e5:b1:ca:d1:14`. The BIN and ELF hashes, bootloader and
partition table, and stable OTA 1 selection matched. Esptool verified
both application-only writes at 115200 baud. Compositor used
`[0x3a0000, 0x4c7000)` and Background-only used `[0x3a0000, 0x4c6000)`.
Background-only remains installed.

| Refill metric | Compositor idle | Background-only idle | Compositor Local sweep | Background-only Local sweep |
| --- | ---: | ---: | ---: | ---: |
| Reporting window | 30.290 s | 30.290 s | 25.243 s | 25.241 s |
| Refills | 51,351 | 51,350 | 42,810 | 42,805 |
| Refills per second | 1,695.33 | 1,695.29 | 1,695.92 | 1,695.84 |
| Mean callback time | 166.428 µs | 161.322 µs | 170.168 µs | 165.194 µs |
| Callback time per elapsed second | 282.151 ms | 273.487 ms | 288.590 ms | 280.143 ms |
| Estimated core 0 share in measured callback | 28.215% | 27.349% | 28.859% | 28.014% |

The idle comparison uses the first six post-ready reports. The sweep
comparison uses the first five reports starting with the first redraw
in each marked interaction phase. Those sweep windows contained
325 versus 237 value changes, 361 versus 362 flushes, and 9,433,370
versus 9,371,192 flushed pixels. Mean LVGL handler time per call was
5.845 versus 5.412 ms and mean flush time was 2.594 versus 2.433 ms.
Manual cadence and invalidation coalescing limit causal interpretation
of the LVGL and audio timing differences. Activity after the marked
Background-only comparison window contributes to whole-run maxima.

Background-only saved 5.106 µs per refill at idle and 4.974 µs during
the selected sweep windows, reducing the measured share of core 0 by
0.866 and 0.845 percentage points respectively. The callback measure
includes any interruption between its timer reads and excludes interrupt
delivery, SDK work outside the callback and counter publication. These
results do not measure the complete ISR, actual LCD scanout or refill
deadline margin.

| Whole-run diagnostic | Compositor | Background-only |
| --- | ---: | ---: |
| Ready-state observation | 1,049.827 s | 302.906 s |
| Peak refill observed since boot | 1,266 µs | 414 µs |
| Peak LVGL handler | 103.220 ms | 101.499 ms |
| Peak LVGL flush | 56.190 ms | 8.795 ms |
| Audio peak render, core 0 / core 1 | 0.856 / 1.057 ms | 0.900 / 1.054 ms |
| Peak blocking audio write | 5.535 ms | 5.552 ms |
| Peak successful submission gap | 13.618 ms | 13.589 ms |
| Successful audio submissions | 180,852 | 52,184 |
| Display stack after init / minimum | 6,568 / 4,216 B | 6,568 / 4,216 B |
| Minimum free internal RAM | 206,144 B | 206,656 B |
| Minimum free DMA-capable internal RAM | 198,656 B | 199,168 B |
| Minimum free PSRAM | 14,166,176 B | 14,166,176 B |

The observed refill maxima are cumulative, include startup and come
from captures of unequal length. They do not establish a worst-case
bound. Both captures had zero invalid refills, audio write failures,
UI or touch errors, recorded audio faults or unexpected resets. The
operator reported no visible artifacts or audible anomaly on either
image. The previous isolated short note and all outstanding B3C
acceptance gates remain open, including external audio timing.

[Compositor UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2c/hardware-compositor-20261224-164158-460/log.modula.20261224164329.txt)
[Background-only UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2c/hardware-background-20261224-170113-054/log.modula.20261224170244.txt)

## Stage 2D background-only allocations

`BACKGROUND_ONLY` selects the native boot profile at build time and
keeps the Stage 2C contiguous refill and timing probe. The startup
coordinator allocates the physical RGB332 framebuffer and LVGL band
before starting the panel owner. The overlay allocations, resets and
panel readiness dependency are omitted in this profile. There is no
runtime profile change or deferred allocation. Existing shutdown still
frees display buffers only after confirmed panel and touch shutdown.
`BACKGROUND`, `COMPOSITOR` and `OFF` retain the overlay allocations.

The excluded MicroPython editor, text and sprite interfaces are the
direct users of overlay storage. The native GT911 FIFO and LVGL text
widgets use their existing paths. Public void overlay operations return
without modifying state in this profile, and overlay-size and collision
queries return zero. The shared bounce compositor and VSYNC cursor
update also avoid overlay storage in this profile. Legacy logic and
overlay-enabled rendering retain their existing behavior.

| Display allocation payload | Stage 2C Background | Stage 2D Background-only | Reduction |
| --- | ---: | ---: | ---: |
| PSRAM | 1,290,240 B | 675,840 B | 614,400 B |
| Internal RAM | 61,136 B | 0 B | 61,136 B |
| Allocation calls | 17 | 2 | 15 |

The host tests counted the actual allocation requests through the same
display code. Xtensa disassembly confirmed that the candidate calls
only the two framebuffer and draw-buffer allocations in `display_init`,
and still uses one ROM `memcpy` and two timer reads in the refill probe.
The linked internal BSS is also 16 B smaller than Stage 2C Background.
On-device heap deltas remain pending. Payload savings exclude allocator
overhead and do not include any changes to the SDK bounce buffers or
LVGL object allocations.

Both host profiles passed the native viewport and boundary tests,
including both allocation failures on Stage 2D and all 17 on the
overlay-enabled profile. The tests exercised disabled overlay APIs,
the compositor and background refill, guarded chunk boundaries and wrap,
concurrent refill snapshots and cleanup. The 14 startup, 13 UI and
five GT911 cases passed. The two legacy display translation units also
compiled with their original target flags.

### Stage 2D candidate pending flash approval

The incremental ESP-IDF 5.4.1 build used `TULIP4_R11` (`esp32s3`),
version `tulip-windows-baseline-57-g007a1dcf-dirty` at
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`, and native audio, Local
validation and `-ValidationRefill BACKGROUND_ONLY`. Temporary files
were redirected for this build process and the compiler cache was
bypassed. Esptool verified the candidate checksum, digest and ELF pairing.

| Artifact | SHA-256 |
| --- | --- |
| `display-stage2d/modula.bin` (1,203,136 B) | `6fa9470cc4e2c839d447a0d27b0139d6e5df669e0b7d5f4b980961a75afe01c3` |
| `display-stage2d/modula.elf` | `a60b6f5d0686ac569b492b110910bab4b2a5e2410f255f06a09d7492ad70bebf` |

The proposed write is application-only at 115200 baud into OTA 1,
with erase range `[0x3a0000, 0x4c6000)`. After approval and the same
live preflight, require `display_profile=background-only`, `refill
mode=background`, and `invalid=0`. Compare matched audio-ready heap
and idle/interaction telemetry with the Stage 2C Background baseline.
The 8 KiB display stack, canary and 512-byte stop threshold remain in
force. Stage 2C remains installed. All outstanding B3C gates remain open.

[Build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2d/build.log)
[Image verification](../tulip/esp32s3/build/m1-012b3c2c/display-stage2d/image-info.txt)

### Stage 2D hardware results

The staged image and matching ELF, the R11 MAC
`90:e5:b1:ca:d1:14`, and the live bootloader, partition table and
active OTA 1 records verified. The single application write at 115200
baud covered `[0x3a0000, 0x4c6000)` and passed standard esptool
verification. Stage 2D remains installed. The operator confirmed
correct display and touch operation with no visible or audible issue.

**Minor diagnostic configuration issue.** The intended
`display_profile=background-only` marker was absent.
The generated compiler commands show that the later `TULIP`
source property replaced the profile define for `native_main.c`
only. The profile define remained present in both display files.
The host initially paused on the missing marker. The staged hash,
verified write, two-allocation target disassembly, active
`refill mode=background`, and the measured startup heap signature
confirmed the candidate. The capture was checked from the first boot
with the original runtime fault, reset, refill and stack checks.
No firmware was changed or reflashed to recover the banner.
When this diagnostic is next revised, append `TULIP` to the existing
source definitions so the profile marker survives configuration.

| Audio-ready heap | Stage 2C Background-only | Stage 2D | Gain |
| --- | ---: | ---: | ---: |
| Free internal RAM | 206,656 B | 267,880 B | 61,224 B |
| Free DMA-capable internal RAM | 199,168 B | 260,392 B | 61,224 B |
| Largest internal block | 143,360 B | 204,800 B | 61,440 B |
| Largest DMA-capable internal block | 143,360 B | 204,800 B | 61,440 B |
| Free PSRAM | 14,173,220 B | 14,787,636 B | 614,416 B |
| Minimum PSRAM during the run | 14,166,176 B | 14,780,592 B | 614,416 B |

The internal and DMA-capable free counts overlap and each stayed at
its audio-ready minimum. The observed gains include allocator and
linker effects as well as the planned allocation payload removal.

| Matched window | Stage 2C Background-only | Stage 2D |
| --- | ---: | ---: |
| Idle duration | 30.290 s | 30.290 s |
| Idle refill count | 51,350 | 51,350 |
| Idle mean refill | 161.322 µs | 161.371 µs |
| Sweep duration | 25.241 s | 25.242 s |
| Sweep changes / flushes | 237 / 362 | 313 / 432 |
| Sweep pixels flushed | 9,371,192 | 11,276,097 |
| Sweep refill count | 42,805 | 42,805 |
| Sweep mean refill | 165.194 µs | 166.101 µs |
| Sweep mean LVGL handler per call | 5.412 ms | 5.891 ms |
| Sweep mean flush | 2.433 ms | 2.407 ms |

The idle window uses the first six post-ready reports. The interaction
window uses five reports starting at the first redraw of the Local UI
after the cue. The delivered input and pixels differed, which limits
causal interpretation of timing differences during the sweeps.
Refill metrics measure time inside the callback probe. Interrupt entry,
SDK work outside the callback, and physical scanout remain unmeasured.

| Whole-run diagnostics | Stage 2C Background-only | Stage 2D |
| --- | ---: | ---: |
| Ready-state duration | 302.906 s | 302.892 s |
| Peak refill | 414 µs | 418 µs |
| Peak LVGL handler | 101.499 ms | 101.472 ms |
| Peak flush | 8.795 ms | 49.957 ms |
| AMY render maxima, cores 0 / 1 | 0.900 / 1.054 ms | 0.912 / 1.054 ms |
| Peak blocking audio write | 5.552 ms | 5.514 ms |
| Peak successful submission gap | 13.589 ms | 13.568 ms |
| Successful audio submissions | 52,184 | 52,181 |
| Display stack after initialization / minimum | 6,568 / 4,216 B | 6,560 / 4,208 B |

Stage 2D recorded zero invalid refills, UI or touch errors, audio
write failures, recorded audio faults, or unexpected resets.
Both runs stayed above the 512-byte stack threshold. All outstanding
B3C gates remain open, including the earlier isolated audio observation.

[Stage 2D UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2d/hardware-background-20261224-171409-537/log.modula.20261224171540.txt)
[Stage 2D verified write](../tulip/esp32s3/build/m1-012b3c2c/display-stage2d/hardware-background-20261224-171409-537/write.txt)

## Stage 2E direct PSRAM scanout feasibility

The pinned ESP-IDF 5.4.1 and ESP32-S3 support a single driver-owned
PSRAM framebuffer in continuous RGB mode. Use `num_fbs=1`,
`fb_in_psram=1`, `no_fb=0` and `bounce_buffer_size_px=0`. Keep the R11
eight data lines, 8 bits per pixel, pin mapping, timing and polarity.
The driver derives bits per pixel from its 8-bit data width when the
override is zero. It allocates the frame with PSRAM and DMA capabilities,
configures the LCD GDMA TX channel for external memory and links it
directly to the framebuffer. The byte pattern is the existing RGB332
pattern on the same pins. The configure and restart paths are feasible
in source for the verified R11 profile. Direct scanout at its nominal
28 MHz pixel clock remains untested on this panel.
[Pinned ESP32-S3 RGB LCD guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html)

The S3 driver links a separate restart descriptor with a 17-byte
offset at 8 bpp. The pinned GDMA TX configuration on the verified
board reports one-byte buffer alignment, so the source permits this
offset. DMA descriptor storage still lives in internal RAM. Check
creation and restart on the device. A different external-memory
alignment profile would need its own review.
[Pinned RGB panel driver](../.idf/esp-idf-v5.4.1/components/esp_lcd/rgb/esp_lcd_panel_rgb.c)
[Pinned GDMA transfer configuration](../.idf/esp-idf-v5.4.1/components/esp_hw_support/dma/gdma.c)

### Ownership and partial rendering

Keep `LV_DISPLAY_RENDER_MODE_PARTIAL`, the 61,440-byte LVGL band,
and the existing RGB332 row copy. The panel owns the 614,400-byte
framebuffer and the display task borrows its address from
`esp_lcd_rgb_panel_get_frame_buffer()` after panel creation. Allocate
only the LVGL band in the app-side startup path for direct mode. On the
pinned implementation, the getter advances its variadic argument list
once after the last output. Supply a typed null trailing `void **`
argument for the single-frame call to avoid reading a missing argument.
Validate the borrowed base and its cache-line alignment. Fill and
publish the initial framebuffer before starting stream mode.

Keep the display task as sole CPU framebuffer writer. After copying
each LVGL rectangle, write back dirty cache lines with task-context
`esp_cache_msync(..., ESP_CACHE_MSYNC_FLAG_DIR_C2M)` before
`lv_display_flush_ready()`. The current data cache uses 32-byte lines.
Round ranges within the framebuffer and bound each writeback call,
including full-width startup bands. Reused LVGL storage is safe once
the copy and writeback return. Cache publication gives EDMA access to
current data but does not make a single-buffer update atomic at scanout.
Mixed old and new rows remain possible.

The public `esp_lcd_panel_draw_bitmap()` copy path also accepts a packed
band with the current zero-offset geometry. Its rotation-zero case
writes back full row spans, ignores the cache sync return value, and
relinks the stream. The app row copy with explicit, bounded writeback
keeps the existing flush semantics and allows sync failures to be
reported. The current SDK config has chunked C2M operations disabled.
One large operation can extend an interrupt-masked critical section and
interfere with audio service. Start with cache-line-rounded row spans
and a small bounded group for physically contiguous full-width rows.
Measure that cost separately and include it in LVGL flush timing.
[Pinned cache synchronization implementation](../.idf/esp-idf-v5.4.1/components/esp_mm/esp_cache.c)
[ESP-IDF v5.4.1 cache writeback configuration](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/kconfig.html#config-esp-mm-cache-msync-c2m-chunked-ops)

Create the panel, acquire its framebuffer, publish initial contents,
register callbacks, and start scanout on the current display core.
Require success at each step before publishing readiness. The driver
cleans up creation failures internally. After later failures, stop LVGL
use and delete any created panel on that core. The SDK releases its DMA
chain and framebuffer. Clear the app's borrowed pointer after confirmed
deletion and exclude it from app-side free. Keep the existing quiescence
rule if teardown fails or times out. Select mode before startup and keep
the validated Stage 2D artifact available for separately approved reversal.

### Resource and timing comparison

| Resource or workload | Stage 2D bounce | Single-frame direct estimate |
| --- | ---: | ---: |
| PSRAM framebuffer and LVGL band payload | 675,840 B | 675,840 B |
| Internal bounce payload | 24,576 B | 0 B |
| Main DMA descriptors, plus one restart descriptor in each mode | 8 | 151 |
| Net internal payload improvement, excluding allocator overhead | — | 22,860 B |
| Continuous framebuffer reads at measured frame cadence | about 20.8 MB/s by CPU | about 20.8 MB/s by EDMA |
| Internal bounce writes and DMA reads | about 20.8 MB/s each | 0 |
| Time measured inside the refill callback at idle | 273.571 ms/s | callback absent |
| Time measured inside the refill callback in the matched Local sweep | 281.672 ms/s | callback absent |

The descriptor estimate uses 4,095 bytes of payload per descriptor at
one-byte alignment and a 12-byte descriptor on this 32-bit target.
The net internal estimate is 24,576 B minus 143 additional descriptors.
Queue structures, allocator alignment and fragmentation can change
actual free heap and largest-block results. The framebuffer bandwidth
comes from Stage 2D's measured refill count and chunk size. The panel
can demand about 28 MB/s during active pixels at the requested PCLK.
The matched Stage 2D Local window copied about 0.447 MB/s of updated
pixels from the LVGL band to the framebuffer. Direct mode keeps that
payload and additionally needs cache writeback of dirty lines, with
some line-rounding overhead. These are transfer estimates. Physical bus
traffic will depend on caching, burst behavior and concurrent activity.

The potential gross saving is about 27.4 percentage points of one core
at idle and 28.2 in the Stage 2D comparison window. These values come
from the timed refill callback and exclude work outside it. Direct mode
still runs frame-level EOF and VSYNC handling, including the configured
per-VSYNC restart. Writeback and memory contention can offset the CPU
savings during redraw. Measure net CPU headroom before claiming a gain
of either amount.

### Risks and experiment recommendation

Direct scanout removes the CPU copy and the buffering that absorbs short
PSRAM service gaps. EDMA and CPU traffic contend for PSRAM, including
AMY work and the current PSRAM-resident instruction and read-only data
segments. Flash and PSRAM also share the memory SPI path. On starvation
the LCD can emit dummy pixels and lose alignment. The existing
`CONFIG_LCD_RGB_RESTART_IN_VSYNC` runs the S3 restart link in direct mode
as well. This can recover subsequent frames but cannot protect the
affected frame. A restart or a DMA EOF count alone does not prove that
the panel displayed the frame cleanly. The I2S DMA buffers and descriptors
use internal RAM. Audio can still be affected by PSRAM arbitration,
GDMA service and cache-sync interrupt latency, even with less refill
work on the core 0 AMY renderer.
[Pinned ESP32-S3 RGB LCD guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html)
[Pinned ESP32-S3 external RAM guide](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-guides/external-ram.html)

Both PSRAM instruction and read-only data flags are enabled in the R11
baseline. The pinned SPI1 application path keeps caches enabled for
that combination. LCD RGB and GDMA cache-disabled ISR-safe options are
off. CPU framebuffer access and publication still depend on the cache,
and direct DMA still depends on PSRAM and its shared bus. Continuous
operation during a genuinely cache-disabled interval or flash write is
an open requirement. Keep the first experiment free of intentional
flash writes. Preserve storage, OTA and external I2S acceptance gates.
[Pinned SPI flash application arbitration](../.idf/esp-idf-v5.4.1/components/spi_flash/spi_flash_os_func_app.c)

Recommend one reversible, opt-in direct diagnostic after review. Keep
Stage 2D as control and use the same board, PCLK and timings, 8 KiB
stack, Local graphics and periodic audio. Hold geometry, pin mapping,
clock, audio, task priorities and dependency pins constant. Before a
hardware run, verify ownership and cleanup at every startup failure
point and verify cache-line ranges at the four display edges. On target,
compare matched idle and redraw windows, including panel edges and a
known visual pattern for shifts or tearing. Record separate writeback
and flush times, comparable CPU headroom, LVGL timing, heap minima and
largest DMA blocks, audio render time and submission gaps, and any
visible or audible anomaly. Retain the existing stop conditions and
reject a candidate that introduces scanout corruption or audio faults.
The expected idle CPU and RAM opportunity justifies this isolated trial.
Direct scanout stability and net benefit remain to be demonstrated.

### Stage 2E opt-in implementation

`-ValidationRefill DIRECT_PSRAM` selects the direct diagnostic. Its matched
`BACKGROUND_ONLY` control uses the Stage 2D bounce path with the same new
frame and task-runtime reporting. The existing native defaults and legacy
configuration are preserved. The build appends `TULIP` to source definitions
so both profiles retain the Stage 2D boot marker. The direct image also
identifies itself as `scanout=direct-psram`.

The direct panel creates one 614,400 B DMA-capable PSRAM framebuffer.
The app allocates only the existing 61,440 B LVGL band. On the display
core, the panel lends the framebuffer after creation. The startup path
checks that the surface is in external RAM and its base is on a 32-byte
cache line before filling and publishing it. The app never frees the
borrowed buffer. LVGL is deinitialized before panel deletion, and the
borrowed address is cleared only after successful deletion. The existing
startup coordinator retains allocations if it cannot confirm teardown.

LVGL still row-copies bands in RGB332 partial mode. The direct path checks
rectangle bounds, publishes only cache lines intersecting each modified
row, and groups contiguous full-width rows in runs of at most 4,096 B
per `esp_cache_msync` C2M call. It uses the same maximum during initial
publication. The pinned cache implementation masks interrupts during each
writeback critical section. The 4 KiB bound limits the span of each call
and leaves hardware masking time to be measured. A writeback error latches
a display fault and prevents further copy/writeback calls. The owner
returns through its normal LVGL and panel cleanup on the next handler
return. The driver is still a single buffer with asynchronous scanout.

Both images report `B3C-2c scanout` with ESP-timer wall and per-core
FreeRTOS idle-task runtime deltas, VSYNC and frame-buffer event deltas,
and writeback count, total time, lifetime peak and cumulative errors.
Writeback is zero on the bounce control, which keeps its refill probe.
The idle deltas use the pinned ESP-timer scheduler accounting. ISR time
can be charged to the interrupted task, including idle, and current idle
time can be posted at a later context switch. Treat the readings as
comparable scheduler runtime over matched windows. Use the refill and
writeback measurements as additional evidence rather than treating
idle-task time alone as a complete CPU or ISR measurement. The frame-buffer
event is produced by the driver at bounce completion on the control and
by GDMA EOF in direct mode. Neither it nor VSYNC is a hardware underrun
counter. The pinned public interface exposes no RGB underrun counter.
Keep visual shift/flicker checks and audio stop conditions during hardware
review. No GPIO, timing, audio or task-scheduling configuration changed.

Host checks covered one failed app allocation in direct mode, both
allocations in the bounce control, null and misaligned borrow attempts,
initial whole-frame writeback and an injected writeback error. Full redraws
and a bottom-right partial redraw used aligned spans within the frame;
the exact corner rectangle synchronized two 32-byte spans. The test also
confirmed that app cleanup leaves the driver-owned address intact.
Startup regressions passed all 14 cases. The UI suite passed its 13 existing
cases plus writeback error and writeback error with failed panel stop.
Both affected legacy display files compiled with their target flags.

### Stage 2E images pending flash approval

The incremental pair was built for `TULIP4_R11` (`esp32s3`) with
ESP-IDF 5.4.1, native audio and the Local workload. The dirty build version
is `tulip-windows-baseline-57-g007a1dcf-dirty` at
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`. The Windows builds bypassed
the compiler cache and used process-local temporary paths. Esptool
verified the staged checksums, digests and corresponding ELF hashes.
Linked checks found the corrected profile banner and per-core runtime
API in both images, and the direct image's driver framebuffer getter
and single app-side allocation. The bounce control retained two
app-side allocations and its refill callback.

| Candidate within `display-stage2e` | BIN size | BIN SHA-256 | ELF SHA-256 |
| --- | ---: | --- | --- |
| `background_only` | 1,203,696 B | `f08466c35aa36b1b0f2f75e54a3512111e49a9a1ef83b458d8daa4d3ca00d72a` | `b4eb3615f7dc80f52015dc094217b44481e7ec1e86f17a75c0bbbc3179f53fd9` |
| `direct_psram` | 1,203,808 B | `f2bedc466131e11b9015fed9f8db3dfc3ae0220c4a133b3720991b9fbc0f6a6c` | `e23445792086b8da844f710fee70acd9839e5d6d752661f34907627032b403cd` |

Both round to the proposed application-only erase range
`[0x3a0000, 0x4c6000)` on the existing OTA 1 layout at 115200 baud.
After approval, use the simplified preflight and confirm the distinct
scanout mode on boot. Keep startup measurements separate from matched
idle and Local windows. Require zero writeback errors on direct mode,
zero invalid refills on the control, advancing frame counts, and the
existing stability, audio and 512-byte display-stack stop conditions.
Stage 2D remains installed. All outstanding B3C hardware gates remain open.

[Matched bounce build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2e/background_only/build.log)
[Direct build log](../tulip/esp32s3/build/m1-012b3c2c/display-stage2e/direct_psram/build.log)

### Stage 2E matched R11 hardware results

Both prepared images passed the live preflight on COM7, MAC
`90:e5:b1:ca:d1:14`, including image hashes, bootloader and partition
table, active OTA 1 and partition fit. Both single application writes
at 115200 baud passed esptool verification within
`[0x3a0000, 0x4c6000)`. The corrected boot banner appeared in both
captures. Direct PSRAM remains installed. The operator reported no
visible or audible issue in either Local sweep.

| Metric | Bounce idle | Direct idle | Bounce sweep | Direct sweep |
| --- | ---: | ---: | ---: | ---: |
| Scheduler reporting window | 30.375 s | 30.336 s | 25.324 s | 25.293 s |
| Core 0 idle / non-idle | 94.875 / 5.125% | 96.826 / 3.174% | 75.838 / 24.162% | 85.601 / 14.399% |
| Core 1 idle / non-idle | 89.864 / 10.136% | 92.391 / 7.609% | 88.750 / 11.250% | 91.082 / 8.918% |
| VSYNC / frame-buffer events | 1,030 / 1,030 | 1,029 / 1,029 | 859 / 859 | 857 / 857 |
| VSYNC rate | 33.910 Hz | 33.920 Hz | 33.920 Hz | 33.883 Hz |
| Cache writeback calls | 0 | 0 | 0 | 22,242 |
| Mean writeback duration | — | — | — | 18.691 µs |
| Mean LVGL handler duration | 0.052 ms | 0.041 ms | 11.860 ms | 5.316 ms |
| Mean LVGL flush duration | — | — | 2.405 ms | 3.024 ms |
| Delivered slider value changes | 0 | 0 | 402 | 362 |
| Pixels flushed | 0 | 0 | 19,749,904 | 13,672,118 |

Idle windows use the first six post-ready samples. Sweep windows use
the first five reports beginning with the first redraw of the marked
phase. Direct PSRAM increased measured scheduler idle time by 1.951
percentage points on core 0 and 2.527 on core 1 at idle. Interrupt time
can be charged to the interrupted task, including idle. The bounce
probe separately measured 27.322% of one core within the idle refill
callback. That figure is removed callback work, not a directly
measured net CPU saving. Fewer pixels and a different delivered input
count in Direct PSRAM limit attribution under load. Across the full
ready-state captures Direct handled 2,733 slider changes and 117.3
million flushed pixels versus 1,297 and 61.3 million on the control.
Whole-run core 0 scheduler idle was 88.939% and 89.912% respectively,
so the short matched-window improvement is not a whole-run CPU claim.

| Audio-ready heap | Bounce control | Direct PSRAM | Change |
| --- | ---: | ---: | ---: |
| Free internal RAM | 267,824 B | 290,968 B | +23,144 B |
| Free DMA-capable internal RAM | 260,336 B | 283,480 B | +23,144 B |
| Largest internal or DMA-capable block | 204,800 B | 229,376 B | +24,576 B |
| Free PSRAM | 14,787,636 B | 14,787,648 B | +12 B |
| Minimum free PSRAM during capture | 14,780,592 B | 14,780,604 B | +12 B |

The internal and DMA-capable heap figures overlap and both stayed
at their respective audio-ready minima. PSRAM use was effectively
unchanged at audio readiness.

| Whole-run diagnostic | Bounce control | Direct PSRAM |
| --- | ---: | ---: |
| Ready-state observation | 303.820 s | 303.478 s |
| Successful audio submissions | 52,341 | 52,281 |
| Peak audio render, core 0 / core 1 | 0.890 / 1.075 ms | 1.053 / 0.681 ms |
| Peak blocking audio write | 5.579 ms | 5.584 ms |
| Peak successful submission gap | 13.437 ms | 8.315 ms |
| Peak LVGL handler | 105.558 ms | 96.110 ms |
| Peak LVGL flush | 8.844 ms | 64.733 ms |
| Cache writeback calls, including startup | 0 | 185,685 |
| Mean writeback, including startup | — | 18.872 µs |
| Peak writeback | — | 2,086 µs |
| Display stack minimum remaining | 4,184 B | 4,104 B |

Direct had 300 writeback calls at initial framebuffer publication and
the startup redraw, averaging 46.920 µs with a peak of 1,043 µs.
The timed cache API interval includes any time interrupting the call.
It does not isolate interrupt masking time. The Direct run's long
LVGL flush warrants attention even though the operator reported no
corresponding visible issue. Frame-buffer events mean bounce completion
on the control and DMA EOF on Direct. The SDK exposes no LCD underrun
counter here, so these event counts do not certify physical scanout.

Both images recorded zero available scanout errors, audio write failures,
runtime faults or unexpected resets. The 512-byte stack stop threshold
remained active. This completes the scoped development comparison. All
outstanding B3C gates remain open, including the earlier isolated audio
observation and physical timing acceptance.

[Bounce control UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2e/hardware-background_only-20261224-173607-130/log.modula.20261224173738.txt)
[Direct PSRAM UART capture](../tulip/esp32s3/build/m1-012b3c2c/display-stage2e/hardware-direct_psram-20261224-174251-077/log.modula.20261224174422.txt)

## Display architecture consolidation

Prefer Stage 2E Direct PSRAM for native `TULIP4_R11`, pending final qualification.
Keep Stage 2D background-only bounce as a separately selected fallback with its
saved BIN and matching ELF. Both use the physical 1,024 × 600 RGB332 viewport,
a 61,440-byte LVGL partial draw band, row-copy flushes, the existing 28 MHz
panel timing, and the 8 KiB native display stack. Direct uses a single
614,400-byte driver-owned PSRAM framebuffer. The display task borrows it,
copies LVGL pixels and publishes changed cache lines in bounded calls before
releasing the draw band. Stage 2D uses an app-owned PSRAM framebuffer and two
12,288-byte internal bounce buffers. Select the mode at startup and retain
the framebuffer until panel teardown is confirmed. Preserve the overlay-enabled
compositor and legacy configuration for their existing callers.

| Development result | Behavior to carry forward |
| --- | --- |
| 8 KiB native stack | The 4 KiB image reached 508 B free at startup. The 8 KiB native image completed the 30-minute development soak with 4,108 B free at minimum. Retain the stack size and canary, and the 512 B validation stop threshold. The original crash mechanism remains a plausible stack exhaustion diagnosis. |
| Stage 1 local invalidation | Local flushed 81.2% fewer pixels per waypoint change and 85.7% fewer per sweep change than Reference, and the operator found it noticeably smoother. Preserve Reference as the full-redraw stress workload and Local for representative UI load. Quantized gating has host coverage and remains an optional validation workload with hardware comparison unperformed. |
| Stage 2A physical viewport | First full redraw fell from 806,400 to 614,400 pixels. At audio readiness, free internal RAM rose by 7,332 B and PSRAM by 211,200 B. Full panel coverage and slider tracking passed the development check. |
| Stage 2B flush-copy trial | The host benchmark measured about 3.6 µs at best across a ten-band full redraw and no gain on the Local partial-copy path. Keep the current row copies. ESP32-S3 timing for the trial was unmeasured. |
| Stage 2C contiguous bounce refill | In the paired idle window, mean refill fell from 166.428 to 161.322 µs, saving 0.866 percentage points of one core in measured callback time. Preserve the contiguous copy and its chunk bounds for the background-only fallback. |
| Stage 2D overlay allocation profile | Frees 61,224 B of internal RAM and 614,416 B of PSRAM at audio readiness compared with Stage 2C Background-only. Keep safe disabled-overlay operations and teardown. The missing diagnostic banner was corrected and observed in both Stage 2E boots. |
| Stage 2E direct scanout | Frees another 23,144 B of internal RAM and DMA-capable space at audio readiness, with effectively unchanged PSRAM. These internal capabilities overlap. Scheduler idle rose 1.951 and 2.527 percentage points on cores 0 and 1 in the idle window. Direct eliminates the refill callback, which occupied an estimated 27.322% of one core in the bounce probe. That number measures the removed work. Scheduler accounting can charge interrupt execution to idle, and input and pixel counts differed under load. Both supervised Local runs reported clean display and audio. |

### Working-tree and build configuration review

Reviewed `0.0.0-dev`, `TULIP4_R11` / `esp32s3`, ESP-IDF v5.4.1, branch
`modula/m1-012b3c-native-audio-integration` at
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`, with a dirty worktree.
The B3C-2b and B3C-2c evidence reports are untracked. Preserve them alongside
the saved artifacts and raw captures. The untracked `.vscode/settings.json`
points at a local dependency example and is outside the native R11 change.

| Area | Consolidation decision for later review |
| --- | --- |
| Production behavior | Carry forward the physical viewport, 8 KiB native stack and canary, partial RGB332 flush, immutable profile selection, framebuffer ownership and cache publication, guarded overlays, and the scanout failure latch. Preserve checked AMY/Juno readiness, bounded audio recovery and error reporting. Audit native framebuffer writers when promoting Direct. Initial fill and the LVGL flush publish cache lines. Shared background drawing helpers can write pixels without publication and need an ownership and synchronization decision before any native caller uses them. |
| Build selection before qualification preparation | The Stage 2E ordinary native build used overlay-capable bounce. Both `DIRECT_PSRAM` and `BACKGROUND_ONLY` required the validation flag. Contiguous refill and Direct cache publication were coupled to the timing probes. The qualification preparation below removes those couplings and retains the `APPEND` source-definition fix. |
| Validation only | Keep Reference, Local and Quantized UI workloads, the periodic Juno note and signal sampling, UART run banners and timed reports, AMY render and I2S write wrappers, stack watermark and heap telemetry, LVGL handler/flush/refresh counters, refill timing and snapshots, scanout event counters, writeback timing and per-core runtime reports behind validation flags. Keep any qualification trace or fault injection there as well. Do not carry those calls into the ISR, flush or audio hot paths of the selected production profile. |
| SDK and repository coverage | Keep stack overflow canary and correctness checks independent of telemetry. FreeRTOS runtime statistics are currently enabled in shared Tulip defaults and the legacy console consumes them. Review any later native-only configuration change separately. Keep viewport, GT911, startup, lifecycle and workload tests in the host suite. Keep instrumentation-only files and wrapper flags distinct from shared display behavior in review, and verify final source definitions and symbols with the reproducible Windows build. |

### Remaining qualification evidence

| Gate | Current evidence and closure |
| --- | --- |
| Evidence review | Review the offline B3C-1 changes and the B3C-2a reconciliation and B3C-2b standalone pass, including public SDK DMA/PM allocation faults, acknowledged stop, short-write notification, retained render timeout/restart, and heap integrity and cleanup. Reuse accepted coverage for the same pins and patches. Close gaps introduced by integrated startup and Direct scanout on target. |
| Writeback, flush and interrupt masking | Direct peaked at 2.086 ms for one cache API call and 64.733 ms for one flush. The peaks first appeared at 17:49:20 and 17:46:18, respectively, in the UART capture. The maxima are cumulative, and the earlier report still had a 1.325 ms writeback maximum. The probes include preemption. A flush can include row copies, many writebacks and preemption, so these results cannot assign its time to one writeback. In the pinned SDK, C2M enters a local interrupt-masked critical section before acquiring the spinlock. The 4 KiB cap bounds bytes per call. Measure the mask-to-restore interval including contention, the I2S IRQ service delay and DMA clear cost, with a minimal qualification-only cycle or GPIO probe at the true boundaries. Correlate tail events with flush geometry, task preemption and physical output. |
| Physical LCD and touch | About 33.9 VSYNC events/s and matching DMA EOF counts establish callback cadence. The SDK provides no LCD underrun counter, and VSYNC restart can resynchronize after a disturbance. Capture PCLK, DE and VSYNC with representative RGB data or an optical check using a known pattern, including active redraw, quiet frames and flash activity. Verify line and frame continuity, placement and no significant flicker, corruption or tearing within the agreed envelope. Confirm rapid press, move and release delivery with usable visual response and no FIFO errors. Keep dedicated slider ergonomics deferred. |
| Physical I2S and real-time headroom | Stage 2E Direct observed 1.053/0.681 ms maximum render time on cores 0/1, a 5.584 ms blocking write peak and an 8.315 ms maximum successful-submission gap with zero write failures. A 256-frame block is about 5.805 ms and six DMA blocks provide about 34.83 ms of queued audio when full. Software submission timing cannot determine ring occupancy or waveform continuity. Decode LRCLK on GPIO 2, BCLK on GPIO 8 and 32-bit Philips data on GPIO 5. Verify 44.1 kHz / 2.8224 MHz clocks, ordered active samples without unplanned silence or repeats, and silence within the existing six-block drain criterion after a deliberate fault. Correlate the 750 ms scheduled note and envelope with the wire data to investigate the isolated Reference short note. A non-recurrence remains an observation. Quantify measured scheduling, render, interrupt and submission slack under the agreed load, and retain any unresolved anomaly for explicit disposition. |
| Storage and flash coexistence | The existing runs mount `system` and `vfs` and initialize NVS. Concurrent LittleFS/NVS operations and program/erase were untested. Direct EDMA still reads about 20.8 MB/s from PSRAM at the observed cadence. PSRAM code and rodata placement mitigates normal SPI1 cache-off behavior without qualifying interrupt availability or shared-bus contention. The pinned LCD, GDMA and I2S ISR IRAM-safe settings are off. Capture both outputs during representative reads and authorized scratch writes/erases, including sector erase and the expected long operation, using the existing storage owner. Verify operation results and data integrity. Identify cache-disabled paths or define and substantiate a safe operation window where concurrency cannot be qualified. Preserve the gate if evidence is missing. Keep production AMY file hooks and OTA confirmation inactive. |
| Integrated startup, shutdown and recovery | Healthy cold boot and host lifecycle/failure tests are available. On target verify Direct allocation/bind or initial writeback failure, runtime writeback fault and loss of UI readiness, and confirmed owner-core LCD/GDMA deletion and GT911 release. Verify retained resources on unconfirmed stop and no late callback or framebuffer use after deletion. `native_ui_run` records a failed scanout and stops the panel. The healthy non-validation audio owner waits for audio notifications, so the system-level reporting and disposition of a runtime UI failure require review. Exercise bounded Juno render-lock acquisition and release under contention, acknowledged stop and fault notification/recovery with the display and storage active. Preserve the first fault and the existing stop/retry bounds. |
| Memory, overload and producer ownership | Report internal and DMA-capable free, largest block and minimum, PSRAM, display stack and relevant audio task stacks across boot, load and restart. Require stable capable-heap reserves, confirmed cleanup and no overflow, with the existing 512 B display-stack stop threshold. Record overload behavior and confirm the Juno state is reflected accurately in the evidence. The AMY overload reset/reactivation debt remains tracked for B5. External producer quiescence remains a B4 prerequisite for enabling MIDI/USB ingress. Keep these requirements visible with their existing milestone ownership. |

### Smallest proposed qualification sequence

1. Sign off on reusable B3C-1, B3C-2a and B3C-2b evidence and approve the
   R11 workload and timing envelope before another session. Include steady
   audio, Local interactions, bounded full redraws, and representative
   storage operations. Agree on measured timing/headroom margins and the
   scratch storage scope. Update the build selection and add only the
   qualification probes required to close the missing gates, with separate
   approval. Record the version, Git SHA, dirty state, target, pins, effective
   configuration, BIN/ELF hashes and approved erase range.
2. Use one supervised Direct session for cold boot, idle and sustained
   steady-state load. Collect time-correlated wire and display evidence,
   timing and memory minima. Include flash activity in that same capture.
   Reuse the 30-minute development soak and stage comparisons as historical
   evidence. Size the final window to the approved operating envelope and
   observed timing tails, including at least the documented five minutes of
   concurrent interaction. Run the missing deliberate lifecycle/fault cases
   at the end. Stop on unexpected regressions, guard failures, free display
   stack at or below 512 B, panic, watchdog or reset. Save evidence and stop
   for review if a short note or dropout recurs. An intentional fault case must satisfy its
   predeclared expected transition and recovery or safe retention.
3. Inspect the selected production-equivalent build for absent validation
   stimulus, wrappers and probes. Under separate approval, run a brief
   startup and physical timing check with equivalent workload and audio
   explicitly enabled for the check. Verify the normal audio-OFF build
   independently. If a Direct-specific gate fails, stop and review the
   evidence. A later Stage 2D selection requires approval and the shared
   qualification gates plus bounce-specific continuity and refill timing in
   the failing envelope. No live switch is planned. Close B3C only after
   the gate evidence and selected configuration receive human sign-off.

Use the documented application-only preflight and standard write
verification for any approved qualification image. Retain the existing
recovery backups and obtain separate approval for recovery if needed.
No new hardware evidence was collected in this consolidation review.

## B3C qualification preparation

`MODULA_NATIVE_SCANOUT` selects `BACKGROUND_ONLY` (Stage 2D, normal native
default), `DIRECT_PSRAM` (preferred qualification candidate), or `COMPOSITOR`
(overlay-enabled native bounce). The Windows wrapper accepts `-NativeScanout`.
Selection is independent of audio and diagnostics, and remains fixed for the
life of the panel. `-Native` keeps audio off. The historical Stage 2C–2E
`-ValidationRefill` commands describe saved builds. Their artifacts and logs
remain the comparison evidence. Native R11 display timing, LVGL scheduling,
image geometry and ownership, stack canary, and the legacy build path are
preserved. MIDI, USB host, AMY file hooks and OTA confirmation stay inactive.

Build from the repository root in PowerShell.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\.vscode\Build-Tulip.ps1 `
    -Native -NativeAudio -NativeScanout DIRECT_PSRAM -NativeValidation `
    -ValidationWorkload LOCAL -NativeQualification
powershell -NoProfile -ExecutionPolicy Bypass -File .\.vscode\Build-Tulip.ps1 `
    -Native -NativeAudio -NativeScanout DIRECT_PSRAM
```

Only the qualification profile has the additional UART controls, one-shot
faults and cache-mask, DMA, storage and lock measurements. It uses generated
copies of three pinned SDK translation units in the build directory and retains
the existing build-local I2S corrections. Production always retains the
contiguous bounce copy or the Direct cache writeback and failure latch, as
appropriate. The default and non-validation Direct builds compile out the
synthetic UI and notes, diagnostic wrappers, heap/timing reports, frame
observers and injected faults. The production-equivalent confirmation has
audio explicitly enabled for startup and idle clock checks. Its normal startup
has no physical input source or test note, so use the qualification image for
active Juno waveform and loaded UI confirmation.

### Measurement equipment and evidence

Use the lab R11, its existing CH340 UART link at 115200, a stable power source,
and a common-ground, high-impedance 3.3 V logic analyzer with an I2S decoder.
Use a shared capture timebase for LCD, I2S and UART phase cues. For full RGB332
capture, allow 16 channels and at least 100 MS/s at the enabled channel count
for short 28 MHz LCD captures. Use segmented or triggered high-rate captures
through startup, Local and full redraws, scratch I/O and fault recovery. Keep
continuous lower-bandwidth I2S/phase evidence or account for capture gaps.
Use a high-speed camera for visible tearing and contact-to-visible timing or
a photodiode and scope referenced to a repeatable touch fixture for tighter
latency measurements. Use line-out monitoring or a recorder for audible
symptoms. Audio listening is supplementary to decoded I2S data.

Confirm the fixture against the R11 schematic before connecting. I2S is LRCLK
GPIO 2 at R54, BCLK GPIO 8 at R53, and DOUT GPIO 5 at R51. LCD PCLK is GPIO 42
through FB1 to P3.14, DE is GPIO 40 at P3.42, VSYNC is GPIO 41 at P3.41 and
HSYNC is GPIO 39 at P3.40. In least-significant to most-significant order,
RGB332 is B6, B7, G5, G6, G7, R5, R6, R7 on GPIOs 9, 1, 15, 16, 4, 10,
21, 14. Use the connector or resistor pads with a non-loading fixture.
[R11 schematic](pcbs/tulip4_r11/tulipv4_r11.pdf)

| Evidence | Verification method |
| --- | --- |
| Boot, partition and app identity; mount/readiness; callback counts; errors, memory and stacks | Verify hashes and staged flash boundaries offline and confirm the live board and stable OTA 1 before an approved write. Record both mounts, display/touch and first audio readiness, audio and display status, all capable-heap minima and largest blocks, and per-task stack headroom. Preserve the stop at 512 B or less of display headroom and flag any declining reserve or retained resource. |
| IRQ masking, DMA clear and scheduling | The qualification image records per-core cycles from just after the C2M interrupt mask and before lock acquisition to just before interrupt restore, including spinlock wait. It times the S3 GDMA TX clear at the actual post-callback buffer clear and records inter-callback cycles. Confirm the fixed 240 MHz profile before converting cycles. Probe entry/exit adds a small bias and the reported peak excludes the few instructions outside the cycle reads. IRQ inter-callback jitter measures service cadence. Absolute delay from the hardware EOF edge needs a separately confirmed, non-halting IRQ entry trace or a safe external marker fixture. This image drives no marker pins. Compare clean steady-state measurements separately from deliberate stops and restarts. |
| Physical I2S continuity and post-fault silence | Decode 44.1 kHz LRCLK, 2.8224 MHz BCLK and 32-bit stereo Philips samples. Verify no missing clock frames, adjacent block replay or unexpected silence during active notes, and silence within the six-block drain after a commanded short write. Correlate note-on/note-off logs, I2S samples, IRQ observations and any audible symptom. Keep the isolated earlier short-note observation open for human disposition. |
| Physical LCD continuity and touch | Expect 1,024 active PCLK counts per line and 600 active lines per frame with the configured porches and about 33.9 Hz frame cadence. Decode all RGB bits when checking corruption, or combine representative bits with an optical capture of the screen for that claim. Exercise steady, local and full redraws and monitor for line shifts, flicker and tearing. Measure visible response through the optical fixture where required. Software flush and frame counts cannot qualify physical output. |
| Concurrent storage and flash | Under separate approval for scratch writes, use the controlled LittleFS round trip and confirm nonzero read, program and erase counters plus a verified readback. Correlate the longest observed operations with both output captures. The test uses the normal serialized storage owner. It changes LittleFS allocation and metadata even after deleting the scratch file. It does not exercise NVS writes, OTA metadata writes, all cache-disabled modes, or an arbitrary long flash erase. Retain those operation-specific limits and gates pending an approved scratch fixture or a supported safe operating window. |
| Lifecycle, bounded lock and fault handling | Correlate expected fault logs, audio readiness and recovered or retained resources with DMA and touch quiescence. Use the existing approved standalone B3C-2b target evidence for previously covered driver acquisition and fault paths. Capture both confirmed and retained panel teardown, display startup failure, Juno lock timeout, owner notification and bounded release, and heap state after the integrated cases below. The synthetic failure hook establishes the error path at that call boundary. Host and target evidence are still required for faults inside the SDK itself. |

### Supervised qualification run

1. Approve the evidence reuse, wiring, safe scratch scope, workload and timing
   envelope before flashing. Use the existing [application-only preflight](#read-only-preflight-and-proposed-write)
   with the exact staged hashes and erase range. Save UART, analyzer and visual
   timestamps in the same session directory. Preserve existing recovery backups
   and the installed configuration until the qualification write is approved.
2. Start with a healthy boot and idle. Use a 30-minute Direct capture to cover
   the earlier 17:49 failure horizon. Include at least five minutes of
   simultaneous Local slider activity and recurring notes, plus bounded
   full-background redraws. Exercise rapid press, move and release. Confirm
   panel edges and no unexpected instability. Keep the guard active during
   normal operation. Compare hardware clocks and active output, audio service
   intervals, render and write gaps, worst flushes, mask and clear measurements,
   and worst-case reserves against the agreed load and deadline envelope.
3. Use the UART commands below with an LF terminator on the same capture. The
   owner polls runtime commands in its five-second validation report loop.
   Send one command at a time and wait for its marker. For scratch I/O keep the
   gesture load active through the `!W` marker and result. Start with Local and
   include one bounded full-redraw window. Capture ongoing I2S and LCD through
   flash erase, write and read. Compare command elapsed time with individual
   partition operation counts and peaks.
4. Preserve the healthy capture before entering deliberate fault windows.
   Keep panic, unexpected reset, watchdog and stack stops active. Use a fresh
   UART/logic capture for expected failures and allow only the declared
   diagnostic transition in that window. Perform `!A` and `!L` and require
   recovered signal and a new submission or safe retention as predicted by
   the existing owner bounds. Use `!T` to verify cooperative shutdown and
   cleanup. Use controlled manual boots of the same image for the terminal UI
   cases, with no write between them. If a symptom appears outside its armed
   case, preserve the evidence and stop. Any reflash or recovery needs a
   separate decision.
5. After the instrumented gates pass, use the separate probe-free Direct image
   for the proposed production-equivalent cold-boot, idle scanout and I2S
   clock check. Its audio switch is for this check. Verify the audio-OFF
   default separately. Keep Stage 2D available for a targeted qualification
   only if Direct fails or the human review selects bounce. Review measured
   slack, captured tails, lifecycle outcomes and the compatibility limits
   before closing B3C or enabling further services.

| Command | Expected behavior |
| --- | --- |
| `!F`, `!P` | Enable full background updates during slider motion, then return to local invalidation. The layout and audio cadence stay the same. |
| `!W` | Explicitly run one 64 KiB VFS write/sync/read/verify cycle. The owner refuses an existing `/.modula-b3c-qual.tmp` and removes only its successfully verified new file. A failure may leave the scratch file for review. A zero erase count leaves the erase gate open. |
| `!A` | Inject one short write without submitting that block. The owner receives the fault and waits 200 ms in this deliberate case so the analyzer can observe ring drain before normal recovery. Verify silence within about 34.83 ms of the last successful submission, no replay, first cause and recovery. The deliberate delay is excluded from normal recovery timing. |
| `!L` | Stall the secondary render worker once for 1.6 s. Look for the bounded Juno lock attempt, render timeout notification, retention while the worker is still busy and bounded release/restart when it returns. The intentional wait is outside the ordinary render timing probe. |
| `!T` | Stop the audio owner, then confirm display and touch release before unmounting storage and cleaning up the platform. Verify outputs and resource status in the capture. |
| `!B` | Send only during the announced three-second initial command window on an intentional boot. Inject failure of the first framebuffer writeback after bind. Expect startup failure, no audio-ready marker and cleanup of the created panel and app band after confirmation. |
| `!D`, `!R` | In separate healthy boots arm the next writeback fault, then move the slider. `!D` expects failed UI, confirmed panel deletion, GT911 release and no later scanout callbacks. `!R` also rejects panel deletion before entering the driver to exercise retention while scanout still owns the buffer. Use this terminal case last. |

The development baseline remains installed until human review. The flash
procedure uses only the approved OTA 1 application range at 115200 with
standard write verification. Keep bootloader, table and OTA metadata intact.

### Offline qualification results and staged images

Incremental Windows builds passed on `0.0.0-dev`, `TULIP4_R11` / `esp32s3`,
ESP-IDF v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`), at Git
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350` with a dirty worktree. Builds used
the documented Windows activation and `idf.py` with ccache disabled for the
process. The default confirmation build uses Stage 2D and audio OFF. Symbol
and entry-point inspection confirmed that it has no call to native audio
startup and both non-validation ELFs omit the qualification and validation
hooks. The Direct confirmation ELF has native audio startup and the Direct
framebuffer binding. The qualification ELF links the planned wrappers and
places the traced I2S and FreeRTOS routines in IRAM and counters in internal
RAM. Its running CPU frequency, timing and actual behavior remain hardware
checks.

Focused tests passed for native viewport and allocation in Direct and
background-only modes, each with and without instrumentation, and for the
overlay-enabled compositor. All 14 startup scenarios and 15 UI lifecycle
scenarios passed. The Reference, Local and Quantized host tests reproduced
their saved 23-event counts. Qualification also passed the full-to-local
redraw switch check. Both affected legacy ESP32-S3 display translation units
compiled with their recorded legacy R11 flags. `git diff --check` passed.

The two staged application images are under
`tulip/esp32s3/build/m1-012b3c2c/qualification/`. Esptool 4.14.0 verified
each checksum, validation digest and embedded ELF hash offline. Both builds
generated the same pinned partition table SHA-256
`796ceb41bedd953b00f0ceccefcc43e8971573f12e6b3c95e01f10dfc0c7fb7b`.
Both fit wholly in OTA 1 `[0x3a0000, 0x730000)`.

| Image | Bytes | Proposed erase range | BIN SHA-256 | ELF SHA-256 |
| --- | ---: | --- | --- | --- |
| `direct-qualification` | 1,207,392 | `[0x3a0000, 0x4c7000)` | `34e3a503642f50ae2a949f184eb5cf50bc7ec0c406824645b8a3f18abee0f14c` | `4c6a1a6938e81d5e1da8be04c0da8fdeee0d49e892dd4c81bb93c60928924fd8` |
| `direct-confirmation` | 1,200,192 | `[0x3a0000, 0x4c6000)` | `dbbbb5e11730c5ebcefafc34dd1f31e207115bfef75b669757122f60e2b7f38c` | `46324c7403985ae5ea9a99da42f4bf5396ffcd2b8adaa0f6d3b5d01f4188c280` |

Retain the separately saved Stage 2D fallback. The existing Direct Stage 2E
development image stays installed. Physical acceptance and live preflight
for the new images remain pending human review. No flash, commit or push was
performed during preparation.

### R11 qualification with UART and operator observation

The available setup is the lab R11 with the CH340 UART and human visual
and audible observation. This run uses only the approved Direct qualification
image and its existing probes. Keep the 30-minute stability window, at least
five minutes of concurrent interaction, the scratch round trip under load,
and the declared lifecycle fault windows. Record observer findings separately
from firmware counters and continue to apply the display stack stop at 512 B
or less and the existing fault, panic, watchdog and reset stops.

Without a logic analyzer or oscilloscope, physical LCD scanout and I2S
continuity, decoded active samples, post-fault silence on the wire,
contact-to-visible latency, absolute interrupt service latency and actual
interrupt masking duration remain open. Cycle counts and callback cadence
are software observations. They also do not close the physical continuity
gate under flash load. A clean visual or listening report supports only the
observed workload. The probe-free confirmation image is excluded from this
run. Any development acceptance is conditional on the results below and
keeps the outstanding physical and production activation gates open.

On 2026-12-24, COM7 identified the expected R11, MAC `90:e5:b1:ca:d1:14`,
ESP32-S3 revision 0.2, 16 MiB PSRAM, and 32 MiB octal flash. The unchanged
bootloader/table prefix and two short OTA records matched the reviewed
hashes and selected stable OTA 1. The saved backup and staged BIN/ELF pair
verified. The app-only write at 115200 baud erased `[0x3a0000, 0x4c7000)`,
wrote 1,207,392 bytes and passed esptool verification. One normal boot reached
the platform, storage, display, touch and audio ready marker. The initial
redraw covered 614,400 pixels in ten flushes.

The operator reported no visible or audible issue. The observed interaction
spanned 337.245 s over 52 report intervals with slider changes, totaling
265.962 s in those intervals. Holds and pauses are included in the span.
A bounded full-background phase applied 543 color changes. Local and full
redraws both ran concurrently with the approved 64 KiB scratch round trip.
Both writes, syncs and file readbacks passed. Each phase observed 17 sector
erases. Whole operation durations were 548.889 ms and 569.046 ms, and the
individual erase API peaks were 24.468 ms and 26.043 ms, respectively.
The console reported success for scratch cleanup in both runs. NVS writes,
OTA metadata writes and other cache-disabled operating modes are outside
these observations.

[Preflight](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-qualification-20261224-181210-832/preflight.txt)
[Verified write](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-qualification-20261224-181210-832/write.txt)
[Guarded UART capture](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-qualification-20261224-181210-832/log.modula.20261224181343.txt)

#### Qualification results and stop

The guard passed the 30-minute stability target at 1,803.674 s. The final
healthy report before injection was at 1,813.858 s with 4,045 delivered
slider changes, 312,468 successful audio submissions, and zero unexpected
UI errors, write failures, scanout errors, panics, watchdogs or resets.

| Healthy-run measurement | Observed result |
| --- | --- |
| Internal RAM / DMA-capable internal RAM minimum | 286,344 / 278,856 B, overlapping capabilities. Largest free block 221,184 B for each at the final healthy report. |
| PSRAM minimum and largest free block | 14,715,068 B minimum and 14,680,064 B largest free block at the final healthy report. |
| Stack minimum | Display 4,096 B, audio render tasks 14,952 / 10,888 B, main owner 11,984 B. |
| Audio timing peaks | Render 1.032 / 0.687 ms on cores 0/1. Blocking write 5.580 ms and successful submission gap 8.547 ms. |
| Software graphics timing | 6,792 flushes and 214,851,243 pixels. Peak handler 670.946 ms first appeared in the Local report window containing the first scratch operation. Peak flush 101.570 ms in Local operation, with a 771 × 79 region in the companion record. |
| Direct scanout telemetry | 268,047 cache writebacks, mean 22.182 µs and peak 95.224 ms of cache API wall time. Both VSYNC and framebuffer event totals were 61,629. |
| Raw cycle probes | C2M probe core 0 peak 84,818 cycles, I2S clear peak 693 cycles and callback interval peak 1,414,188 cycles. These are software probe readings. The cache API wall time can include preemption, and the cycle probe does not establish actual interrupt masking duration. |

The deliberate `!L` render stall produced a 99.365 ms Juno lock timeout.
The owner reported retained state after 1,099.488 ms, then recovered to
running in a 22.011 ms follow-up attempt with first fault `-14` preserved.
`!A` caused exactly one submission failure and the armed DMA-drain hold.
The owner recovered in 22.054 ms after the deliberate hold, and submissions
resumed. The I2S waveform and actual post-fault silence remain open.

`!T` returned `audio=0 ui_released=1` and `platform=259`
(`ESP_ERR_INVALID_STATE`). The qualification harness calls
`modula_platform_cleanup_failed_startup()` after a successful startup.
That function requires `STARTUP_FAILED` and rejects this call before its
event-loop and NVS cleanup. This is a concrete lifecycle-test blocker.
Free PSRAM returned to the boot reading, and internal RAM rose to 344,144 B.
These observations do not establish full platform teardown. The guard was
closed without a reset, and `!B`, `!D` and `!R` were left unexecuted. The
qualification application remains installed and the owner is parked after
the stop. The confirmation image remains unflashed.

Proposed disposition for human review is conditional development acceptance
for healthy startup, the observed integrated workload, scratch VFS coexistence
and the two audio fault recoveries. Keep integrated shutdown, the remaining
display fault cases, the timing tails and all external-measurement gates open.
Before the next lifecycle session, review the qualification shutdown call
against the platform lifecycle contract and explicitly define the supported
cleanup path. Production activation and full B3C acceptance remain pending.

### Shutdown correction and targeted continuation

`!T` had a qualification harness defect. It called the failed-startup cleanup
API after a successful integrated startup. That API correctly returned
`ESP_ERR_INVALID_STATE` before touching ownership. The platform also lacked
an orderly terminal shutdown entry point for this check. The new owner-only
`modula_platform_shutdown()` accepts an initialized or boot-accepted
platform once its dependents are quiescent. It revokes readiness before
cleanup, deletes only a loop the owner created, and deinitializes only NVS
it initialized. A real release error is returned. Ownership of unreleased
resources is retained for retry, and retry skips any release already
confirmed. Successful shutdown is idempotent and requires a reboot to
restart. Failed startup retains its existing guard and latched cause.
`!T` now uses orderly shutdown only after audio and UI release and both
storage unmounts succeed. An unmount or dependent-release failure is logged
and leaves the platform owned. No production shutdown trigger was added.

The saved UART timestamps refine the timing interpretation. Times below
are device uptime seconds from the existing `t_us` and qualification records.
The scratch command and duration bracket the whole VFS operation, including
software work outside flash calls.

| Peak | Correlation in the saved capture |
| --- | --- |
| LVGL handler 670.946 ms | First appeared in the 98.060487–103.705490 s Local reporting window. The first `!W` ran from about 98.153204 to 98.702093 s. Full-background mode started at 108.890560 s. The report window overlaps the first scratch test, but the handler has no per-peak timestamp, so exact overlap and causation are unknown. |
| Flush 101.570 ms | First reported at 394.568490 s. The companion probe measured 101.573 ms for a 771 × 79 flush starting at 389.468074 s. The second scratch operation ended around 124.743143 s, more than 264 s earlier. |
| Cache writeback API 95.224 ms | First visible in the report bounded approximately by 374.194609 and 379.288490 s, roughly 250 s after the last scratch operation and before the final flush peak. The lifetime maximum carries no individual call timestamp. |

The cache writeback probe times the complete API call, including any
preemption. The core-0 C2M probe retained a maximum of 84,818 cycles throughout
these tail events. It measures a different region and cannot establish the
actual interrupt masking duration. The evidence supports flash-workload
correlation at reporting-window resolution for the handler peak only.
The cause of the other tails, absolute IRQ latency, physical I2S and LCD
continuity and post-fault wire silence remain open.

The corrected path runs only on orderly shutdown. The normal startup,
audio recovery, display, storage workloads and telemetry used by the prior
30-minute soak are unchanged. Retain that soak and the two successful audio
fault cases. For the next explicitly approved app-only write, preflight the
new image and OTA 1 using the recorded hashes and range below. Preserve the
earlier installed BIN/ELF and all UART evidence. Use separate guarded boot
captures of the same continuation image, with no repeat write between cases.

1. Boot to readiness with one brief Local interaction and an advancing note
   submission counter. Send `!T`. Require `audio=0 ui_released=1`, no unmount
   error, `platform=0`, the stopped heap report and no unexpected reset or
   guard failure. Record the stopped heap against that boot's baseline.
2. In a planned fresh boot, send `!B` during the initial three-second window.
   Require the initial writeback fault marker and explicit startup failure
   before audio readiness. Record the cleanup outcome and any unconfirmed
   release or errors. Use the existing host failure cases for allocation and
   ownership assertions that UART alone cannot observe.
3. In a planned healthy boot, arm `!D` and have the operator move the slider.
   Confirm one writeback error, failed UI and then quiet scanout event
   counters after confirmed deletion. After GT911 exits, use `!T` to verify
   the owner can finish shutdown and clean up the platform.
4. Run `!R` last in a planned healthy boot and move the slider after arming.
   Expect the injected writeback and panel-delete errors with retained
   resources and scanout still owning its buffer. Keep the guard active and
   record ownership-related status and frame events. Stop for review on any
   unexpected result. Keep MIDI, USB host, OTA confirmation and the separate
   confirmation image outside this continuation.

The previous qualification image remains installed. The continuation does
not require repeating the healthy soak unless a subsequent change invalidates
that evidence.

The incremental Windows continuation build passed for `0.0.0-dev`,
`TULIP4_R11` / `esp32s3`, ESP-IDF v5.4.1, at Git
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350` with a dirty worktree. The original
qualification BIN and ELF hashes still match. All 50 platform and startup
host scenarios passed, including five orderly-shutdown scenarios covering
an initialized platform with later checks pending, an accepted boot,
borrowed event-loop ownership, and separate event-loop and NVS release
failures with retry. The failed-startup case also verifies that the orderly
entry point cannot replace failed-startup cleanup or clear its failure latch.

| `shutdown-continuation` candidate | Verified value |
| --- | --- |
| App size and proposed erase range | 1,207,584 bytes, `[0x3a0000, 0x4c7000)` |
| BIN SHA-256 | `57178f67eec17b7a65edfa3666b9fa9820ea910e8f360efdc2433046cde07490` |
| ELF SHA-256 | `f95522a225a142f925952063ea902101fa42e75806dff426b83192e926bb9fc0` |

Esptool verified the checksum, validation digest and matching ELF. The
partition table hash is unchanged and the erase range fits OTA 1. The
[staged BIN](../tulip/esp32s3/build/m1-012b3c2c/qualification/shutdown-continuation/modula.bin)
and [matching ELF](../tulip/esp32s3/build/m1-012b3c2c/qualification/shutdown-continuation/modula.elf)
were staged for the separately approved flash below.

#### R11 shutdown continuation results

On 2026-12-24 the live preflight matched the R11 on COM7, MAC
`90:e5:b1:ca:d1:14`, the reviewed bootloader/table prefix, and the stable
OTA 1 records. The saved recovery backup and staged BIN/ELF identities
matched. Esptool wrote 1,207,584 application bytes at 115200 baud to
`0x3a0000`, erased `[0x3a0000, 0x4c7000)`, and verified the write. Only
the two documented short metadata reads were used. The first host capture
ended on a host stack-field parser error before sending a qualification
command. Its log is preserved. A corrected host parser captured a fresh
intentional boot of the same installed image for the orderly stop case.

| Case | Observed result |
| --- | --- |
| Orderly cooperative shutdown `!T` | Integrated readiness and nonzero audio were observed. Stop returned `audio=0 ui_released=1` and `platform=0`, with no unmount error. Free PSRAM returned to the 15,529,600 B boot reading. The platform lifecycle tests separately cover readiness revocation, ownership and rejection of restart after shutdown. |
| Initial cache writeback failure `!B` | The boot-window command armed the failure and startup returned `ESP_FAIL` (`-1`) before integrated readiness. No unconfirmed-release or cleanup error was reported. The existing failed-startup contract establishes the cleanup order. This capture has no post-cleanup heap sample or independent driver release trace. |
| Runtime writeback failure `!D` | One writeback error moved UI readiness to `ui=4` (`FAILED`) with `ui_error=-1`. The touch-change count stayed fixed. Both scanout callback counters reached zero in subsequent report windows and stayed there. The operator reported the display stopped immediately. Follow-up `!T` returned `audio=0 ui_released=1` and `platform=0`, and free PSRAM returned to 15,529,600 B. |
| Runtime writeback failure with refused panel deletion `!R` | One writeback error moved the UI to `FAILED` with `ui_error=-1`. Touch changes and further writebacks stopped. VSYNC and framebuffer callback counters still advanced by 172–173 per report. The operator observed the slider frozen on screen. Follow-up `!T` stopped audio and reported `ui_released=0` and `platform retained: dependent release unconfirmed`. Free PSRAM was 14,853,200 B, 676,400 B below the successful stop, consistent with retaining the framebuffer and draw band. |

Each completed case recorded one planned boot. No unexpected resets, panics,
audio write errors or diagnostic stops were observed. The lowest reported
display stack headroom in the runtime fault captures was 4,592 B. The final
image is installed with audio stopped and the owner parked in the deliberate
retained-resource state. No subsequent reset, recovery write or confirmation
flash was performed.

The four outstanding software-observable lifecycle cases passed within the
limits above. Preserve the successful thirty-minute soak, scratch-storage
tests and audio fault recoveries as development evidence. The unexplained
timing peaks remain open, along with physical LCD and I2S continuity,
absolute interrupt latency, actual interrupt masking duration, and the
probe-free confirmation. Full B3C acceptance and production activation
remain pending human review.

[Verified write](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-shutdown-continuation-20261224-184944-427/write.txt)
[Orderly stop UART](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-shutdown-continuation-20261224-184944-427/case-T-retry/uart.txt)
[Startup failure UART](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-shutdown-continuation-20261224-184944-427/case-B/uart.txt)
[Confirmed release UART](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-shutdown-continuation-20261224-184944-427/case-D/uart.txt)
[Retained state UART](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-shutdown-continuation-20261224-184944-427/case-R/uart.txt)

### Final development confirmation preparation

The previously staged `direct-confirmation` ELF predates the orderly
platform shutdown correction. Rebuild only the probe-free Direct R11
configuration from current sources and preserve that previous pair and
all qualification evidence. The confirmation build explicitly enables
audio. The normal Windows wrapper passes audio OFF unless `-NativeAudio`
is supplied. Stage 2D remains the normal native scanout default. The
confirmation configuration uses the same driver-owned PSRAM framebuffer,
RGB332 partial render path and writeback required for Direct scanout.

The incremental Windows build passed at `0.0.0-dev`, `TULIP4_R11` /
`esp32s3`, ESP-IDF v5.4.1 and Git
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350` with a dirty worktree. The native
component archive contains the latest `modula_platform_shutdown()` and
corrected platform source. The final probe-free ELF has no caller of orderly
shutdown, so the linker discards that entry point. The lab shutdown command
remains exclusive to the qualification build. The final ELF calls native
audio startup and the driver framebuffer getter and bind functions. Compile
database and ELF inspection found the intended probe-free source selection.
This refresh changed no legacy or production configuration and rebuilt only
the confirmation image. The existing legacy compile evidence remains applicable.

| `direct-confirmation-current` artifact | Verified value |
| --- | --- |
| App size and proposed erase range | 1,200,208 bytes, `[0x3a0000, 0x4c6000)` |
| BIN SHA-256 | `211a2371cdc02908f557c0429eae836ca045ec454ca17634407d9781b1eb4d22` |
| ELF SHA-256 | `6d4ea7bc00717d8a0dbb8c243bfe7a4144f0bbce97b0cfc52eb0f348e1385813` |

Esptool verified the checksum and validation digest. The embedded ELF hash
matches the staged ELF, and the unchanged R11 partition table places the
entire erase range within OTA 1 `[0x3a0000, 0x730000)`. Live preflight
remains part of the separately approved flash. The continuation image is
still installed in its deliberate retained-resource state.
[Staged BIN](../tulip/esp32s3/build/m1-012b3c2c/qualification/direct-confirmation-current/modula.bin)
[Matching ELF](../tulip/esp32s3/build/m1-012b3c2c/qualification/direct-confirmation-current/modula.elf)

After separate flash approval, use the `direct-confirmation-current`
profile in the app-only preflight below. Capture one normal OTA 1 boot
and about 60 seconds of idle UART. Confirm the combined platform, storage,
display, touch and audio ready marker, a stable illuminated panel with
no visible corruption, and no errors, extra resets, watchdogs or panics.
Record any unexpected sound. The ordinary native startup creates no test
slider or note, so touch readiness is a controller startup check and quiet
audio output is expected. This brief check does not exercise interactive
redraw or active-note playback. The orderly-shutdown and fault evidence
comes from the completed continuation. Do not send lab console commands,
run scratch writes or repeat the soak or fault campaigns in this image.

Physical LCD and I2S continuity, post-fault silence at the output, optical
touch-to-visible response, actual interrupt masking duration and absolute
interrupt service latency remain external-measurement gates. The unexplained
670.946 ms LVGL handler, 101.570 ms flush and 95.224 ms cache API peaks remain
documented with their correlation limits. The isolated short note from
Reference remains open. A successful brief confirmation is development
evidence. Full qualification and production activation still require
separate decisions.

#### Probe-free R11 confirmation result

On 2026-12-24, live preflight on COM7 confirmed the recorded Tulip R11
MAC `90:e5:b1:ca:d1:14`, ESP32-S3 revision 0.2, 16 MiB PSRAM and 32 MiB
octal flash. The bootloader and partition-table prefix and the stable OTA 1
metadata matched the prior reviewed hashes. The staged BIN and ELF and the
existing local recovery backup verified. At 115200 baud esptool wrote the
1,200,208-byte application at `0x3a0000`, erased `[0x3a0000, 0x4c6000)`
and reported successful write verification. The bootloader, partition table
and OTA metadata were outside the write range.

The UART captured one normal boot at 19:01:35 local time. The selected
probe-free Direct PSRAM image reached the combined platform, storage,
display, touch and audio ready marker at 19:01:40. The guarded capture then
recorded 60.015 s of idle operation with no unexpected UART error, panic,
watchdog or second reset. Ready status follows the normal initialization
path, including both storage mounts, the first display handler pass, GT911
startup, the first complete audio submission and Juno activation. The operator
reported a stable panel and quiet audio during idle, as expected for this
image without synthetic notes. The UART and operator checks leave physical
signal continuity unmeasured. The confirmation image remains installed.

Recommend conditional B3C development acceptance for the observed R11
configuration. This combines the probe-free startup/idle check with the
preserved integrated soak, VFS coexistence, audio recovery and lifecycle
results. Keep the physical LCD/I2S and interrupt timing gates, unexplained
timing peaks and isolated short note open. Full hardware qualification and
production audio activation remain separate decisions.

[Preflight](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-confirmation-current-20261224-190004-480/preflight.txt)
[Verified write](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-confirmation-current-20261224-190004-480/write.txt)
[UART capture](../tulip/esp32s3/build/m1-012b3c2c/qualification/hardware-direct-confirmation-current-20261224-190004-480/uart.txt)

## Conditional development acceptance and consolidation review

The operator accepted the tested R11 configuration for conditional development
use. The accepted evidence includes the B3B2 reconciliation, standalone R11
fault validation, integrated soak and scratch-storage coexistence, audio
fault recovery, display ownership and shutdown continuation, and the
probe-free confirmation. The installed `direct-confirmation-current`
image explicitly enables audio. The ordinary native build keeps audio OFF
and uses Stage 2D bounce. MIDI, USB host, AMY file hooks and OTA confirmation
remain inactive in the evaluated configuration.

### Review findings

The review compared the complete tracked branch and working-tree diff against
local `main` (`b353ad1da7d7e9035b2d851a6a161ad97a6ea95c`), and inspected the
untracked B3C sources, tests and documents separately. Branch HEAD is
`007a1dcfa21a5112c4eea53741fa1c54ef1b5350`. No critical defect was found in the
reviewed scope. The targeted correction closes the legacy TX DMA scope
finding. The production runtime UI response remains a major activation blocker.

| Severity | Finding and disposition |
| --- | --- |
| Legacy TX DMA scope corrected | The B3C-1a patch initially enabled `auto_clear_after_cb` in the shared ESP AMY build. It now applies to the native ESP32 I2S translation unit and the standalone native audio validation target. Legacy sees the SDK defaults for both clear flags. The qualified native configuration keeps its existing TX DMA policy. [AMY patch](../tools/amy_lifecycle_b3c1a_a3bd14b.patch#L203), [native source selection](../tulip/esp32s3/native.cmake) |
| Major before production activation | A runtime Direct writeback failure revokes UI readiness and runs panel deletion on the display owner. The probe-free main owner waits on audio fault notifications and has no corresponding UI fault notification or disposition. The qualified `!D` and `!R` paths demonstrated local UI failure and safe release or retention, then used diagnostic `!T` for owner-level disposition. The ordinary audio-OFF Stage 2D configuration has no audio to leave running. The existing UI stop and retention rules remain in force. Owner notification, degraded-operation policy and confirmed release or retention are assigned to [M1-012B5](../ROADMAP.md#m1--native-migration-current) and block production audio activation. The tested, supervised R11 development acceptance remains in scope. [Technical debt](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation) |

The orderly shutdown contract releases audio and UI before unmounting both
volumes and then releasing the platform owner’s NVS and event loop. The
failed-startup guard remains separate. The older failed-startup unwind still
logs storage unmount errors and proceeds to platform cleanup. Native file
producers are inactive in the tested startup scope. Any later activation must
revisit that error path alongside the file-handle ownership contract.

The saved ELF and build records confirm that the audio-OFF native default
retains the contiguous Stage 2D refill, and the Direct confirmation uses a
driver-owned PSRAM buffer with bounded, aligned cache writeback. The native
display task owns LVGL drawing and the panel and releases its borrowed pointer
only after panel deletion succeeds. The probe-free image excludes synthetic
workloads, runtime probes, fault commands, and generated SDK trace sources.
The build-local AMY and ESP-IDF patches preserve the existing dependency pins.
The review found no changes to submodule references, component locks, license
files or notices. The qualification trace generator works from pinned source
copies and preserves their upstream headers.

### DMA scope correction verification

The targeted consolidation correction gates the TX DMA auto-clear assignment
at compile time in both ESP I2S setup paths. The native R11 component and the
standalone native validation component define the flag for `i2s.c`. Legacy
retains the pinned ESP-IDF defaults, with both clear flags false. The focused
legacy host configuration test and native ESP backend suite passed, including
325 consumer-quiescence checks. The incremental Direct R11 native build and
the legacy R11 MicroPython build both linked successfully with ESP-IDF v5.4.1.
Their actual I2S compile commands showed the flag present in native and absent
in legacy. Workstation settings and the pre-existing MicroPython file contents
matched their pre-build hashes. No dependency pin or license changed.

The rebuilt native I2S object was byte-identical to its pre-correction object
after stripping debug information. All linked allocatable sections of the
rebuilt probe-free native ELF matched the previously confirmed ELF at the
same addresses. The qualified native configurations retain the same DMA
policy. The earlier native hardware evidence and conditional development
acceptance remain applicable. This correction restores the legacy SDK policy
for this setting. The legacy verification is host and build evidence. The
installed confirmation image and the previous qualification images and logs
were preserved. No hardware was accessed in the correction.

[Native build log](../tulip/esp32s3/build/m1-012b3c2c/consolidation-correction/native/build.log)
[Legacy build log](../tulip/esp32s3/build/m1-012b3c2c/consolidation-correction/legacy/build.log)
[Native host suite](../tulip/esp32s3/build/m1-012b3c2c/consolidation-correction/native-host.log)
[Legacy host check](../tulip/esp32s3/build/m1-012b3c2c/consolidation-correction/legacy-host.log)

### Consolidation commit sequence

The B3C-1a through B3C-2a commits retain their original history. The final
consolidation commits cover these changes in order.

1. Scope TX DMA auto-clear to native ESP32 audio and preserve both legacy SDK
   defaults. Include the focused native and legacy host regressions.
2. Add terminal orderly platform shutdown with focused lifecycle and ownership
   regressions. Keep failed-startup cleanup separate.
3. Consolidate native display profiles and framebuffer ownership with their
   viewport, allocation, touch, and startup checks. Include the opt-in validation
   sources, workload tests, build switches, qualification caller, and build-local
   SDK trace preparation.
4. Record the standalone and integrated validations and reconcile the roadmap
   and debt register. Raw UART, BIN/ELF, recovery images, and partition captures
   remain in the existing ignored evidence directories. Workstation settings
   remain local.

Full hardware qualification, production audio activation, physical LCD and
I2S continuity and post-fault silence, actual interrupt masking and absolute
interrupt latency, the unexplained timing peaks, and the isolated short-note
observation remain open. The [technical debt register](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)
records the remaining activation prerequisites. The review reused existing
host and hardware evidence and performed no new hardware runs.

## Persistent storage

The candidate mounts the existing `system` and `vfs` partitions as
LittleFS using the pinned engine, 4 KiB erase blocks and the on-disk 2.0 or
2.1 version found on each volume. The mount path has no auto-format and
the validation workload issues no file writes. Prior fixture checks covered
both versions and mount failure without writes or erases.
[Storage evidence](M1_011C_RESULTS.md#executed-validation)

Platform startup initializes NVS. The pinned SDK can perform recovery and
change NVS flash contents during initialization. A mount or NVS error fails
startup. The dated backups cover data at the time of capture. Use the lab
board only and accept that recovery can lose newer persistent data before
approval.
End-user installation and data preservation remain deferred.
[Technical debt](TECHNICAL_DEBT.md#end-user-installation-and-recovery)

## Read-only preflight and proposed write

1. Identify the physical TULIP4_R11 board and CH340 UART port. The recorded
   session used COM7, MAC `90:e5:b1:ca:d1:14`, ESP32-S3 revision 0.2,
   16 MiB PSRAM, and 32 MiB octal flash (manufacturer `c2`, device
   `8039`, 3.3 V). Close any monitor, confirm stable power and ROM
   download access, and verify the existing backup hash locally.
2. Record the live MAC, security, flash ID and the two short reads below.
   Require the known device, security flags zero with secure boot and
   flash encryption disabled, and the expected flash. Require the exact
   hashes for the bootloader/table prefix and the two OTA records. The
   previous review decoded valid records with sequences 1 and 2, so this
   exact metadata selects stable OTA 1. A mismatch stops this procedure
   for review. Leave OTA 0 and OTA metadata alone.
   [Prior device evidence](M1_012B3C2B_RESULTS.md#session-identity-and-evidence)

```powershell
# From the repository root in the documented ESP-IDF PowerShell terminal.
# The environment script changes to tulip/esp32s3.
. .\.vscode\Enter-TulipIdf.ps1
$Port = 'COM7'
$Profile = 'direct-qualification' # Set only after explicit approval of the image and erase range.
$Candidate = if ($Profile -in 'direct-qualification','direct-confirmation','shutdown-continuation','direct-confirmation-current') {
    "build/m1-012b3c2c/qualification/$Profile"
} else {
    "build/m1-012b3c2c/display-stage1/$Profile"
}
$Image = (Resolve-Path "$Candidate/modula.bin").Path
$Elf = (Resolve-Path "$Candidate/modula.elf").Path
$ApprovedHashes = @{
    reference = @('fcae74f6535f0c752d0c235ed6a07cf6c8fa65251b07be68bcf5bd9a5c4d73ee',
                  '97ebf12c892909a9c1505ec64e182583787ec989b4b279aec8a8b3f23b20a27c')
    local     = @('10180fecd6e42da8ce93000917152a6b86feab2361bfb22fff155c6ef52ee386',
                  'fa26fa4bbd47df85f0f0eb1837771c1a635c62813e783389ca4cc340724ed657')
    quantized = @('f83978cef45ec3aee06151d715e1d28e165e73a082d9ddaa7bd4055c4cbded90',
                  'a3e9c8e2730f06273293cb3b1da7e683f895e4f386adb895660abf04fa0a6ce0')
    'direct-qualification' = @('34e3a503642f50ae2a949f184eb5cf50bc7ec0c406824645b8a3f18abee0f14c',
                               '4c6a1a6938e81d5e1da8be04c0da8fdeee0d49e892dd4c81bb93c60928924fd8')
    'direct-confirmation' = @('dbbbb5e11730c5ebcefafc34dd1f31e207115bfef75b669757122f60e2b7f38c',
                              '46324c7403985ae5ea9a99da42f4bf5396ffcd2b8adaa0f6d3b5d01f4188c280')
    'shutdown-continuation' = @('57178f67eec17b7a65edfa3666b9fa9820ea910e8f360efdc2433046cde07490',
                                 'f95522a225a142f925952063ea902101fa42e75806dff426b83192e926bb9fc0')
    'direct-confirmation-current' = @('211a2371cdc02908f557c0429eae836ca045ec454ca17634407d9781b1eb4d22',
                                     '6d4ea7bc00717d8a0dbb8c243bfe7a4144f0bbce97b0cfc52eb0f348e1385813')
}
if (-not $ApprovedHashes.ContainsKey($Profile)) { throw 'Select the explicitly approved profile.' }
$ApprovedEnd = if ($Profile -in 'direct-confirmation','direct-confirmation-current') { 0x4c6000 } else { 0x4c7000 }
$ActualEnd = 0x3a0000 + 4096 * [Math]::Ceiling((Get-Item -LiteralPath $Image).Length / 4096)
if ($ActualEnd -ne $ApprovedEnd -or $ActualEnd -gt 0x730000) { throw 'Unexpected application erase range.' }
$Backup = (Resolve-Path 'build/m1-012b3c1c/device-20261223-141134-463/flash-before-a.bin').Path
New-Item -ItemType Directory -Force -Path 'build/m1-012b3c2c' | Out-Null
$Session = New-Item -ItemType Directory -Path ("build/m1-012b3c2c/device-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$Link = @('--chip','esp32s3','--port',$Port,'--baud','115200',
          '--before','default_reset','--after','no_reset')
function Invoke-R11Esptool {
    & $tulipPython -m esptool @Link @args
    if ($LASTEXITCODE -ne 0) { throw 'esptool failed. Stop for review.' }
}
function Assert-R11Hash($Path, $Expected) {
    if ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -ne $Expected) {
        throw "Unexpected SHA-256 for $Path"
    }
}
Assert-R11Hash $Backup 'e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa'
Assert-R11Hash $Image ($ApprovedHashes[$Profile][0])
Assert-R11Hash $Elf ($ApprovedHashes[$Profile][1])
Invoke-R11Esptool read_mac | Tee-Object "$Session/mac.txt"
Invoke-R11Esptool --no-stub get_security_info | Tee-Object "$Session/security.txt"
Invoke-R11Esptool flash_id | Tee-Object "$Session/flash-id.txt"
# Review identity and security output before reading.
Invoke-R11Esptool read_flash --flash_size 32MB 0x0 0x9000 "$Session/boot-and-table.bin"
Invoke-R11Esptool read_flash --flash_size 32MB 0xd000 0x2000 "$Session/otadata.bin"
Assert-R11Hash "$Session/boot-and-table.bin" 'd8958057da1563699797621461662a0fe76336ef9ea9dc3f38a2d0a3bd6408ea'
Assert-R11Hash "$Session/otadata.bin" 'b7e293bb607d3bddb99b7f38a7a45afd5823c0c61e3216e67858bbc759535282'
```

The app partition is `[0x3a0000, 0x730000)`, size `0x390000`.
Use the reviewed candidate hash in the build record. After approval,
reconfirm the MAC and image hash immediately before this app-only write.
Keep the existing header parameters and use the same 115200 baud setup.
The default IDF flash arguments target OTA 0 and the full flash target
includes boot files and OTA metadata. The app-only command uses the explicit
OTA 1 address.

```powershell
Invoke-R11Esptool read_mac | Tee-Object "$Session/mac-before-write.txt"
if ((Get-Content -Raw "$Session/mac-before-write.txt") -notmatch '(?im)^MAC:\s*90:e5:b1:ca:d1:14\s*$') {
    throw 'Unexpected R11 MAC. Stop for review.'
}
Assert-R11Hash $Image ($ApprovedHashes[$Profile][0])
Invoke-R11Esptool write_flash --flash_mode keep --flash_freq keep --flash_size 32MB `
    0x3a0000 $Image | Tee-Object "$Session/write.txt"
```

Require esptool's inclusive erase range `0x3a0000` through one byte before
`$ApprovedEnd`, the exact byte count for the selected profile and
`Hash of data verified.` from esptool before booting. The image's final
partial erase sector belongs entirely to OTA 1. Record the verification log.
Repeated full-flash backups and full readbacks are retired for this workflow.
The MD5 performance investigation is closed. Keep the normal write
verification in place.

## Integrated hardware evidence

Start a timestamped capture before boot with the matching ELF. The prior
session showed that opening the UART can itself boot the app. If that
happens, capture that boot. If still in ROM download mode, manually reset once.

```powershell
$Guard = (Resolve-Path 'build/m1-012b3c2c/device-20261224-131024-461/guarded_monitor.py').Path
Push-Location $Session.FullName
try {
    & $tulipPython -B $Guard --target esp32s3 --port $Port --baud 115200 `
        --no-reset --disable-address-decoding --save-log --timestamps --open-port-attempts 1 $Elf
} finally { Pop-Location }
```

Record one cold-boot trace and observe a 30-minute development soak,
including an idle baseline and at least five minutes of repeated slider taps,
rapid press/release and drags while notes recur. Record phase timestamps.
Treat the durations as proposed smoke coverage.

| Area | Evidence to capture |
| --- | --- |
| Platform and storage | R11 banner and `slot=ota_1`, PSRAM/NVS/event-loop startup and both mounts through the integrated ready marker. Record failures and cleanup messages. |
| LVGL and touch | Slider visible and follows touch. Confirm the selected workload's redraw behavior. Record tears, stalls or stuck touches. `touch_changes` rises with value changes. UI ready is `ui=1`, with both error fields zero. |
| AMY and Juno | Integrated ready, audio running (`audio=1`, backend zero), recurring isolated note and `signal=1` showing a nonzero submitted block. Compare audible behavior and software observations with external I2S capture. |
| Heap | Free, largest block and minimum free for internal 8-bit RAM, internal DMA-capable RAM and PSRAM at boot, before audio startup and during load. Report minima and any continuing drop. Capability figures overlap. |
| Timing and coexistence | Capture cumulative per-core render maxima, blocking write maximum, successful-submission gap maximum, submission count and write failures during both phases. A 256-frame block at 44.1 kHz spans about 5.805 ms. Compare render, cadence and measured waveform under touch/redraw. Submission timing includes buffering and recovery gaps and cannot alone establish physical underrun or ISR cost. |
| Stability and errors | Require continued progress, no unexpected fault, reset, panic, watchdog, starvation, touch backlog failure or audible dropout during the observation. Record first audio fault, release/recovery logs and terminal state if one occurs. An unexpected fault fails the smoke even if recovery succeeds. |

For external capture, the R11 profile expects 44.1 kHz LRCLK on GPIO 2,
2.8224 MHz BCLK on GPIO 8 and 32-bit stereo Philips data on GPIO 5. For
the separate fault case, correlate the last submission with drain to
silence within the six-block DMA ring (about 35 ms).

Preserve the standalone B3C-2b fault, readiness, stop and recovery evidence
and the B3C-2a reconciliation for human review. External LRCLK/BCLK/data
and post-fault silence capture, interrupt-time DMA clear cost, scheduler and
notification timing, bounded render-lock and lifecycle evidence, and
representative/stress audio, display and storage deadlines with quantified
headroom and underrun evidence remain open until measured. The development
soak cannot close the deliberate-fault, active storage load, overload or
external-producer ownership requirements. Production activation remains a
separate decision.
[B3C-2b remaining requirements](M1_012B3C2B_RESULTS.md#remaining-requirements)

## On-demand recovery

On a healthy development board the approved candidate may remain installed.
On a failed write or boot, keep the log and use ROM download mode. Retain
both sessions' verified copies under
`build/m1-012b3b2/device-20261221-192242/` and
`build/m1-012b3c1c/device-20261223-141134-463/`. Each session's
`flash-before-a.bin`, `flash-before-b.bin` and `flash-restored.bin`
matches the SHA-256 above. Keep these device-private snapshots intact.

If the short preflight hashes still match and only the app needs recovery,
reconfirm device identity and obtain separate approval for recovery. Extract
the original OTA 1 partition from the verified full backup and restore it
with standard esptool verification.

```powershell
Assert-R11Hash $Backup 'e66ba89afbddeb65382988e450c1e543b78d47bc9d1d84af7208feaf4cdb73aa'
$Slot = Join-Path $Session.FullName 'original-ota1.bin'
$Reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Backup))
try {
    $Reader.BaseStream.Position = 0x3a0000
    [IO.File]::WriteAllBytes($Slot, $Reader.ReadBytes(0x390000))
} finally { $Reader.Dispose() }
Assert-R11Hash $Slot 'e063547b9c70e40c3adf11ff9e63a80a58594079afdb4f0049d6787fff83a80f'
Invoke-R11Esptool write_flash --flash_mode keep --flash_freq keep --flash_size 32MB `
    0x3a0000 $Slot | Tee-Object "$Session/recover-app.txt"
```

After verification, reset once and confirm normal original Tulip boot and
operation. If the layout/metadata changed or app recovery is insufficient,
review the failure before using the separately approved full recovery
command below. This emergency path overwrites the entire flash, including
settings and user data newer than the backup. Confirm the device and backup
again and use the same stable UART connection. Require esptool verification
and normal Tulip boot and operation after reset.

```powershell
Invoke-R11Esptool write_flash --flash_mode keep --flash_freq keep --flash_size keep `
    0x0 $Backup | Tee-Object "$Session/recover-full.txt"
```

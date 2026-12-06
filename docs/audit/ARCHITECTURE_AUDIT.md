# Architecture audit — source baseline

Status: selected critical-path source map completed; effective build and runtime validation pending. Reference 79adb09e9b1b7c63017a00d018a2c2d685b2bfbd; AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471. Scope TULIP4_R11 and native Windows Desktop. Other targets not comprehensively mapped.

## Startup and execution

ESP32: tulip/esp32s3/main.c:380 onward calls board startup (normally NVS), starts USB host, display, GT911 for MAKERFABS, AMY, MicroPython, then tsequencer_init. Fixed delays separate startup steps; local task creation results not checked. ARCH-002: validate readiness and fault recovery, including possible ordering with callback roots. Do not infer a reproduced startup race.

mp_task (main.c:217 onward) allocates 2 MiB PSRAM heap (tasks.h MP_TASK_HEAP_SIZE), initializes GC and MicroPython, LVGL once, runs frozen _boot.py then boot.py and optionally main.py, enters REPL. The soft reset path calls esp_restart after cleanup; it is not an isolated application restart. Heap allocation result is not explicitly checked before gc_init; covered by MEM-006. Allocation failure hook logs diagnostics, not guaranteed recovery.

Windows main.c:356-365 initializes SDL/display, starts AMY, creates MicroPython pthread. main.c:247-275 initializes VM and runs frozen _boot.py and boot.py. Desktop uses SDL, WinHTTP, miniaudio and host threads rather than ESP32 DMA and FreeRTOS. Scripted -c mode exists; verify boot and shutdown behavior before relying on it for automated tests.

## Task map (source declarations, not measured)

| Task | Core | Priority expression | Stack macro | Evidence |
|---|---|---|---|---|
| display_task | 0 | ESP_TASK_PRIO_MIN | 4 KiB | tasks.h, main.c:414-416 |
| tscreen_task | 0 | MIN+1 | 4 KiB | tasks.h, main.c:424-429 |
| usb_task | 1 | MIN+1 | 8 KiB | tasks.h, main.c:405 |
| tulip_mp_task | 1 | MIN+1 | 32 KiB | tasks.h, main.c:440 |
| amy_r_task | 0 | MAX-1 non-Arduino default | 12 KiB | pinned AMY src/amy.h:1733-1754; i2s.c:458-459 |
| amy_fb_task | 1 on dual core | MAX-1 non-Arduino default | 16 KiB | same; i2s.c:463 |

Tulip main.c divides its stack macros by sizeof(StackType_t) when creating tasks. Verify actual ESP-IDF API units and stack high-water marks; macro values are not proof of actual allocation. AMY tasks conditional on multicore/multithread configuration. tasks.h declares sequencer core/priority/stack but current tsequencer.c uses an AMY hook, so no standalone sequencer task is asserted. AMY MIDI and ESP-IDF system tasks/interrupt affinities remain to inventory locally. sdkconfig.tulip requests CONFIG_FREERTOS_HZ=1000 (1 ms tick); confirm generated config. TULIP4_R11 mpconfigboard.cmake layers pinned MP base, 240MHz, Tulip common and N32R8 board defaults.

## Data flow and ownership

```mermaid
flowchart TD
  USB[USB / UART MIDI] --> AMY[AMY parser and event queue]
  AMY --> R[Render lock / execute deltas]
  R --> C0[Worker core 0]
  R --> C1[Fill task core 1]
  C0 --> MIX[Semaphore completion / mix]
  C1 --> MIX
  MIX --> I2S[I2S DMA]
  AMY --> Q[Tulip MIDI ring / SysEx buffer]
  Q --> MP[MicroPython scheduler and callbacks]
  TOUCH[GT911 polling task] --> MP
  VSYNC[LCD VSYNC] --> MP
  MP --> LV[LVGL and Python apps]
  LV --> FB[Shared RGB332 framebuffer]
  FB --> LCD[GDMA bounce composition / LCD]
  MP --> AMY
  AMY --> SEQ[Sequencer and defer hook]
  SEQ --> MP
```

| Resource | Owner / lifetime | Cross-context access / unresolved contract |
|---|---|---|
| AMY render state | AMY global engine | Render mutex, queue mutex, worker completion semaphore; lock ordering and hold time pending |
| MIDI ring / SysEx | Tulip global buffers | Native producers and MP consumer; shared head, lengths, overwrite, scheduler loss |
| Background and LVGL buffers | display_init, firmware lifetime | LVGL flush writes, LCD bounce reads; synchronization and DMA/cache constraints pending |
| Python objects | MP heap in PSRAM | GC roots, native callbacks and LVGL bindings; late callback ownership pending |
| UIScreen resources | individual Python application | Registry, keyboard group, callbacks, sequences; teardown not centralized |
| Deferred callbacks | 32 rooted slots in tsequencer.c/h | MP publishes; AMY hook schedules and clears; publication ordering, lifetime and loss |
| Native buffers | malloc_caps/calloc_caps/free_caps | AMY amy.c:245-254 returns allocator result; polyfills.c:113-135 uses aligned calloc on ESP, malloc on Desktop; MEM-009 |
| Files / updates | VFS, system/OTA partitions, host filesystem | Network/archives and AMY file hooks cross trust boundaries; security report |

tulip/shared/modtulip.c:196-213 publishes deferred callback, argument and deadline; tsequencer.c:20-33 clears a due slot regardless of mp_sched_schedule result. EXC-006: validate queue-full behavior and publication synchronization. No new runtime tests.

## Platform and deployment boundaries

Shared C/Python, frozen modules and generated bindings are reused; filesystem assets/scripts separately packaged by fs_create.py. Windows and ESP32 compile different platform adapters. See TARGET_DEPENDENCIES.md and BUILD_BASELINE.md for retained sections and imports. Bootstrap mutates pinned MicroPython files as documented; independent fresh checkout still needed.

## Architectural direction (proposal only)

Preserve AMY real-time engine, isolate GUI responsiveness from application workload only after measurement, use explicit readiness/error handling and app resource ownership. No task priority or affinity changes without measured audio/touch evidence. No automatic migration to C or replacement of LVGL. Effective task list, interrupt context, stack sizes, scheduler queue depth, locks and timing remain runtime deliverables in CODEX_AUDIT_MISSION.md.

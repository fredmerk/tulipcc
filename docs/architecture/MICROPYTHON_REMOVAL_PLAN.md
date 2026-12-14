# MicroPython Removal Plan

Study date: 2026-12-14. Branch: `modula/m1-009d-native-display`. Baseline: `f63664fa` (M1-009C), identical to `main`.

**This is an architecture and dependency study. No source, build configuration, HAL interface, dependency, submodule revision or `ROADMAP.md` was changed. Nothing was compiled, built or run for this report.** Build and test results quoted below come from the existing M1 results documents on `main`; they were not re-verified.

## 0. How to read this report

| Label | Meaning |
|---|---|
| **MAIN** | Present at `f63664fa`. Evidence is the source tree and the results documents on `main`. |
| **EXECUTED (recorded)** | A build or test the M1 results documents record as run on `main`. Not re-run here. |
| **PENDING** | Exists only on an unmerged branch (`quality/error-handling` `36514384`, `quality/simplification` `2eea2a17`, `perf/p1-001-display-feasibility` `7ad3f082`). Statically reviewed at most; **no build or test has been executed**. |
| **READ** | Established in this study by reading source or build files at `f63664fa`. |
| **UNVALIDATED** | A proposal or expectation that no build, test or hardware run has confirmed. |

Classification used for every dependency: **RETAIN** (required native functionality), **REPLACE** (required functionality that currently depends on MicroPython), **REMOVE** (obsolete or unnecessary).

Complexity: Low (about one to three files, mechanical), Medium (a bounded subsystem, one build target), High (cross-subsystem, hardware validation, or a design decision).

## 1. Executive summary

1. **The native Windows product already runs without a VM, but it is still built as a MicroPython program.** It starts, plays, shows LVGL and stores data with no interpreter (M1-004 to M1-009C, EXECUTED (recorded)). Yet it links about 200 MicroPython objects, its object files still include `py/*` headers through shared display headers, and its build still runs QSTR generation, `mpy-cross` and the MicroPython make rules (M1-009A, READ).
2. **Windows can reach a MicroPython-free product in four small steps** (M1-009D, M1-009E, M1-010A to M1-010C). The remaining work is header hygiene, three Python-facing glue points (screenshot, keyboard and LVGL scheduling), a native-only object list and native-only build rules. None needs new architecture.
3. **ESP32-S3 is the larger problem.** The firmware is still a MicroPython port: `app_main` already starts display, AMY, USB and touch natively (`start_native_services`), but then boots a 2 MB MicroPython heap, runs frozen `_boot.py`, mounts storage from Python, runs LVGL through the VM scheduler on the VM heap, and carries Wi-Fi, sockets and the REPL. Storage, LVGL runtime, the build system and application boot all need native replacements.
4. **One third-party blocker is new and needs a decision before any ESP32 build work.** In the pinned AMY (`a3bd14b6`), `#if defined(TULIP) || defined(AMYBOARD)` code in `amy_midi.c` and `parse.c` includes `py/runtime.h` and calls `mp_sched_schedule`, `mp_usbd_task` and two Tulip function objects. An ESP32 firmware built with `-DTULIP` therefore cannot link without MicroPython. Windows is unaffected (it does not define `TULIP`). Options are in §10 (OD-1). The pin must not change without approval.
5. **Recommended order:** Windows display isolation, then Windows build isolation (Windows migration complete), then ESP32 groundwork (decision, shared module host, storage, LVGL runtime), then an ESP32 native build and boot, then removal of the legacy Python layer and finally the submodule. Twenty tasks are proposed (§6); each stays within one subsystem and one build target, except the ESP32 tasks, which need hardware.
6. **Most pending quality work targets code that is scheduled for deletion.** The Python-binding fixes disappear with `modtulip.c`. The fixes in retained code are few and are listed in §9. The pending branches should be validated and merged **before** the removal tasks delete or move the files they touch.

## 2. Current migration status

### 2.1 Completed and recorded on MAIN

| Step | Result (as documented) | Evidence |
|---|---|---|
| M1-001 to M1-003 | Runtime C compilation, unused apps and ULab removed | [M1-001](../M1_001_RESULTS.md), [M1-002](../M1_002_RESULTS.md), [M1-003](../M1_003_RESULTS.md) |
| M1-004 / 004A | Native services separated from the VM lifecycle; dependency audit | [M1-004](../M1_004_RESULTS.md), [audit](../audit/M1_004A_ARCHITECTURE.md) |
| M1-005 | Native AMY and WinMM MIDI path | [M1-005](../M1_005_RESULTS.md) |
| M1-006 | Native C LVGL UI on Windows, mouse volume control | [M1-006](../M1_006_RESULTS.md) |
| M1-007 | Native data directory and storage self-test; AMY VM observers disabled in native build; ESP32 storage migration **deferred** | [M1-007](../M1_007_RESULTS.md) |
| M1-008A to C | Static module registry, guarded state slot, Juno-6 module lifecycle | [M1-008C](../M1_008C_RESULTS.md), [modules](../MODULA_MODULES.md) |
| M1-009A | Residual dependency analysis of the native Windows binary | [M1-009A](../M1_009A_RESULTS.md) |
| M1-009B | Native AMY connector, Juno and WinMM objects free of MicroPython references; `tsequencer.c` omitted from native | [M1-009B](../M1_009B_RESULTS.md) |
| M1-009C | Native entry and console free of MicroPython symbols; console helper in `win_console.c` | [M1-009C](../M1_009C_RESULTS.md) |

EXECUTED (recorded) for these steps: native Windows Debug and Release builds, native smoke tests (storage, startup failure, close during a held note, console and Ctrl-C), standard Windows Debug build and Python smoke cases, WinMM queue and module harnesses, build-identity test, and an ESP32-S3 `TULIP4_R11` firmware **build** (ESP-IDF 5.4.1). **No ESP32 flash, on-device storage test or hardware runtime acceptance is recorded** in the M0 to M1-009C documents (M0 records physical Windows MIDI tests with a KeyStep; the later M1 documents state that physical MIDI delivery and audio deadlines were not re-verified for their builds).

Last recorded sizes (not re-measured): native Windows Debug 17,212,179 B and Release 16,198,706 B (M1-009C); ESP32-S3 image 3,167,744 B with 567,808 B free in the smallest app partition (M1-009B).

### 2.2 Not started

- **M1-009D** (native Windows display headers and UI glue). `ROADMAP.md` names it as planned; this branch is still at `f63664fa`, so no part of it exists.
- Everything after it in §6.

### 2.3 PENDING, unvalidated (do not treat as part of the baseline)

| Branch | Head | Content | Status |
|---|---|---|---|
| `quality/error-handling` | `36514384` | Q1-001 robustness corrections and audit | Implemented, statically reviewed, **not built** |
| `quality/simplification` | `2eea2a17` | Q1-002 five simplifications and one fix (A-05) | Same |
| `perf/p1-001-display-feasibility` | `7ad3f082` | P1-001 display study, Q1-003 handover (documents only) | Documents |
| `modula/m1-004a-dependency-audit` | `4864c4b1` | Older roadmap plan text only (audit files already on `main`) | Not to be merged as is |

See the [consolidation handover](https://github.com/fredmerk/tulipcc/blob/perf/p1-001-display-feasibility/docs/quality/CONSOLIDATION_HANDOVER.md) (branch `perf/p1-001-display-feasibility`).

## 3. Remaining dependency inventory

Source: READ at `f63664fa`, plus M1-009A. `W` = native Windows, `E` = ESP32-S3. "Replacement today" means a native implementation exists on `main`. Task IDs refer to §6.

| ID | Dependency | Evidence (files, symbols) | Purpose | W | E | Class | Replacement today | Strategy → task |
|---|---|---|---|---|---|---|---|---|
| D-01 | **Header chain.** `display.h` includes `tulip_helpers.h` (`py/runtime.h`, `py/mphal.h`, `py/stream.h`, `py/ringbuf.h`, `extmod/vfs.h`), `polyfills.h` (`py/mphal.h`), `ui.h`, `keyscan.h` (`py/runtime.h`, `py/mphal.h`), `tsequencer.h` (`py/runtime.h`) | `tulip/shared/display.h`, `tulip_helpers.h`, `polyfills.h`, `keyscan.h`, `tsequencer.h`; `native_lvgl.P`, `unix_display.P` list `py/*`, `extmod/vfs.h`, QSTR headers | Declarations only; the native code needs only clocks, LVGL and display state | yes | yes | REPLACE (isolate) | Partly: `polyfills.c` already has C clocks and delay; `vm_callbacks.h` already gates callbacks | Move Python-only declarations next to their users; add plain C includes → M1-009D |
| D-02 | **Windows Python HAL** | `win_mphal.c` (REPL I/O, scheduler locks, clocks, `mp_stderr_print`, `nlr_jump_fail`), `desktop/mphalport.h`, `mpconfigport.h` | Serves the VM REPL and port | link only | – | REMOVE | `win_console.c` (console), `polyfills.c` (clocks) | Drop from native list → M1-010A; delete → M1-013A |
| D-03 | **Python module `_tulip`** | `modtulip.c` (2,015 lines, about 770 MicroPython tokens), `moduledefs.h` entry `tulip_module`, QSTR `_tulip` | Python API: display, sprites, MIDI, CV, files, scheduling | link only (mostly `#ifndef MODULA_NATIVE_LVGL`) | yes | REMOVE | None needed: native UI and module host are in C | Drop from native list → M1-010A; delete → M1-013B |
| D-04 | **LVGL binding and VM runtime** | `lv_binding_micropython_tulip` (`gen/gen_mpy.py`, pycparser, generated `lv_mpy.c`), `lv_conf.h` `LV_STDLIB_MICROPYTHON`, `mp_lv_task_handler`, `mp_schedule_lv` (`modtulip.c`, `ui.c`), `setup_lvgl` | Python access to LVGL; on E also LVGL's allocator and scheduling | native: already C allocator and SDL loop | **yes**: LVGL allocates from the MicroPython heap and runs in the VM scheduler | LVGL core RETAIN; binding REMOVE; ESP32 runtime REPLACE | Windows: `native_lvgl.c`, `display_create_lvgl`. ESP32: none | ESP32 LVGL task, tick, allocator → M1-011F; relocate LVGL → M1-014A |
| D-05 | **Display and input glue to the VM** | `display_screenshot` (`nlr_*`, `mp_raise_*`, `write_file`; `display.c` ~613–700); `keyscan.c` (`mp_sched_schedule`, `mp_interrupt_char`, `MP_STATE_PORT` callbacks); `ui.c` (`mp_schedule_lv`); `tulip_frame_isr`/`tulip_touch_isr` | Python callbacks and screenshot errors | yes (compiled, gated) | yes | REPLACE then REMOVE | `vm_callbacks.h` makes callbacks compile-time false on native | Status-return screenshot and callback hooks → M1-009E; ESP32 follows → M1-011F |
| D-06 | **GC and allocation** | ESP32 `main.c`: `heap_caps_malloc(MP_TASK_HEAP_SIZE)` (2 MB PSRAM), `gc_init`, `mp_init`; LVGL on MP heap; Windows native: C allocator (confirmed by `lv_mem_core_clib.o`) | VM heap | no (heap unused) | yes | REMOVE (E: REPLACE LVGL allocator) | Windows yes | `LV_STDLIB_CLIB` with PSRAM-capable heap on E → M1-011F |
| D-07 | **Exception handling** | `nlr_push`/`mp_raise_*` in `display.c`, `modtulip.c`; `nlr_jump_fail` in `esp32s3/main.c` and `win_mphal.c` | Python error model | gated | yes | REMOVE | C status returns are the Q1 convention | Removed with D-03/D-05 |
| D-08 | **Threading and synchronization** | `MICROPY_BEGIN_ATOMIC_SECTION` and `mp_sched_node_t` in `amy_connector.c` (observer queue); scheduler locks in `win_mphal.c`; ESP32 VM task pinned to core 1; `sched_claim` | Protect the VM-facing MIDI queue and scheduler | native build compiles the observer out | yes | REMOVE | WinMM queue and AMY render lock (M1-008C) | Removed with D-09/D-10 |
| D-09 | **Scheduling and callbacks** | `mp_sched_schedule` in `keyscan.c`, `ui.c`, `tsequencer.c`, `amy_connector.c`, `modtulip.c`; and in **AMY**: `amy_midi.c` (sysex), `parse.c` (PCM load) | Run Python callbacks from ISR and task context | native: `tsequencer.c` omitted, hook gate false | yes | REMOVE (AMY part: decision) | Native routing for Juno and UI (M1-005, M1-008) | See D-11 and OD-1 |
| D-10 | **Audio and MIDI integration** | `amy_connector.c`: Python MIDI observer ring and SysEx snapshot, `amy_message` formatter, overload hook, file, exec, reboot and `file_transfer_done` hooks (`mp_fopen_hook`, `mp_exec_hook`, `mp_reboot_hook`, …) | VM observers and file transfer | observers compiled out; WinMM, Juno, mappings RETAIN | yes | Observers REMOVE; native AMY and MIDI RETAIN; hooks REPLACE | Windows complete (M1-009B). ESP32: AMY startup (`run_amy`), USB host MIDI, touch tasks already native | File hooks → M1-011D; observers removed → M1-013B |
| D-11 | **AMY `TULIP`/`AMYBOARD` coupling (third party)** | `amy/src/amy_midi.c:5-10,287-289,333-354,778-783`, `amy/src/parse.c:8-10,395-397,700-702`; also `api.c:64` (RAM caps), `patches.c:1729` (voice distribution), `amy.h:220` (IRAM hot path) | Tulip build is MicroPython-hosted | no (`TULIP` undefined) | **yes** | Decision (REPLACE) | AMY has the non-`TULIP` code paths | OD-1 → M1-011A |
| D-12 | **Filesystem and storage** | ESP32: frozen `_boot.py` mounts `system`/`vfs` partitions via `esp32.Partition`/`uos.mount`; `tulip_helpers.c` (`read_file`, `write_file`, `tulip_fopen` through VFS objects); AMY file hooks hold MicroPython file objects in a handle table; LittleFS images from `tulip/fs_create.py`. Windows native: `native_storage.c` (data dir only, no AMY file hooks) | User files, samples, system files | Windows RETAIN (small) | yes | **REPLACE** (E) | Windows: yes (limited). ESP32: only NVS and the `drums` partition are native | Mount and file API → M1-011C; AMY file hooks → M1-011D |
| D-13 | **ESP32 startup and boot** | `esp32s3/main.c`: `mp_task`, `gc_init`, `mp_init`, `pyexec_frozen_module("_boot.py")`, `boot.py`, `main.py`, REPL loop, soft-reboot; `boardctrl_startup` (NVS); `_boot.py` OTA `mark_app_valid_cancel_rollback` | VM bring-up | no | yes | REMOVE (VM); `start_native_services`, NVS RETAIN; OTA confirmation REPLACE | `start_native_services()` already starts display, AMY, USB, touch natively | Native app host → M1-012B; OTA call → M1-011E |
| D-14 | **ESP32 MicroPython port code** | `esp32_common.cmake`: 27 path entries from `micropython/ports/esp32` (`machine_*`, `adc.c`, `uart.c`, `modesp.c`, `esp32_nvs.c`, `fatfs_port.c`, …), 12 Tulip port entries (`mphalport.c`, `modsocket.c`, `network_*.c`, `usb.c` for the REPL CDC, …), littlefs/oofatfs libs, TinyUSB **device** sources from `micropython/lib` | Python hardware and network modules, REPL transport | – | yes | REMOVE | USB host, I2C and display are native | Not carried into the native CMake → M1-012A; deleted → M1-013C |
| D-15 | **Build system** | Windows `Makefile` includes MicroPython `mkenv.mk`, `py.mk`, `extmod.mk`, `mkrules.mk`, `PY_O` in `OBJ`; `native.mk`; ESP32 `CMakeLists.txt` (`project(micropython)`, `py.cmake`, `usermod.cmake`, **copies `mpconfigport.h` into the submodule**, runs `gen_mpy.py`), `grab_submodules.sh` (patches `mpy-cross/Makefile`) | Builds the VM and its generated files | yes | yes | REPLACE | Native response-file link, build identity (`tools/build_identity.py`) exist | Windows → M1-010A/B; ESP32 → M1-012A |
| D-16 | **QSTR generation** | `native.mk` + `native_qstr.py`; `windows_micropython.cmake` + `windows_qstr.py`; `qstrdefsport.h`; `MP_QSTR_*` in `modtulip.c`, `amy_connector.c`; `root_pointers.h` | MicroPython name tables | yes | yes | REMOVE | – | M1-010B (W), M1-012A (E) |
| D-17 | **`mpy-cross`** | `.vscode/Simulate-Tulip.ps1` and `Build-Tulip.ps1` build it; `FROZEN_MANIFEST`, `freeze()` in `boards/manifest.py`; `variants/manifest.py` | Compiles frozen Python | yes (wrapper runs it even for native) | yes | REMOVE | – | M1-010B (W), M1-012A (E) |
| D-18 | **Frozen Python and application loading** | `tulip/shared/py` (39 modules, about 389 KB: `_boot.py`, `ui.py` launcher, `juno6.py`, `midi.py`, `sequencer.py`, `synth.py`, `drums.py`, …), `amyboard-py`, `tulip/fs` examples, user `boot.py` | Boot, launcher and apps | no (native skips boot) | yes | REMOVE; launcher and instruments REPLACE | Windows: module registry, Juno, native LVGL UI. ESP32: none | ESP32 host → M1-012B; delete → M1-013B |
| D-19 | **Network and HTTP in Python** | `win_http.c` (WinHTTP adapter; native PE imports `WINHTTP.dll`), `esp32s3/modsocket.c`, `network_wlan.c`, `network_common.c`, `tuliprequests.py`, `world.py`, `ntptime` | Tulip World, downloads, Wi-Fi | link only | yes | REMOVE now; native networking is future M5 work | None (not required by the playable instrument) | M1-010A (W), M1-013C (E); see OD-8 |
| D-20 | **Other-product targets** | `tulip/amyboard`, `amyboardweb`, `amyrepl`, `vcvrack`, `web`, `linux`, `macos`, `server`, `tdeck` and AMYboard/web/VCV code in `amy_connector.c`, `modtulip.c` | Separate products and platforms | – | partly (`tdeck`, AMYboard) | REMOVE (needs owner confirmation) | – | OD-2 → M1-013D |
| D-21 | **Submodules and vendored glue** | `micropython` (pin `82e69df3`, 84 recursive submodule entries in total), `.gitmodules`, `lv_binding_micropython_tulip` (LVGL source plus binding) | Third-party sources | build prerequisite | build prerequisite | REMOVE (MicroPython); LVGL source RETAIN | – | M1-014A, M1-014B (needs approval) |
| D-22 | **Tests** | `tools/test_windows.py`: `WindowsSmoke` (VM: imports, launcher, screenshots, `midi_output`) vs `NativeLvglSmoke`, `NativeStorageSmoke` | Regression | both | – | Native tests RETAIN; VM tests REMOVE with the VM | – | M1-013A |
| D-23 | **Host-side Python tooling** | `tools/build_identity.py`, `amy.headers` (drum bank), `tulip/fs_create.py`, `gen_amy_kwmap.py` | Build and asset generation on the host | yes | yes | RETAIN | – | None. Must not need the MicroPython submodule |

## 4. Dependency relationships

### 4.1 Windows native today (READ, M1-009A/009C)

```
 main.c, win_console.c, win_midi*.c, juno_module.c, module*.c, native_*.c     (already VM-free at symbol level)
        │
        ├─ native_lvgl.c, unix_display.c ──► display.h ──► tulip_helpers.h ──► py/*, extmod/vfs.h        [D-01]
        │                                         ├──► polyfills.h ─────► py/mphal.h                      [D-01]
        │                                         └──► keyscan.h  ─────► py/runtime.h                     [D-01]
        ├─ display.c (screenshot: nlr, mp_raise, write_file) ───────────────────────────────────────────[D-05]
        ├─ keyscan.c / ui.c (mp_sched_*, mp_schedule_lv; gated) ────────────────────────────────────────[D-05]
        └─ modtulip.c, win_mphal.c, win_http.c, editor.c, help.c, tulip_helpers.c ──► linked, unreachable [D-02,03,19]
                      │
                      ▼
        PY_O (126 py/ + 62 extmod/ + 2 libc objects) + generated QSTR / moduledefs / root_pointers + mpy-cross  [D-15..17]
```

Reading: the native runtime is already independent; the remaining coupling is **headers, five Python-facing glue points, and the build**. Removing the glue first, then the objects, then the generators, is the only order in which each step can be proved by a link or object inspection (M1-009A "Risks and blockers").

### 4.2 ESP32-S3 today (READ)

```
 app_main ──► display_init ──► start_native_services():  display task ─► run_amy ─► USB host task ─► touch task     (native, RETAIN)
          └─► mp_task (core 1) ─► gc_init, mp_init ─► setup_lvgl (MP heap) ─► tsequencer_init
                                  └► _boot.py (frozen): mount /sys,/user; OTA confirm; import 39 Python modules
                                  └► boot.py, main.py, REPL        (VM, REMOVE)
 AMY (third party) ── #if TULIP ──► py/runtime.h, mp_sched_schedule, mp_usbd_task, tulip_*_obj                  [D-11]
 LVGL ── lv_mpy.c (generated) + MP allocator + mp_schedule_lv from vsync callback                               [D-04]
 storage ── AMY file hooks ─► MP file objects ─► VfsLfs2 on `system`/`vfs` partitions                            [D-12]
```

### 4.3 Prerequisite graph between removal steps

```
 pending quality merges (OD-10) ─┐
 M1-009D ─► M1-009E ─► M1-010A ─► M1-010B ─► M1-010C            ===> Windows migration complete
      │                                                      
      ├─► M1-011A (AMY decision) ─┐
      ├─► M1-011B (shared module host) ─┐
      ├─► M1-011C ─► M1-011D (storage)  ├─► M1-012A ─► M1-012B ==> ESP32 native boot
      ├─► M1-011E (platform services) ──┤
      └─► M1-011F (LVGL runtime) ───────┘
 M1-012B ─► M1-013A, M1-013B ─► M1-013C ─► M1-013D (OD-2) ─► M1-014A ─► M1-014B ─► M1-014C ==> final removal
```

M1-011A to M1-011F need only the shared C to be header-clean (M1-009D/E); they can be done in parallel with Stage 2 if resources allow.

## 5. Recommended removal sequence

The requested priority order is kept. Four evidence-based adjustments:

1. **Split M1-009D** into a header step and a glue step. The header chain (D-01) and the three Python-facing glue points (D-05) have different risks and different proofs.
2. **Add the AMY decision (M1-011A) before any ESP32 build work.** The `TULIP` coupling (D-11) would otherwise surface only at the first MicroPython-free ESP32 link.
3. **Keep the standard Windows VM variant until ESP32 is native.** `modtulip.c` and the frozen Python are shared with the ESP32 firmware; the VM variant is currently the only automated way to exercise them. Retire it with them (M1-013A), not at the end of Windows work. No maintenance investment is recommended in it meanwhile (§9).
4. **Merge and validate the pending quality branches before the removal tasks that delete or move the files they touch** (OD-10). Otherwise every deletion becomes a conflict and a decision about which fixes still matter.

| Stage | Tasks | Outcome |
|---|---|---|
| 1. Windows display and UI isolation | M1-009D, M1-009E | Native objects have no MicroPython headers or symbols |
| 2. Windows build isolation | M1-010A, M1-010B, M1-010C | **Windows migration complete**: native product built and linked without MicroPython |
| 3. ESP32 groundwork | M1-011A to M1-011F | Decisions made; storage, LVGL runtime and services have native implementations |
| 4. ESP32 native build and boot | M1-012A, M1-012B | ESP32 firmware without MicroPython (needs hardware validation) |
| 5. Legacy removal | M1-013A to M1-013D | VM variant, bindings, port code and other-product targets deleted |
| 6. Final removal | M1-014A to M1-014C | Submodule removed; final acceptance evidence |

## 6. Actionable task breakdown

Shared gate definitions, used below:

- **WG (Windows gate):** fresh-directory native Debug and Release builds with `.vscode/Build-Desktop.ps1 -NativeLvgl`; the existing native tests (`NativeStorageSmoke`, `NativeLvglSmoke`, WinMM queue and module harnesses, build-identity test, console and redirected-output probes); `--build-info` correct (version, SHA, dirty state, target); `git diff --check`. Windows standard Debug build while the VM variant exists.
- **XG (evidence gate):** for the named objects, compiler dependency files (`.P`) list no `py/`, `extmod/`, `shared/runtime/` or `genhdr/qstr` path, and `nm -u` plus `objdump -r` show no `mp_`, `nlr_`, `gc_`, `qstr_` or `MP_` symbol or relocation. Same commands as the M1-009A reproduction section.
- **EG (ESP32 build gate):** `Build-Tulip.ps1` (ESP-IDF 5.4.1, locked components) builds `TULIP4_R11`; image size and free partition space recorded. **Build-only; this is not hardware validation.**
- **HG (hardware gate):** on-device boot, display, touch, USB MIDI, audio, storage mount and OTA confirmation. Flashing needs explicit approval.

Every task must record Git SHA, dirty state, version and target, state which gates actually ran, and mark all others NOT EXECUTED.

### Stage 1 — Windows display and UI isolation

**M1-009D — Display header isolation.** Complexity: **Medium**
- Objective: native display and UI objects compile without MicroPython headers.
- Affected: `tulip/shared/display.h`, `tulip_helpers.h`, `polyfills.h`, `keyscan.h`, `tsequencer.h`, `ui.h`, `amy_connector.h`; users of VM file helpers (`modtulip.c`, `editor.c`, `amy_connector.c`).
- Changes: move Python-only declarations (`tulip_helpers.h` VFS and `mp_obj_t` helpers, `py/ringbuf.h`) to a VM-only header included by the code that uses them; replace the `py/mphal.h` include in `polyfills.h` with the C headers it needs; keep the build-identity header. No behaviour change.
- Prerequisites: none (pending quality merges recommended, OD-10).
- Validation: WG; standard Windows Debug and ESP32 EG must still build.
- Acceptance: XG on `native_lvgl`, `unix_display`, `display`, `keyscan`, `ui`, `polyfills` objects shows no `py/*`, `extmod/*` or QSTR header prerequisites; `main.P` no longer lists them; native smoke tests pass.

**M1-009E — VM-free screenshot, keyboard and LVGL scheduling glue.** Complexity: **Medium**
- Objective: remove the three remaining Python-facing links from native code (D-05).
- Affected: `display.c` (`display_screenshot`), `keyscan.c`, `ui.c`, `modtulip.c` (the Python wrappers), `vm_callbacks.h`.
- Changes: `display_screenshot` returns a status and the Python binding raises; keyboard, UI-switch and quit callbacks go through the existing `vm_callbacks.h` gate or a plain C hook; `mp_schedule_lv` becomes a C hook that is a no-op in native builds.
- Prerequisites: M1-009D.
- Validation: WG; the VM variant's screenshot and launcher cases (`test_screenshots`, `test_musical_launcher`) still pass.
- Acceptance: XG on `display.o`, `keyscan.o`, `ui.o`; native key and mouse paths unchanged in the smoke test.

### Stage 2 — Windows build isolation

**M1-010A — Native-only object list.** Complexity: **Medium**
- Objective: link the native product without `PY_O`, `extmod/` or `shared/runtime` objects.
- Affected: `tulip/windows/Makefile`, `native.mk`, `tulip/shared/tulip.mk` (native source selection only); `modtulip.c`, `win_mphal.c`, `win_http.c`, `editor.c`, `help.c`, `tulip_helpers.c` leave the native list.
- Changes: native source list instead of the full legacy list; fix any residual reference revealed by the link (for example any remaining use of `win_mphal.c` helpers).
- Prerequisites: M1-009D, M1-009E.
- Validation: WG; inspect `link-args.txt`, `nm`, imports (no `WINHTTP.dll` expected).
- Acceptance: link response contains zero `py/`, `extmod/`, `shared/runtime` or `shared/libc` MicroPython objects; PE symbol table has no `mp_init`, `mp_execute_bytecode`, `tulip_module`.

**M1-010B — Native build rules without QSTR, generated headers and `mpy-cross`.** Complexity: **Medium**
- Objective: the native target no longer includes MicroPython make rules.
- Affected: `tulip/windows/native.mk`, `Makefile` (native branch), `native_qstr.py`, `.vscode/Simulate-Tulip.ps1`.
- Changes: a native-only rule set with the existing response-file link, output paths and toolchain; skip `mpy-cross` for native; keep CPython for build identity and the AMY drum-bank header.
- Prerequisites: M1-010A.
- Validation: WG from empty output directories.
- Acceptance: no `genhdr/qstr*`, `moduledefs.h` or `root_pointers.h` produced; `mpy-cross` not built or invoked; identity JSON matches `--build-info`.

**M1-010C — Native build without the MicroPython submodule.** Complexity: **Medium**
- Objective: prove the native build does not read the submodule.
- Affected: `.vscode/Simulate-Tulip.ps1` (prerequisite check), `docs/WINDOWS.md`.
- Changes: pin and dirty-state checks cover only the repositories the native build consumes; MicroPython checkout becomes optional for native.
- Prerequisites: M1-010B.
- Validation: WG in an isolated checkout with `micropython/` uninitialized; fresh Debug and Release; compare identity and pin reporting.
- Acceptance: both configurations build and pass the native tests; no path under `micropython/` appears in compiler dependency files or the link response. **Windows migration complete.** The standard VM variant still needs the submodule and remains until M1-013A.

### Stage 3 — ESP32-S3 groundwork

**M1-011A — AMY without MicroPython on ESP32 (decision task).** Complexity: **Medium**
- Objective: choose how the pinned AMY is built for a MicroPython-free ESP32 (OD-1).
- Affected: analysis plus, if approved, `amy_connector.c` configuration; no AMY change.
- Changes: enumerate effects of building without `TULIP` (RAM caps in `api.c:64`, voice distribution in `patches.c:1729`, IRAM hot path in `amy.h:220`, sysex and PCM paths in `amy_midi.c`/`parse.c`) and whether `amy_config` can reproduce the current behaviour at run time.
- Prerequisites: none.
- Validation: written comparison; an EG build of the chosen configuration. Audio behaviour is **not** validated until hardware (HG).
- Acceptance: an approved decision recorded, with any upstream request listed; no pin change.

**M1-011B — Shared module host and Juno.** Complexity: **Low**
- Objective: make the instrument host usable by ESP32.
- Affected: `tulip/windows/juno_module.c` (to a shared location), `tulip/shared/modula/*`.
- Changes: move `juno_module.c` unchanged (it uses only AMY and `amy_connector.h`); keep Windows lifecycle ordering.
- Prerequisites: M1-009D.
- Validation: WG; module foundation harness.
- Acceptance: Windows behaviour and tests unchanged; the file builds in the ESP32 EG build.

**M1-011C — ESP32 native storage mount.** Complexity: **High**
- Objective: mount the existing `system` and `vfs` LittleFS partitions without Python.
- Affected: new native storage code under `tulip/esp32s3`, `native_storage` API, partition handling.
- Changes: read/write file API with bounded handles; **no format on mount error**; keep the on-flash format of `tulip/fs_create.py` images (LittleFS v2, 4 KiB blocks, partition subtype `fat`, as recorded in M1-007).
- Prerequisites: OD-3 (LittleFS source), M1-009D.
- Validation: off-device unit tests of the file API where possible; EG; HG on existing media, missing media and corrupt media.
- Acceptance: existing user data survives mount and reset; mount failure leaves data untouched and reports an error.

**M1-011D — AMY file hooks and sample access.** Complexity: **High**
- Objective: replace the VFS-object file hooks (D-12) with native bounded handles.
- Affected: `amy_connector.c` hooks (`mp_fopen_hook` family), AMY PCM file loading.
- Changes: native handle table; preload or buffer file-backed PCM **outside** the render context (M1-007 requirement); no file I/O in render.
- Prerequisites: M1-011A, M1-011C.
- Validation: EG; HG with file-backed samples under audio load; underrun count recorded.
- Acceptance: samples load as before; zero added blocking in the render callback (diff review plus measurement).

**M1-011E — ESP32 platform services.** Complexity: **Low**
- Objective: native OTA-valid confirmation, event loop and boot readiness separate from Python.
- Affected: `esp32s3/main.c`, `start_native_services`.
- Changes: native call equivalent to `Partition.mark_app_valid_cancel_rollback()`; decide console and log policy (OD-5).
- Prerequisites: none.
- Validation: EG; HG (rollback behaviour).
- Acceptance: a native-only boot path confirms the running slot; behaviour on a non-OTA build is non-fatal.

**M1-011F — ESP32 native LVGL runtime.** Complexity: **High**
- Objective: run LVGL without the VM heap or scheduler.
- Affected: `display.c` (`setup_lvgl`, LVGL timing), `lv_conf.h` (allocator selection), `esp32s3/main.c`, new LVGL task.
- Changes: `LV_STDLIB_CLIB` (or heap-caps) on ESP32; a FreeRTOS task replaces `mp_schedule_lv`; frame-done and touch hooks stop scheduling Python; keep the bounce compositor contract.
- Prerequisites: M1-009E, OD-4, OD-6.
- Validation: EG; HG (rendering, touch, no tearing regression); P1-001 measurements for callback time and audio underruns (not yet taken).
- Acceptance: LVGL memory comes from the native allocator; no `mp_sched_*` reference in the display path; audio underrun count not worse than the baseline measured before the change.

### Stage 4 — ESP32-S3 native build and boot

**M1-012A — ESP32 native CMake configuration.** Complexity: **High**
- Objective: an ESP-IDF project without MicroPython.
- Affected: new native `CMakeLists`/component files beside the existing ones; `esp32_common.cmake` is left as is.
- Changes: no `py.cmake`, `usermod.cmake`, QSTR, `mpy-cross`, frozen manifest, `lv_mpy.c` generation or `cp mpconfigport.h` into the submodule; keep the pinned IDF 5.4.1 and `dependencies.lock`; builds a minimal `app_main`.
- Prerequisites: M1-010C pattern, M1-011A, M1-011B.
- Validation: EG from a clean build directory.
- Acceptance: compile database and link map contain no `micropython/` path and no `mp_`/`gc_`/`qstr` symbol; image size and free space recorded.

**M1-012B — ESP32 native application host.** Complexity: **High**
- Objective: `app_main` starts services, module registry, Juno and the native UI with no VM.
- Affected: `esp32s3/main.c` (new native entry), shared native UI code from `native_lvgl.c` made platform-neutral.
- Changes: remove `mp_task` from the native path; share UI construction with Windows; initialization and shutdown order per M1-008C.
- Prerequisites: M1-011B to M1-011F, M1-012A.
- Validation: EG; **HG required** (boot, display, touch, USB MIDI, audio, storage, OTA, reset recovery). Flashing needs explicit approval.
- Acceptance: HG passes with no interpreter started; **ESP32 migration complete** only after this task is accepted.

### Stage 5 — Legacy removal

**M1-013A — Retire the Windows VM variant.** Complexity: **Medium**. Objective: delete the standard Windows VM path. Affected: `tulip/windows/Makefile` VM branch, `win_mphal.c`, `win_http.c`, `mpconfigport.*`, `variants/`, VM cases in `tools/test_windows.py`, wrappers. Prerequisite: M1-012B. Validation: WG. Acceptance: no VM target remains; native tests unchanged.

**M1-013B — Remove Python bindings and runtime infrastructure from shared C.** Complexity: **High** (large, mechanical). Objective: delete `modtulip.c`, `tsequencer.c`, VM file helpers, observers, `editor.c`, `help.c`, Python callbacks in `keyscan.c`/`ui.c`, `amy_connector.c` observer and hook code, `shared/py`, `amyboard-py`. Prerequisites: M1-012B, M1-013A. Validation: WG, EG, HG smoke. Acceptance: `git grep` for `py/`, `mp_`, `MP_QSTR` and `nlr_` in retained first-party code returns nothing. If too large for one change, split by file group.

**M1-013C — Remove ESP32 MicroPython port code.** Complexity: **Medium**. Objective: delete the old ESP32 MicroPython build and Wi-Fi, socket and REPL code (D-14, D-19). Affected: `esp32_common.cmake`, `CMakeLists.txt`, `mphalport.c`, `modsocket.c`, `network_*.c`, `usb.c`, `mpconfigport.h`, `qstrdefsport.h`, `modules/`, `manifest.py`, board `mpconfigboard.cmake` references. Prerequisite: M1-013B. Validation: EG; HG smoke. Acceptance: one ESP32 build configuration remains.

**M1-013D — Remove other-product targets.** Complexity: **Medium**. Objective: remove AMYboard, web, VCV, Linux, macOS, `amyrepl` and `server` per OD-2. Prerequisite: OD-2, M1-013B. Validation: WG, EG. Acceptance: no retained target references the removed ones; licences and notices preserved.

### Stage 6 — Final removal

**M1-014A — Relocate LVGL and its configuration.** Complexity: **Low to Medium**. Objective: keep the LVGL sources and `lv_conf.h` while dropping the MicroPython binding tree. Affected: `lv_binding_micropython_tulip/` (move, preserving history and licences), include paths. Prerequisite: M1-013C. Validation: WG, EG. Acceptance: LVGL sources are unchanged files in a new location; binding generator, `pycparser` and MicroPython glue are gone. Treated as a third-party provenance change (OD-9).

**M1-014B — Remove the MicroPython submodule.** Complexity: **Medium**. Objective: delete the `micropython` submodule and its nested pins, the `grab_submodules.sh` patching and the pin checks that referenced it. **Requires explicit owner approval** (dependency change). Prerequisites: M1-014A, M1-010C. Validation: fresh clone and submodule init; WG; EG. Acceptance: `.gitmodules` lists only retained submodules; notices and `ORIGIN.md` updated to keep MicroPython attribution as required.

**M1-014C — Final acceptance run and roadmap update.** Complexity: **Medium**. Objective: execute §7 on both targets and record evidence. Prerequisites: all previous. Acceptance: every §7 criterion passes or has a recorded, approved exception.

## 7. Validation and acceptance criteria for complete removal

Each criterion is objective and repeatable. Record Git SHA, dirty state, version and target.

| # | Criterion | Check | Windows complete | ESP32 complete |
|---|---|---|:-:|:-:|
| A1 | Builds without MicroPython headers | `git grep -nE '#\s*include\s*[<"](py|extmod|shared/runtime|genhdr)/'` over retained first-party code returns nothing; compiler dependency files and the ESP-IDF compile database list no `micropython` path | M1-010C | M1-012A |
| A2 | Links without MicroPython objects | Link response and linker map have no `py/`, `extmod/`, `shared/runtime`, MicroPython `lib/` object; `nm` shows no `mp_*`, `nlr_*`, `gc_*`, `qstr_*`, `tulip_module` | M1-010C | M1-012A |
| A3 | No QSTR generation | No `makeqstrdefs.py` run; no `genhdr/qstr*`, `moduledefs.h`, `root_pointers.h`; no `MP_QSTR_` in source | M1-010B | M1-012A |
| A4 | No `mpy-cross` | Build scripts neither build nor call it; no frozen manifest or `freeze()` | M1-010B | M1-012A |
| A5 | No interpreter initialized | No `mp_init`, `pyexec`, `gc_init` symbol or call; start-up log has no REPL banner; process starts no Python | Native tests (already true) plus A2 | HG boot log |
| A6 | Audio, MIDI, display, storage, instrument preserved | Native smoke and harness suite (Windows); HG matrix (ESP32): boot, display, touch, USB MIDI, audio render, storage, OTA confirmation | WG | HG |
| A7 | Real-time constraints preserved | No allocation, blocking call, logging or file I/O added to AMY render or display interrupt callbacks (diff review); underrun count not worse than a baseline recorded before the migration, using the P1-001 method | recorded | recorded on hardware |
| A8 | Reproducible builds | Two clean builds from a fresh checkout produce identical build identity; the toolchain, IDF 5.4.1 and pins are recorded; native Windows checkout works with `micropython/` uninitialized | M1-010C | M1-012A, M1-014B |
| A9 | Submodule and licences | `.gitmodules` has no `micropython`; MicroPython attribution and notices retained in `ORIGIN.md`/`LICENSES` as required | – | M1-014B |

**Windows migration complete** = A1 to A4 and A6 for the native Windows product, A5 by the existing tests, and A8 for Windows. The VM variant may still exist.

**ESP32-S3 migration complete** = A1 to A9 on `TULIP4_R11` including the hardware gate. A build alone (EG) does not satisfy A5, A6 or A7.

## 8. Legacy components scheduled for removal

| Component | Size or scope (READ) | Removal task |
|---|---|---|
| `tulip/shared/modtulip.c` | 2,015 lines; Python API for display, sprites, MIDI, CV, files, scheduler | M1-013B |
| `tulip/shared/tsequencer.c/.h` | Python sequencer and defer slots (omitted from native already) | M1-013B |
| VM file helpers in `tulip_helpers.c/.h` | `tulip_fopen` family, `read_file`/`write_file` through VFS | M1-013B (replaced on ESP32 by M1-011C/D) |
| `editor.c`, `help.c`, REPL stubs | In the native source list today | M1-010A (unlink), M1-013B |
| Python observers and hooks in `amy_connector.c` | MIDI ring, SysEx snapshot, `amy_message`, exec/reboot hooks | M1-013B |
| `tulip/windows/win_mphal.c`, `win_http.c`, `mpconfigport.*`, `variants/`, `native_qstr.py` | VM HAL, WinHTTP adapter, QSTR helper | M1-010A, M1-013A |
| `tulip/shared/py` (39 modules, about 389 KB), `amyboard-py`, `tulip/fs` examples, `fs_create.py` image of Python content | Frozen apps and launcher | M1-013B |
| ESP32 `main.c` VM task, `mphalport.c`, `modsocket.c`, `network_*.c`, `usb.c` (REPL CDC), `mpconfigport.h`, `qstrdefsport.h`, `modules/`, `esp32_common.cmake`, TinyUSB device sources from MicroPython `lib` | MicroPython ESP32 port | M1-013C |
| `lv_binding_micropython_tulip` binding, generator, `pycparser`, `lv_mpy.c` generation | LVGL Python binding | M1-014A |
| `micropython` submodule, nested pins, `grab_submodules.sh` patching | Third party | M1-014B (approval) |
| AMYboard, web, VCV, Linux, macOS, `amyrepl`, `server` targets | Other products (OD-2) | M1-013D |

Not removed: host-side Python tools (D-23), AMY and LVGL sources, the module registry and Juno, native LVGL UI, WinMM, SDL and native storage, ESP32 display, USB host, touch and NVS code.

## 9. Relationship with pending quality changes

All entries below are **PENDING** (implemented on unmerged branches, statically reviewed, **not built or run**). Source: the Q1-001 results and the handover.

### 9.1 Affects retained native code

| Change | Branch | Retained code |
|---|---|---|
| Q1-A01 | `quality/error-handling` | `win_midi.c` MIDI worker wait failure |
| Q1-A02 | same | `main.c` audio control wait and exit code |
| Q1-A05 | same | `juno_module.c` NULL guard |
| Q1-A08/A09 (callback and loaders) | same | `display_bounce_empty` snapshot and bounds; retained while the compositor keeps sprites (OD-6) |
| MEM-006 (`external_map`, CV hooks) and Q1-002 A-01 | `quality/error-handling`, `quality/simplification` | Retained only if hardware CV output remains (OD-2) |
| Q1-002 A-02, A-04 | `quality/simplification` | `display.c` background addressing; Windows `main.c` |
| Reviewed P1-001 hazards | `perf/…` | Bounce callback and LVGL placement (documents only) |

### 9.2 Affects legacy code scheduled for removal

`win_mphal.c` (Q1-A03), `win_http.c` (Q1-A07, Q1-A11, SEC-006), `modtulip.c` (MEM-003, MEM-004, MEM-005, MEM-007, MEM-008, Q1-A08 to A10 binding parts, Q1-A13 to A15, GFX-002, EXC-006; Q1-002 A-03, A-05), `tsequencer.c` (Q1-A12), the Python MIDI queue in `amy_connector.c` (CODE-001, AUD-006 scheduler part).

### 9.3 Findings that disappear with MicroPython

Sequencer callback lifetime and the late `mp_obj_new_int` allocation; the deferred-call and scheduler-full policy findings (CODE-003, AUD-006, GFX-003, EXC-006); `bg_bitmap` argument typing; the Python-binding sweep; SysEx single-buffer observer (MIDI-001) and observer overflow (MIDI-002); Python-layer entries (EXC, LIFE, CODE-004, MIDI-003/004); WinHTTP and `win_mphal.c` items. They disappear **only when** M1-013A to M1-013C land, not when the replacement tasks land.

### 9.4 Findings that remain and must not be discarded

CV mapping byte accesses without fences (if CV hardware stays); `sched_claim` and sprite descriptor concurrency while the compositor and vsync callback remain; `unix_display_init` NULL dereference on non-Windows (disappears with OD-2 if those targets go); ARCH-002 residual (display-task start wait); Q1-A04 (`amy_start` returns `void`); Q1-A06 (CORRUPT state); AUD-001 to AUD-005 (third-party AMY); the blocking I2C write in the ESP32 CV render hook; GFX-004/005/006 (callback worst case, tearing, counters); MIDI CC double dispatch (M2).

### 9.5 Recommendations

1. Validate and merge `quality/error-handling`, then `quality/simplification`, before M1-009D unless the owner prefers to rebase later (OD-10). The handover's integration order still applies.
2. Do not spend more effort on the legacy binding sweep, scheduler-full policy or Python-layer items unless the VM-based ESP32 firmware is released before M1-013B.
3. Fault-injection and concurrency items that concern retained code stay in the validation backlog, as listed in the handover.

## 10. Open architectural decisions

| ID | Decision | Options | Needed by |
|---|---|---|---|
| **OD-1** | AMY on ESP32 without MicroPython | (a) Keep `-DTULIP` and satisfy the MicroPython symbols with stubs: not feasible, they need `py/` types. (b) Build AMY without `TULIP` and reproduce RAM caps, voice distribution and the IRAM hot path through `amy_config` and local code; Windows already uses these paths. (c) Ask upstream for a native profile macro; requires a pin update with approval. | M1-011A |
| **OD-2** | Which targets and boards remain | Windows native and ESP32-S3 `TULIP4_R11` only, or also MATOUCH7, T-Deck, AMYboard, Tulip CC hardware CV, web, VCV, Linux, macOS | M1-013D, retention of CV code |
| **OD-3** | ESP32 LittleFS provenance | LittleFS source currently comes from `micropython/lib/littlefs`, which disappears with the submodule: an ESP-IDF component, or vendored source with licence kept. On-flash format must stay compatible | M1-011C |
| **OD-4** | LVGL task ownership | Core, priority and period of the LVGL task versus audio deadlines (render tasks run at the highest application priority). Needs P1-001 measurements | M1-011F |
| **OD-5** | Diagnostics after the REPL | ESP-IDF logging over UART or USB-Serial-JTAG only, or a minimal native console | M1-011E |
| **OD-6** | Display compositor scope | Keep the bounce compositor with background and text layer for LVGL output only, or retain sprites, scroll tables and mouse sprite (they are VM-driven today) | M1-011F |
| **OD-7** | Standard Windows VM variant window | Keep until M1-013A (recommended) or retire earlier and accept loss of VM-based regression coverage of shared bindings | Stage 2 |
| **OD-8** | Networking, OTA update and World | Remove now (recommended, not required for the instrument) and reintroduce natively with the M5 web interface | M1-013C |
| **OD-9** | LVGL relocation and MicroPython attribution | New location and name for LVGL sources; text of retained notices | M1-014A/B |
| **OD-10** | Order versus pending quality merges | Merge first (recommended) or accept later rebase of removal tasks | Before M1-009D |

## 11. Limits of this study

- No build, test or hardware run was performed. All build and test results quoted are from existing documents on `main` and were not re-verified.
- Link and symbol counts for the Windows binary come from M1-009A (revision `2a21212b`); they were not re-measured after M1-009B and M1-009C.
- The estimated complexity levels are judgements. Effort for M1-011C, M1-011D, M1-011F, M1-012A and M1-012B depends on hardware access and on OD-1, OD-3 and OD-4.
- ESP32 behaviour (core affinity, memory headroom after removing the 2 MB heap, audio impact of an LVGL task) is UNVALIDATED.
- The AMY coupling (D-11) was read at pin `a3bd14b6`; behaviour of a non-`TULIP` ESP32 build was not tried.
- This study reads sources and does not repeat earlier audits; findings are taken from the existing reports.

**MIGRATION PLAN READY — NO IMPLEMENTATION**

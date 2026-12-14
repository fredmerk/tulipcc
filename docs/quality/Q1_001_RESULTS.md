# Q1-001 Results Report

Status: **IMPLEMENTED — PENDING BUILD AND FUNCTIONAL VALIDATION**

Base commit: `f63664fa` (M1-009C) on `quality/error-handling`.
Scope note: static audit plus targeted corrections (revision 3, final focused review). No build, test, or runtime execution was performed. Compilation and functional validation are pending (see [Q1_001_VALIDATION.md](./Q1_001_VALIDATION.md)).

## 1. Scope of reviewed source

Native Windows path (sources from `tulip/windows/Makefile` when `MODULA_NATIVE_LVGL=1`) and the shared Modula layer:

- `tulip/shared/modula/module.c`, `module.h`, `module_registry.c`, `module_registry.h`
- `tulip/windows/juno_module.c`, `native_lvgl.c`, `native_storage.c`, `native_storage.h`
- `tulip/windows/win_midi.c`, `win_midi.h`, `win_midi_bridge.c`
- `tulip/windows/main.c` (startup, native audio thread, MIDI test path, shutdown)
- `tulip/windows/win_http.c`, `win_mphal.c`, `win_console.c`
- `tulip/shared/amy_connector.c` (`run_amy` variants, MIDI hook, `external_map`)
- `tulip/shared/modtulip.c` (native-compiled through `tulip.mk`): MIDI send, `bg_scroll`, `sprite_bitmap`, `bg_png`, `sprite_png`, `amy_set_external_channel`
- `tulip/shared/display.c` (native-compiled): screenshot path, `display_init`, `display_teardown`
- `tulip/shared/desktop/unix_display.c`, `tulip/shared/tulip_helpers.c`, `tulip/shared/lodepng.c` (vendored; read only): contracts for MEM-003 and MEM-006
- `tulip/shared/polyfills.c` (native-compiled): `calloc_caps`, `free_caps`
- `tulip/windows/Makefile`, `tulip/shared/tulip.mk`: native source set (used to decide native relevance)
- `amy/src/` headers and sources (read-only, for API contracts)

Full details and per-file results are in [Q1_001_ERROR_HANDLING_AUDIT.md](./Q1_001_ERROR_HANDLING_AUDIT.md).

## 2. Files reviewed and excluded

Excluded:

- `lv_binding_micropython_tulip/` (759 files): vendored LVGL and binding. Third-party.
- `amy/` submodule: initialized in this revision; read only, not modified. `micropython/`: not reviewed in depth.
- `tools/` (2 files): not reviewed.

Reviewed only in part, deferred to a follow-up audit:

- `tulip/esp32s3/` (ESP32-S3 port) and MicroPython VM code. `i2s.c` (AUD-001..005) is ESP32-only and was not reviewed in this pass.

## 3. Findings by severity

| ID | Severity | Confidence | Title | Decision |
|----|----------|------------|-------|----------|
| Q1-A04 | Medium | Confirmed | `amy_start` is `void`; `run_amy` cannot report AMY start failure | Deferred (needs upstream AMY API change) |
| Q1-A06 | Medium | Not reproduced | Module CORRUPT is terminal; failed activate leaves phase INACTIVE | Not changed (CORRUPT preserved) |
| Q1-A01 | Low | Confirmed | MIDI worker spins after `MsgWaitForMultipleObjectsEx` `WAIT_FAILED` | Corrected (`54102435`, `3b89e8a8`); `running` readers reviewed, join and cleanup cannot be bypassed |
| Q1-A02 | Low | Confirmed | Audio thread treats `WAIT_FAILED` as stop, silently; remaining unchecked waits | Corrected (`ff80b1c1`, `0f3cc1a2`) |
| Q1-A03 | Low | Confirmed | Console stdin spins on failed wait | Corrected (`ece303cf`, `bb5fad91`), EOF policy documented |
| Q1-A05 | Low (NULL path) | Bounds not reproduced | `juno_has_voices` NULL `osc_to_voice`; bounds verified safe (6 <= 32) | Corrected (`c083db4d`) |
| Q1-A07 | Low | Confirmed | WinHTTP error code read after handle cleanup | Corrected (`058891e5`) |

Register entries (existing IDs):

| ID | Severity | Decision |
|----|----------|----------|
| MEM-001 | Critical (candidate) | Already corrected in the tree; `size_t` mismatch re-verified absent |
| MEM-003 | High | Corrected (`7796b6a8`) |
| MEM-004 | High | Corrected (`3f8f0a90`) |
| MEM-005 | High | Corrected (`15e35c70`) |
| MEM-006 | High | Corrected for native call sites (`567d6d89`; `display_init` unwinding pre-existing); residuals deferred |
| MEM-007 | High | Corrected (`17370e3c`, `9ac2af79`) |
| MEM-008 | Medium | Corrected (`9ac2af79`) |
| CODE-001 | High | Partly corrected, deferred (ESP32 atomicity, producer overflow head advance) |
| CODE-003, AUD-006 | Medium | Still present, deferred (scheduler drop policy) |

Critical: 0. High: 0 new findings (Q1-A series); register High items are listed above. Medium: 2 new (Q1-A04, Q1-A06). Low: 5 new (Q1-A01, A02, A03, A05, A07).

Overlaps with existing register entries are listed in the audit report §1.2.

## 4. Findings corrected and deferred

Corrected (source changes, each in its own commit):

- Q1-A01, Q1-A02, Q1-A03: failed Win32 waits no longer spin or silently continue. Each path is terminal or logs and reaches the existing cleanup. All `audio_stop_event` waits are checked. `GetLastError()` is captured immediately after the failing call.
- Q1-A05: NULL guard on `osc_to_voice`.
- Q1-A07: WinHTTP error code captured before handle cleanup.
- MEM-003: missing or unreadable PNG files, allocation failures and decode failures raise and free their buffers instead of using invalid image data.
- MEM-004: out-of-range `bg_scroll` line index raises `ValueError` instead of writing out of bounds.
- MEM-005: out-of-range `sprite_bitmap` read raises `ValueError` instead of reading out of bounds.
- MEM-006: `amy_set_external_channel` checks for a NULL map and an out-of-range oscillator.
- MEM-007: a MIDI list element that raises no longer leaks the native buffer.
- MEM-008: MIDI lengths above `UINT16_MAX` and list values outside 0-255 are rejected before allocation or transmission.

Deferred or not changed:

- Q1-A04: `amy_start` is `void`; needs an upstream AMY change.
- Q1-A06: CORRUPT preserved; reload policy is a lifecycle decision.
- CODE-001 (ESP32 part), CODE-003 and AUD-006: need policy decisions.
- MEM-006 residuals: `AMYBOARD_VCV` `run_amy` (unchecked, post-start allocation, `void` API) and non-Windows `unix_display_init` (ignored `display_init` result). Listed in the audit report §4.

Policy documented: a failed console wait (Q1-A03) is treated as end of input (`CHAR_CTRL_D`). A failed audio-control wait (Q1-A02) shuts down with exit code 1. A failed MIDI-worker wait (Q1-A01) stops the worker.

Regression risk: MEM-004, MEM-005, MEM-006, MEM-007 and MEM-008 add `ValueError`/`RuntimeError` for inputs that previously caused out-of-bounds access, silent wrapping, NULL dereference or leaks. Python code that relied on a MIDI list element wrapping (for example `256` or `-1`) now raises. MEM-003 raises on decode failures and missing files that previously crashed, leaked or drew garbage. Valid inputs follow the same path. Q1-A01 and Q1-A02 change behaviour only when a wait fails. The Q1-A02 exit-code check now also applies to the VM Windows build. MEM-007 and MEM-008 are in the `#ifndef MODULA_NATIVE_LVGL` region of `modtulip.c`, so they apply to the VM Windows and ESP32 builds, not the native LVGL binary.


## 5. Modified files

- `tulip/windows/win_midi.c` (Q1-A01)
- `tulip/windows/main.c` (Q1-A02)
- `tulip/windows/win_mphal.c` (Q1-A03)
- `tulip/windows/juno_module.c` (Q1-A05)
- `tulip/windows/win_http.c` (Q1-A07)
- `tulip/shared/modtulip.c` (MEM-003, MEM-004, MEM-005, MEM-006, MEM-007, MEM-008)
- `docs/quality/Q1_001_ERROR_HANDLING_AUDIT.md`, `docs/quality/Q1_001_RESULTS.md`, `docs/quality/Q1_001_VALIDATION.md`

No third-party, submodule, or licence files were changed. `docs/audit/FINDINGS.md` was not edited; its IDs are referenced, not duplicated.

## 6. Commit identifiers

Commits on `quality/error-handling` (revisions 1 and 2 were pushed; revision 3 is pushed with the documentation commit below):

| Commit | Finding | Summary |
|--------|---------|---------|
| `28e6a4fe` | audit | Q1-001 audit documents (revision 1) |
| `54102435` | Q1-A01 | MIDI worker stops on wait failure |
| `ff80b1c1` | Q1-A02 | Native audio control wait failure reports and shuts down |
| `ece303cf` | Q1-A03 | Console stdin stops spinning on wait failure (EOF policy) |
| `c083db4d` | Q1-A05 | NULL guard on `osc_to_voice` in `juno_has_voices` |
| `3f8f0a90` | MEM-004 | Validate `bg_scroll` line index |
| `15e35c70` | MEM-005 | Bounds-check `sprite_bitmap` read |
| `17370e3c` | MEM-007 | Free MIDI list buffer on element conversion failure |
| `4620d4bb` | docs | Revision 2 audit, results and validation documents |
| `3b89e8a8` | Q1-A01 | Capture `GetLastError()` right after the failed wait |
| `0f3cc1a2` | Q1-A02 | All `audio_stop_event` waits checked through one helper; exit code in VM build |
| `bb5fad91` | Q1-A03 | Capture `GetLastError()` before reacquiring the GIL |
| `058891e5` | Q1-A07 | Capture WinHTTP error before closing handles |
| `9ac2af79` | MEM-008, MEM-007 | Reject MIDI lengths above `UINT16_MAX` and bytes outside 0-255 |
| `7796b6a8` | MEM-003 | PNG file and decode failure handling |
| `567d6d89` | MEM-006 | Bounds and NULL check in `amy_set_external_channel` |
| see `git log` (docs commit) | docs | Revision 3 audit, results and validation documents |

The revision 3 documentation commit ID is recorded by `git log` once committed.

## 7. Static verification

Performed (static only; nothing compiled or executed):

- Manual inspection of each modified function and its callers (`win_midi.c` worker and all readers of `running`, `main.c` audio thread and both execution paths, `win_mphal.c` stdin hook, `win_http.c`, `juno_module.c`, `modtulip.c` bindings).
- Checked the AMY contracts in `amy/src/`: `amy_start` return type (`void`), `MAX_VOICES_PER_INSTRUMENT` (32), `AMY_OSCS` (runtime, `max_oscs`), `TULIP_JUNO_VOICES` (6), `osc_to_voice` allocation and free sites, and the `midi_out` length types (`uint16_t` hooks).
- Checked the helper contracts: `file_size`, `read_file`, `malloc_caps`, `free_caps`, and the vendored `lodepng_decode` output and dimension behaviour on error.
- Checked the native source set in `tulip/windows/Makefile` and `tulip/shared/tulip.mk`, and the `MODULA_NATIVE_LVGL` preprocessor regions of `modtulip.c`, to decide which changes apply to which build.
- `git diff --check` on each code commit and on the cumulative range: clean.
- Resource ownership review of the MEM-007 and MEM-003 helpers (buffers freed on every exception path; `nlr_push`/`nlr_pop`).

Not performed:

- Compilation of any target (Windows Debug or Release, native Windows Debug or Release, ESP32-S3). Unused-result and type warnings are therefore unchecked; `UINT16_MAX`, `MP_ENOENT` and `AMY_OSCS` availability in `modtulip.c` was checked by inspection of its includes only.
- Static analysis tools (none run).
- Host-independent tests (none exist for these modules).
- Any runtime or functional test, including fault injection.

## 8. Remaining risks

- Q1-A04 (Medium, confirmed): silent AMY start failure on native startup. Needs an upstream AMY API change.
- Q1-A06 (Medium, not reproduced): a guard violation leaves the module CORRUPT until process restart.
- MEM-006 residuals (High, conditional): `AMYBOARD_VCV` `run_amy` allocation and non-Windows `unix_display_init` ignoring `display_init()`.
- CODE-001 (High, partly corrected): the ESP32 MIDI head race and the producer-side overflow head advance are open.
- CODE-003 and AUD-006 (Medium): dropped scheduler notifications.
- Short reads: `read_png_file` treats a single short read as `OSError(EIO)`. If a VFS legitimately returns fewer bytes than the file size in one call, large PNG files would now fail instead of failing later in the decoder. Verify with a large file on each target.
- Q1-A02 behaviour change: a `WAIT_FAILED` in the audio control loop now shuts down the process with exit code 1. Previously it proceeded silently. Confirm this matches the intended native policy.
- ESP32-S3 port, `i2s.c` (AUD-001..005), and MicroPython VM code: not audited in this pass.
- Python layer (LIFE-001..008, CODE-004): legacy for native; not reviewed here.

## 9. Known validation limitations

- The Windows and ESP32-S3 build environments were not used. No compilation has been performed.
- AMY headers were read from the initialized `amy/` submodule. The `micropython/` submodule was not reviewed.
- No test has been executed. All items in [Q1_001_VALIDATION.md](./Q1_001_VALIDATION.md) are **NOT EXECUTED**.

# M1-012B3C-1a — Audio lifecycle review findings

**Historical result — implemented offline and host validated.** This
milestone addressed the three major findings of the B3B/B3B1 review and
prepared the owner interface subsequently wired into B3C-1b. The
[consolidated R11 results](M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review)
record the later target evidence and conditional development acceptance.
Production native audio remains disabled by default. The later consolidation
scoped TX DMA auto-clear to native ESP32 builds and records the remaining
production gates.

## Identity

| Item | Value |
| --- | --- |
| Modula version | `0.0.0-dev` |
| Branch | `modula/m1-012b3c-native-audio-integration` (local, at the baseline) |
| Baseline Git SHA | `b353ad1da7d7e9035b2d851a6a161ad97a6ea95c` |
| Worktree | Dirty with this milestone and the MicroPython changes written by the documented legacy bootstrap |
| Targets | Windows Debug, ESP host mocks, native and legacy `TULIP4_R11` / `esp32s3` |
| Workspace | `C:\Users\merk\work\modula`, tools per its local `.idf/setup-manifest.txt` |
| ESP-IDF | v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`), verified I2S override |
| Toolchains | Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`), w64devkit 2.4.0 GCC 15.2.0, CPython 3.11.9 |
| AMY / MicroPython | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` / `82e69df33e379bf491bea647e217d6d56c5b8090` |

## Resolved findings

### MAJOR 1 — stale DMA replay after a backend failure

At the pin, a parked fill task left the TX channel enabled with
`auto_clear_after_cb = false`, so the circular DMA ring replayed its last
blocks indefinitely.

Both ESP I2S setups now set `chan_cfg.auto_clear_after_cb = true`. The pinned
`components/esp_driver_i2s/i2s_common.c` GDMA TX callback (lines 612–656)
clears the finished buffer with `memset` after the optional user callback and
queue-overflow handling, and only then returns it to the writer queue. A
writer can therefore never race the clear. After writes stop, the ring
plays the already submitted blocks, at most about 35 ms at the R11
profile, then silence. Normal writes are unchanged, since a buffer is only
written after its return. The cost is one 2,048-byte `memset` in the TX
interrupt per 5.8 ms block. Target timing remains a B3C-2 measurement.

### MAJOR 2 — module render lock and core lifetime

- **Bounded lock.** `amy_try_grab_render_lock(timeout_ms)` acquires the
  existing recursive render lock or returns false with no state change.
  Juno activation and deactivation use a 100 ms bound, far above one render
  block.
- **Core pin.** Juno pins the AMY core while it is active. On ESP,
  `amy_core_deinit()` refuses a pinned core, and `amy_esp_audio_stop()`
  returns `AMY_CORE_ERR_BUSY` after releasing the backend. A later stop
  frees the core once it is unpinned. A freed core is no longer reachable
  through a status check alone: teardown itself refuses.
- **Failing deactivation.** Descriptor `deactivate` now returns `bool`.
  `MODULA_MODULE_DEACTIVATE_FAILED` keeps the module active, pinned and
  retryable.
- **No core.** Activation pins before taking the lock and fails without a core.

The B3B review assumed the FreeRTOS lock branch on ESP. The native link
showed that ESP-IDF defines `_POSIX_THREADS`, so AMY's render and queue locks
use the pthread branch. `amy.c.obj` references `pthread_mutex_trylock`,
`pthread_mutex_lock` and `usleep`. The ESP-IDF pthread mutex wraps a
FreeRTOS mutex, so priority inheritance is preserved. The bounded acquisition
uses `trylock` with 1 ms `usleep` retries, bounded by count. The pinned
`pthread_mutex_timedlock` was not used: it derives ticks from
`CLOCK_REALTIME`, so a wall-clock step could turn the bound into a
near-infinite wait. The 1 ms retries occur only on the control owner.

The pin is enforced only on ESP. Windows keeps its existing teardown and
`RESET_AMY` behavior: its single control thread already deactivates before
`amy_stop()`, and the Windows core release resets the pin count.

### MAJOR 3 — runtime failure notification and recovery

AMY records the first backend failure atomically, as before. It now invokes
an owner-registered notifier once per start, on the audio task that
recorded it. Owner-detected failures are returned directly and do not
notify. The notifier must not block, allocate or call AMY.
`amy_esp_audio_fault()` returns the first failure since the last start and
keeps it after stop.

[native_audio.c](../tulip/esp32s3/native_audio.c) is the prepared owner
service. Its notifier only calls `xTaskNotify(owner, bits, eSetBits)`.
On each notification, the owner calls `native_audio_recover()`:

- It preserves the first runtime fault for the whole `native_audio_start()`
  session.
- It releases in dependency order: bounded deactivation, then backend stop,
  then deactivation again once the audio tasks are deleted, then unload and
  core release.
- Unconfirmed resources are retained, with silent DMA output.
- After a confirmed release, it restarts within a fixed budget.

| Bound | Value |
| --- | --- |
| Restarts per `native_audio_start()` | 2 |
| Release attempts per failure episode | 3, then terminal without further AMY calls |
| `AMY_ESP_ERR_DRIVER_STATE` (ambiguous driver ownership) | Terminal immediately; resources retained |

## B3C-1b interface

[native_audio.h](../tulip/esp32s3/native_audio.h) declares
`native_audio_start`, `native_audio_recover`, `native_audio_stop`,
`native_audio_get_state` and `native_audio_first_fault`. One serialized owner
calls them, never an ISR or an audio task. The intended B3C-1b owner loop
waits with `xTaskNotifyWait()` for the fault bit. It waits indefinitely
while running, with a timeout only while retained. It calls
`native_audio_recover()` on each wake. The service uses the board's R11 I2S
pins with a compile-time check, background I2S, MIDI none and no file hooks.
The startup bleep is off. The functions are compiled and kept by the linker.
`native_main.c` is unchanged.

## Patch and reproducibility

| Patch | Canonical LF SHA-256 |
| --- | --- |
| [B3A core](../tools/amy_core_init_a3bd14b.patch) | `cdfdf33bcdb5c0b382bf97646f0e3ca7c9ad4bbb00d2a1edcc1b3d2169c0c573` (unchanged) |
| [B3B I2S](../tools/amy_esp_i2s_a3bd14b.patch) | `9113da782af0b4cabb94e8b1dd5d90d2ca9ca670018eb458d3998cf95da0effd` (unchanged) |
| [B3C-1a lifecycle](../tools/amy_lifecycle_b3c1a_a3bd14b.patch) | `c75dddf22294781caaeec37047e125f48800e4b385ab136f1c87a57d54251681` |

The new patch changes `amy.c`, `amy.h`, `api.c` and `i2s.c` (97 insertions,
5 deletions) after the existing two. The existing preparation script and
both build systems apply the chain to build-local copies. Two independent
preparations matched byte-for-byte, and the Windows prepared `amy.c` matched
them. The AMY submodule, pins and license files are unchanged.

On this workstation, Git's global `core.autocrlf=true` makes `git apply`
write CRLF in the prepared tree. Patch identities above are LF-canonical,
as before. Prepared-tree bytes are therefore comparable only on one host
configuration.

## Validation

| Check | Result |
| --- | --- |
| ESP backend host suite (`tools/test_esp32_amy.py`) | Passed, including all B3B cases and 325 consumer-quiescence checks. It also checks the auto-clear channel setting, one audio-task notification with the preserved cause, and pinned-core retention in native and legacy stop. Native owner: cycle, activation failure, two restarts then terminal, stalled render (retained in 1.0–2.5 s, then recovery), release budget (terminal in under 50 ms without AMY calls). Isolated runs cover PM retention and the native terminal `DRIVER_STATE` |
| Real AMY on Windows Debug (`tools/test_amy_core.py`) | Passed: 86 and 56 allocation failures, both mutex failures, six-voice Juno and 30-oscillator rollback. With another thread holding the render lock, real Juno activation and deactivation each failed within the bound. Failed deactivation kept six voices, refused unload and succeeded on retry. Activation without a core failed safely |
| Module lifecycle (`tools/test_modula_module.c`) | All three modes passed, including failed deactivation retry |
| SDK backport host test | Passed. The PM case now deletes the failed channel and retries on a new one; a same-handle retry would acquire a second interrupt channel |
| Windows Debug build and seven smoke tests | Passed with playback index 0 (Jabra EVOLVE LINK MS) and capture `-1`; the host has no capture device |
| Native and legacy `TULIP4_R11` | Both built with the documented wrappers. No warnings in changed sources; the legacy build's two warnings are recorded in the build baseline |
| Configuration identities | Partition table `796ceb41…`, lock `5e8c030e…`, native `sdkconfig.h` `fe41b61a…` and legacy `sdkconfig.h` `83baa5af…` unchanged. I2S override compiled from `build/*/idf_backports` |
| `git diff --check` | Passed for all tracked changes and the new source and documentation files. Checked as a new file, the patch's 16 single-space context lines are reported as trailing whitespace. They are standard unified-diff encoding, also present in the committed B3A, B3B and ESP-IDF patches, and are kept |

| TULIP4_R11 image | Bytes | Free in 3,735,552-byte app partition | Change from B3B1 |
| --- | ---: | ---: | ---: |
| Native `modula.bin` | 1,201,136 | 2,534,416 (67.85%) | +1,376 |
| Legacy `micropython.bin` | 3,171,376 | 564,176 (15.10%) | +240 |

Native SHA-256 `83b7f9c4382921c3d701d7e721ef81803b9002547bad9ff11d72de53188445c5`,
legacy `18b193ab186cd58e25a34dae1f57f5315905dc455f4ec41fd9b41a141120d48a`. Both
project descriptions report `tulip-windows-baseline-52-gb353ad1d-dirty`.

The legacy bootstrap modified MicroPython's `mpy-cross/Makefile` (with a
`.bak`) and copied `ports/esp32/mpconfigport.h`, as in earlier milestones.
These submodule changes are retained. Evidence logs are under the ignored
`tulip/esp32s3/build/m1-012b3c1a/` directory.

## Remaining limits

The B3C-1a host mocks approximated FreeRTOS. Later target runs measured
scheduler behavior, pthread lock timeout, notification and recovery, and
DMA clear probe cycles. Physical post-fault silence, absolute interrupt
timing and real-time qualification remain open. See the [current technical
debt register](TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation).

## Reproduction

From the workspace root, after the local environment in `.idf/setup-manifest.txt`:

```powershell
$L = "$PWD\.idf"
.idf\python311\python.exe tools/test_esp32_amy.py
.idf\python311\python.exe tools/test_idf_i2s_backport.py
$env:Path = "$L\host\w64devkit\bin;$env:Path"
gcc -std=gnu99 -O0 -g -Wall -Wextra -Werror tools/test_modula_module.c tulip/shared/modula/module.c -o .idf/tmp/test_modula_module.exe
.idf\tmp\test_modula_module.exe; .idf\tmp\test_modula_module.exe underflow; .idf\tmp\test_modula_module.exe overflow
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Debug `
    -SdlRoot "$L\sdl\SDL2-2.30.9\x86_64-w64-mingw32" -Python "$L\desktop-venv\Scripts\python.exe"
.idf\python311\python.exe tools/test_amy_core.py
$env:M0_PLAYBACK_DEVICE = '0'; $env:M0_CAPTURE_DEVICE = '-1'
.idf\desktop-venv\Scripts\python.exe tools/test_windows.py
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
git diff --check
```

Choose device indices from `tulip.exe -l` on the validation host. No
hardware access, flashing, dependency update, commit or push was performed.

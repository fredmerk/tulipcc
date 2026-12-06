# Native Windows build baseline, 2026-12-06

Measured on `audit-baseline` at `63ccafa932c96d4302cb8535454c8a83ea17ac3f`. Only audit documents and AGENTS.md differ from the audit plan's Windows integration reference `92ec036ffab27ed3c5bbaf1a13431ac3ee2ccbe8`.

## Inputs

| Repository | Checked-out revision |
| --- | --- |
| AMY | `a3bd14b6c6594ac01ee075e30e07c511bb89c471` |
| MicroPython | `82e69df33e379bf491bea647e217d6d56c5b8090` plus local files below |
| TinyCC | `97a6d8c75f40fd7eaf7646c131e65023fb3f01ec` |

All 85 entries from `git submodule status --recursive` matched their parent gitlinks. Recursive porcelain status including untracked files showed changes only in MicroPython. The parent setting `submodule.micropython.ignore=dirty` masks these changes in ordinary status. Use `git -C micropython diff --cached`, `git -C micropython diff` and `git -C micropython status --short -uall` separately.

| MicroPython path and initial status | Evidence of origin |
| --- | --- |
| `mpy-cross/Makefile`, staged | Both changed hunks match the guarded edits in `tulip/shared/grab_submodules.sh`. It prepends three Apple Clang warning exceptions to CWARN and appends them to CFLAGS after the included rules. |
| `mpy-cross/Makefile.bak`, untracked | Matches the intermediate Makefile after the first substitution (only `-Wno-gnu-folding-constant` added). The second `sed -i.bak` saves that intermediate file. SHA-256 `99dcac2523d57232557d57b3734e237fe2c4be0c5fe163fe1e794e329fe81e8d`. |
| `ports/esp32/mpconfigport.h`, staged | Byte-identical to `tulip/esp32s3/mpconfigport.h` (SHA-256 `cf1e5f2f749e38ef2c512bcf097177f7d67764f4d0e7d5c74ddf16ad8feb5d3f`). Firmware CMakeLists.txt line 22 copies this header. Changes cover MP_NORETURN, I2C pins, SD/I2S/Bluetooth/USB controls and the enabled scheduler with depth 128 (upstream 8). |

There were no unstaged tracked hunks. The scripts explain the file contents. Who staged the two files is unknown. The scheduler setting is verified in source. Its runtime impact remains unmeasured.

| Build input | Observed version or setting |
| --- | --- |
| Host | Windows x64 build 26300, PowerShell 5.1.26100.9818, Core i9-12900H, 20 logical processors |
| Firmware | Workspace ESP-IDF v5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`), Xtensa GCC 14.2.0 (esp-14.2.0_20241119), GNU ld 2.43.1, CMake 3.30.2, Ninja 1.12.1, ccache enabled |
| Firmware Python | Workspace CPython 3.11.9, esptool 4.14.0, esp-idf-size 1.8.0, idf-component-manager 2.5.2 |
| Managed components | esp_lcd_touch 1.2.1, esp_lcd_touch_ft5x06 1.1.1, mdns 1.1.0 (local dependencies.lock) |
| Desktop and host tools | w64devkit 2.4.0 per workspace README, GCC 15.2.0, ld 2.45, Make 4.4.1, Git 2.54.0.windows.1, Git Bash 5.3.9 |
| Desktop inputs | CPython 3.11.9, NumPy 2.4.6, SDL2 MinGW x64 headers and DLL 2.30.9. Existing AMY drums_bin.c and mpy-cross (MPY v6.3) reused. Desktop Makefile defaults to debug, -O0 -g. |

## Reproduction

From the repository root in the prepared Windows workspace, run each command separately.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Run
```

Firmware timing starts after `idf.py clean` in the workspace IDF environment, with configured caches retained. For Desktop, the four generated object directories under `tulip/windows/build-standard/` (amy, micropython, tulip, lv_binding_micropython_tulip) were moved aside before building. Runtime data were preserved. Times include task startup. The builds overlapped on this host, so these single observations are unsuitable for comparing compiler performance. Raw logs and the recursive revision list are retained locally under `.idf/audit-baseline/`.

## Build results

**TULIP4_R11.** The workspace build exited 0 in 358.35 s. IDF generated a 3,348,160-byte application image (SHA-256 `239d47f3d706dfb6119d9fcf59e08b9122edf5bd76e3bb9a402ba6fa0128a3bc`). It occupies 89.63% of either OTA slot, leaving 387,392 bytes. The bootloader is 18,352 bytes and the partition table 3,072 bytes. No hardware was flashed.

GCC emitted three warnings: division by zero in AMY `src/amy_midi.c:352`, unused `cv_channel` in `tulip/shared/amy_connector.c:132`, and the deprecated static-task cleanup setting in ESP-IDF FreeRTOS `portable/xtensa/port.c:657`. Kconfig separately warned about unknown `XTAL_FREQ_AUTO` and `SPIRAM_CACHE_WORKAROUND` in sdkconfig.combined. The first cleanup wrapper stopped on an informational stderr message. Repeating cleanup with native exit-code handling succeeded. Both measured builds completed without build errors.

**Desktop.** The native build exited 0 in 272.55 s. The debug executable was 34,687,795 bytes (SHA-256 `ef36c6f44bde76e329d4f4ccf35df5e2ab660078297aa74ed8661c81ad0a7220`). Six Make warnings concern the Windows overrides for QSTR, linking and frozen content. GCC emitted four warnings: truncated NUL terminators in `micropython/extmod/moductypes.c` lines 282 and 288, and pointer-to-integer size differences in `amy/src/instrument.c` lines 26 and 134. The Run Desktop task launched the rebuilt executable. After six seconds Windows reported a responding `Tulip Desktop` window. Audio and interactive input were untested.

The IDF binary partition decoder verified a 32 MiB layout. Each OTA slot has 3,648 KiB. Data partition capacities are NVS 16 KiB, OTA metadata 8 KiB, PHY init 4 KiB, system 3,072 KiB, VFS 18,624 KiB and drums 3,712 KiB. Live data occupancy was not measured. The generated sdkconfig selects 240 MHz, performance optimization, PSRAM and external mbedTLS allocation. Its SHA-256 is `46749de45bce1e7ad76ca018ea13f6297bda6fd6efb8fb24e235379277c09ed1`.

## Existing tests

| Coverage | How to run with prerequisites already available |
| --- | --- |
| Shared AMYboard host regressions | From root, run each `tulip/shared/test_amyboard_*.py` separately with CPython (encoder, NeoSlider, sketch MIDI callbacks). |
| Shared sequencer | `python tulip/shared/test_amy_sequencer.py` with the Python AMY extension built from the recorded pin. |
| World server | Run each of the four `tulip/server/test_*.py` files separately with the server dependencies. They cover hardware tags, listing deduplication, version tags and reference tools. |
| Generated AMY snapshots | From root, `python tulip/server/sync_amy_docs.py --check` and `python tulip/shared/gen_amy_kwmap.py --check` with the pinned checkout. |
| AMY C and audio regressions | In amy, `make ctest` and `make test` on a supported host. The latter invokes a pip installation. |
| MicroPython and vendored libraries | In micropython/tests, `python run-tests.py` with a matching interpreter. In tulip/shared/ulab use its run-tests with `MICROPY_MICROPYTHON` set to an ulab-enabled interpreter and `-d tests/2d/numpy` for that group. LVGL bindings provide tests/run.sh for their configured Unix port. In vendored pycparser run `python -m unittest discover`. |
| Target-specific smoke tests | VCV Rack supplies board, SysEx and Linux MIDI harnesses under tulip/vcvrack/test. The amyboard-hwci workflow exercises audio and screenshots on its dedicated physical bench and includes flashing. |

The three shared AMYboard host scripts and both generated AMY snapshot checks passed (five separate processes, exit 0). All other suites above were inventoried only. Hardware, audio continuity, timing deadlines, filesystem occupancy on a device and other platforms were outside this build run.

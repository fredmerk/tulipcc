# QA-001B1 · Test selection and evidence

Modula 0.0.0-dev · Windows x86-64, including ESP32 UI host mocks · based on accepted main `f2837a3a7976206d4c2a4595301328355b5e18db` · dirty task tree during validation.

## Reproduction and correction

The project owner accepted QA-001B1 for integration. [Review on issue #7](https://github.com/fredmerk/tulipcc/issues/7#issuecomment-8124252111).

On the ordinary WinMM build from accepted main, `--unknown` and `--baseline` exited zero after running the default suite. The final default marker appeared in both logs. The latter mode requires `WIN_MIDI_BASELINE`. The corrected CLI runs the default suite only for zero arguments. Unknown modes, incorrect arity and unavailable build features return 2 before the default can execute. The physical baseline mode also rejects malformed and out-of-range indices. After the selected tests complete successfully the harness prints their scenario name.

The linked NOJU launcher requires a zero exit, the scenario completion marker and the corresponding functional marker. It also rejects conflicting scenario markers. The existing coverage launcher checks the smoke test count and summary, WinMM default scenario, module case markers and checked AMY completion evidence. It records nonzero exits and evidence failures separately. Per-invocation log initialization prevents empty output from reusing evidence from an earlier invocation. The two intentional playback skips still carry an explicit reason. An absent production simulator now causes smoke setup errors and a nonzero exit instead of skipping both classes and returning success.

The ESP32 UI mock had the same fallthrough. An unknown scenario exited zero and printed the token. It now rejects incorrect argument counts and unsupported modes before startup. The two writeback fault selectors require the Direct PSRAM build. The module harness, ESP ingress/TX selectors and ESP AMY host selector already reject unknown cases with their intended build flags. The Windows shutdown wrapper already checks expected fault exit codes and ordered markers. Its Python assertions require normal interpreter mode. A broader launcher and runner review belongs to QA-001B2.

## Focused validation

- `python tools/test_win_midi_cli.py` passed six tests in 18.32 s including compiling both harness variants. Tested no-argument default, standalone disconnect and synthetic benchmark alongside unknown mode, wrong variant, extra arguments, malformed device indexes and missing, conflicting or duplicate evidence. A nonzero child exit with an otherwise valid marker still failed validation.
- Standalone WinMM default, retained close, late RX, unconfirmed input change and disconnect passed. The synthetic baseline emitted one idle, normal and burst record. It submitted 2,227 of 2,240 offered burst TX messages with 13 producer rejections, zero outstanding and zero driver errors. Burst RX accepted all 2,240. Normal RX/TX and both linked playback runs had zero drops.
- The Windows Debug and Release builds passed. Both linked control suites passed. The 15 display/shutdown cases passed, including expected fault exits 1 and 77.
- A missing simulator produced zero executed smoke tests and exit 1. A direct coverage evidence check rejected wrong and empty output with exit zero, including a seeded stale marker, and accepted matching output. The explicit skip smoke run executed seven cases and reported two playback skips with their reason.
- The ESP32 UI mock passed 13 ordinary scenarios and both Direct PSRAM writeback fault scenarios. Unknown mode, missing mode, an extra argument and the wrong build variant returned 2.
- The full coverage campaign passed in 28.714 s through the documented PowerShell invocation with no skips. The first launch through a Python wrapper failed before testing because PowerShell could not resolve Get-FileHash. The direct retry succeeded. Coverage recorded 2,117/3,219 lines, 1,331/2,704 branches and 191/258 functions. Against QA-001A, main.c lost four observed hits and win_midi.c gained one. Denominators and branch/function totals matched. A single sample cannot explain the variation.
- The existing license inventory check returned 1 for the unlisted `docs/design/noju-ui-v2.png`. Provenance and inventory review remain open.

| Comparable wall time | Earlier | QA-001B1 |
|---|---:|---:|
| Unknown WinMM mode | 5.782 s, exit 0 | 0.101 s, exit 2 |
| Baseline flag on ordinary binary | 5.704 s, exit 0 | 0.025 s, exit 2 |
| Standalone WinMM default | 5.334 s | 5.869 s |
| Synthetic baseline with feature enabled | 9.739 s | 9.751 s |
| Linked Debug controls | 15.111 s | 13.964 s |
| Linked Release controls | 14.332 s | 13.806 s |
| Display/shutdown | 28.402 s | 28.403 s |

Earlier valid timings are from [QA-001A](QA_001A_RESULTS.md). These single observations include child startup and wrapper overhead. Several follow-up checks overlapped other validation work. They do not establish a performance change.

## Reproduction and limits

Use the standard Windows build scripts, `python tools/test_win_midi_cli.py`, `python tools/test_noju_controls.py debug` or `release`, and `tools/Measure-WindowsCoverage.ps1`. Historical WinMM recipes still use the default or documented selectors. Compile the benchmark binary with `-DWIN_MIDI_BASELINE` and the linked harness with `-DWIN_MIDI_RENDER_TEST`. Hardware was unnecessary for the new regression cases. The actual device benchmark, physical two-device MIDI, and ESP32/R11 hardware gates remain open. Coverage expansion and the three validation profiles remain future work.

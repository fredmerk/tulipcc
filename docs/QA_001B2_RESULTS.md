# QA-001B2 · Validation profiles

Modula 0.0.0-dev · Windows x86-64 and offline TULIP4_R11 builds · accepted base `a3d6adfa3c955f6436bf24dc34e605b5e91c3470` · task changes present during validation.

## Profile membership

| Quick | Integration | Full |
|---|---|---|
| Windows Debug build, Miniaudio lifecycle stubs, WinMM CLI and launcher evidence tests, checked AMY | Both Windows builds, Miniaudio stubs, PowerShell result-contract test, WinMM CLI and standalone fault selectors, linked NOJU/MIDI controls in both configurations, 15 display/shutdown cases, Windows coverage campaign, native ESP32 AMY/I2S/ingress/TX host mocks and license inventory | Integration plus synthetic WinMM idle/normal/burst accounting, ESP32 legacy DMA mock, 556-case NOJU gain gate with zero soft, hard and rail samples, R11 default background-only build and audio-enabled Direct PSRAM LOCAL qualification build |

Integration and Full reuse coverage for seven Windows smoke cases, default WinMM, three module cases and checked AMY. Quick runs those offline WinMM and AMY checks without starting native playback. Full retains all benchmark counters in its MIDI log. Build prerequisites and evidence come from the existing scripts and harnesses. The profile commands and playback skip option are documented in [Windows validation profiles](WINDOWS.md#validation-profiles).

## Results

| Profile | Warm wall time | Outcome |
|---|---:|---|
| Quick | 16.68 s | PASS, exit 0 |
| Integration | 134.09 s | FAIL, exit 1. License inventory only |
| Full | 180.94 s | FAIL, exit 1. License inventory only |

Integration executed seven smoke cases without skips. Coverage measured 2,116/3,219 lines, 1,329/2,704 branches and 191/258 functions. Both linked suites and 15 shutdown cases passed. ESP host audio, I2S and MIDI ingress/TX passed, including all 12 ingress and 11 TX scenarios. The Full benchmark offered 2,240 burst messages per direction. RX accepted all 2,240. TX accepted and submitted 2,234, rejected six and reported no driver errors or outstanding records. Normal traffic had zero drops.

Integration ran faster than the QA-001A estimate of roughly three minutes. It reuses one coverage run for the default Windows smoke, WinMM, module and checked AMY cases, and builds only the objects needed by the selected profiles. Its host scope prioritizes audio, I2S and MIDI. QA-001A's broader 346.96 s warm sum included storage, platform and multiple UI probes outside these profile runs.

Full passed the 556-case gain run with zero soft, hard or rail samples and built both offline R11 images (1,167,536 and 1,176,032 bytes). The final R11 runs reused warm objects and took 4.15 and 4.47 s. The earlier Full run with IDF regeneration took 271.97 s overall, including 44.39 and 41.44 s for the R11 builds. This accounts for most of the difference between the warm Full timings. A fresh toolchain or cold build was outside these measurements.

Initial development runs surfaced Python executable resolution and exit-status handling problems. A subsequent Integration run showed that standalone GCC needed the workspace toolchain directory on PATH for its assembler. Each failed run retained its own summary. The final invocations used the corrected entry point with no internal retry.

## Acceptance and targeted rerun

The project owner accepted QA-001B2 subject to two focused corrections. [Review on issue #8](https://github.com/fredmerk/tulipcc/issues/8#issuecomment-8124686179)

- Full now requires exactly one `556 cases` line and exactly one `Soft / hard / rails: 0 0 0` line. The shared gate accepted the zero fixture and rejected each individual nonzero counter with child exit 0. The real gain workload passed that gate in 27.45 s. Its generated CSV matched the accepted measurement by SHA-256.
- Integration and Full now require the result-contract test to exit zero and emit its completion marker. The corrected Integration command ran the new step successfully in 4.94 s. Integration took 159.63 s and exited 1 solely for the existing PNG inventory finding. Seven Windows smoke tests ran without skips.
- The rerun used Modula 0.0.0-dev on Windows x86-64 from the dirty review tree based on `9bb6adf9`. It reused the earlier Quick, Full and offline R11 results above for the unaffected steps. ESP32 storage, platform and UI tests remain outside the profiles and are future coverage work.

## Result contract and remaining operator work

- Each run gets its own ignored directory and JSON summary. Steps record exit status, duration, log, reason and verified Windows build identity where applicable. Required failure or unexplained skip yields exit 1. Explicitly skipped playback produces an incomplete run if every required check passes. The license failure remains blocking in Integration and Full.
- The controlled PowerShell test exercised success, wrong, missing and duplicate evidence, an exit of 77 accompanied by a success marker, allowed and unexpected skips, mismatched profile/options, disabled Python assertions and a later success following an earlier failure. The same log name was reused in the test to verify that empty output could not pass using a stale marker. A concurrent real invocation was rejected by the checkout lock before launching a child.
- The previously reported Get-FileHash lookup failure occurred when the coverage script was launched from a Python wrapper. The direct and Python-mediated probe both resolved the command on this run, so the original cause remains unconfirmed. The entry point starts native Windows PowerShell directly with its built-in module directory for child scripts. The Quick run verified restoration of the caller's PATH, module path and validation endpoint/skip settings.
- The profiles remove manual orchestration of builds, suite selection, scenario evidence checks, status collection and timings. Operators still supply a working desktop audio endpoint or an explicit skip reason, and run physical USB/MIDI, audio endpoint, listening and R11 qualification procedures separately. The checkout lock coordinates profile invocations. Run standalone builds and tests serially with profiles.
- Coverage retains the existing denominator. The inventory check flags `docs/design/noju-ui-v2.png` for separate provenance review. Physical qualification and activation retain their existing gates.

# QA-001A · Test infrastructure and automation audit

Modula 0.0.0-dev · 2026-12-27 · Windows x86-64 and offline TULIP4_R11 · branch `modula/qa-001a` from accepted main `9e019f2186bcdf1b59cb51ee07a74197ca5010e1`. Tracked files were clean during measurement. Untracked files were present. [ROADMAP](../ROADMAP.md) remains the sole plan. This is an audit and proposal for review.

## Findings

The project owner accepted this audit for integration in [issue #7](https://github.com/fredmerk/tulipcc/issues/7).

- The largest opportunity is to make the existing tests easy to select and verify. Tests already exercise actual PCM output, simulated device loss, synchronization and retained resources. No new framework is needed.
- **Open failure on accepted main.** [check_licenses.py](../tools/audit/check_licenses.py) returned 1. Both diagnostics refer to the same tracked asset, `docs/design/noju-ui-v2.png`, introduced in `423c95ac`, blob `57ca55617db80568280c11c70f9dc46d9497eaa7`. It has no entry in [ASSET_INVENTORY.csv](audit/ASSET_INVENTORY.csv). Establish provenance, permission and reviewed status before updating the inventory. No clearance inferred and no inventory change here.
- The unchanged Release build saved 53.18 s versus an empty Release object directory. Compiling and linking standalone mocks often costs far more than running them. Preserve correctness of build inputs before reusing any result.
- A zero exit alone is weak evidence. The WinMM executable accepts an unrecognized mode by falling through to its default suite. Require the expected scenario marker, skip count and denominators as well as exit status.

## Timing method and build cost

Wall times are in seconds for one Windows host. Commands ran sequentially with no concurrent benchmark jobs. PowerShell Stopwatch around the documented scripts and Python perf_counter around child processes include process launch. The compiler itself uses eight make jobs. Stage times approximate intervals between timestamped output lines. Sums exclude review time, gaps, backups and tool authorization. One observation per row unless noted. No percentile or guaranteed timeout follows from these samples.

[Windows build](WINDOWS.md) via `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release` or Debug. Pinned local w64devkit GCC 15.2.0, SDL2, existing AMY audio bank and installed tools. Default playback and capture indices −1 for smoke. No operator played a device.

| Windows invocation | CC count | Before first CC or LINK | First CC to LINK | LINK to size | Total s |
|---|---:|---:|---:|---:|---:|
| Debug first, existing object tree | 326 | 4.966 | 42.318 | 1.674 | 49.290 |
| Debug unchanged | 0 | — | — | — | 3.794 |
| Release empty object tree | 326 | 4.292 | 52.537 | 1.335 | 58.279 |
| Release unchanged | 0 | — | — | — | 5.100 |
| Release only target EXE set aside | 0 | 4.255 | — | 0.829 | 5.171 |
| Coverage unchanged objects, fresh counters and tests | 0 production | — | — | — | 24.695 |

The original Release object directory was saved before the cold object build. This measures recompilation with installed dependencies, not a new machine or empty filesystem cache. Debug's first rebuild was observed without assigning a cause. Unchanged means no source edit and no link. The relink isolates the linker with warm objects. A one-source edit was not measured. Both standard configurations publish to the same native EXE and SDL location. Run smoke against the intended configuration before another build replaces it.

## Inventory and measured results

Paths below are relative to [tools](../tools/) unless specified. Times include preparation, compilation and linking by Python wrappers. C rows separate GCC compile plus link from execution. Historical test names remain useful even when their target or configuration is retired. A script, process, test case and internal assertion are different units.

### Windows, AMY and NOJU

| Suite | Seconds | Evidence and scope |
|---|---:|---|
| test_windows.py, Release | 8.618 | PASS 7/7, no skips. Identity, options, audio start failure, scripted MIDI, LVGL mouse and close during a note, storage round trip and invalid root |
| test_modula_module.c + shared module.c | 0.333 + 0.123 | PASS normal lifecycle, underflow, overflow in separate processes |
| test_amy_core.py / .c, Debug | 3.665 | PASS checked allocation and teardown, preset recall and busy rejection, render-lock contention, oscillator and envelope parameters, queue saturation, pan, filters, combined six-voice PCM and heap |
| test_noju_controls.py / .c, Debug | 15.111 | PASS actual LVGL view, 24 controls, readback, rapid channel changes, held notes, sustain, rejection and convergence plus linked MIDI cases |
| Same, Release | 14.332 | PASS. 16 cycles in 6.165 s, 336 RX, 16 TX, zero drops, 1,063 blocks, 125.3 µs max render, zero over period |
| test_windows_miniaudio_lifecycle.py / .c | 1.246 | PASS build-local glue with device stubs, failure cleanup and ownership |
| test_windows_display_shutdown.py / .c | 28.402 | PASS all 15 normal, startup, texture, rollback, late readiness, cancellation, signal, timeout and retention cases. Four timeout cases alone used 21.906 s. Expected child error exits including 77 were verified |
| noju_gain_001/measure.py + measure.c, Release | 28.877 | PASS 556 cases. Presets, voicings, velocity, cutoff, gain, clipping and selected WAV replay. Zero soft/hard/rail samples. Generated CSV SHA-256 matched the [accepted CSV](validation/noju-gain-001/metrics.csv), `8a41d14c3e753cca505e0a070c7da437f3e046eff1f72c6efc293015817ee69b` |

The gain run compared the complete CSV externally. The driver itself checks replay and internal consistency. Regenerate only in a separate output or preserve the previous replay first. PCM checks can establish continuity and numerical behavior for the stimulus. They cannot establish subjective quality or physical output continuity.

### Windows MIDI

Compiled test_win_midi.c using the workspace GCC with `-std=c11 -Wall -Wextra -Werror`, linked winmm and user32. Standard compile/link 1.467 s.

| Invocation | Seconds | Observation |
|---|---:|---|
| Default | 5.334 | PASS bounded RX/TX, discovery, refresh, assignment, cancellation during blocked open, handle reuse, queue stress, fault and restart |
| --retained-close | 0.020 | PASS retained session |
| --late-rx-retained-input | 0.018 | PASS late input isolation |
| --input-change-unconfirmed | 0.062 | PASS unconfirmed close prevents activation |
| --input-disconnect | 0.166 | PASS PnP registration, removal, delayed cleanup, retry and explicit reconnect |
| --baseline on ordinary binary | 5.555 | Invalid measurement. Default tests ran again. Missing compile-time WIN_MIDI_BASELINE mode, excluded from profiles |

The controls wrapper compiles the same harness with WIN_MIDI_RENDER_TEST and runs --input-change-audio, --combined-midi-load and --loss-release-during-failed-cleanup against the actual bridge, LVGL and AMY. Their times are already inside each linked row. These establish PCM release before a blocked reset or failed close, beyond what a mocked callback counter can show. The real-device --baseline-device mode requires known endpoints and permission to send MIDI.

### ESP32-S3 host tests

The following are Windows processes. They do not drive a board. Standalone C tests used the documented GCC flags and mock include roots. The UI headless checks linked the existing Debug LVGL objects. The [storage recipe](MICROPYTHON_RETIREMENT_B_RESULTS.md) uses the pinned LittleFS tree. Old recipes pointing to the retired MicroPython checkout are obsolete.

| Suite | Build + run s, or wrapper total | Result |
|---|---:|---|
| test_esp32_amy.py / test_backend.c | 37.321 | PASS nine process invocations including startup, PM retention, blocked render/write, quiescence, runtime failure, restart budget and main owner |
| Same, legacy-dma-config | 7.612 | PASS separate configuration verifies unchanged SDK defaults |
| test_idf_i2s_backport.py / .c | 0.877 | PASS extracted pinned I2S allocation and cleanup faults |
| test_esp32_midi/test_ingress.c | 2.243 + 0.099 | PASS 12 reported scenarios, 277 message/notice checks, framing, SysEx, disconnect, overflow and wake races |
| test_esp32_midi/test_tx.c | 2.221 + 0.096 | PASS 11 scenarios, destinations, completion, timeout, rejection, stale token, stop and wake |
| test_esp32_storage/test_storage.c | 0.765 + 0.149 | PASS mount failure, volumes and file operations |
| Same with AMY hooks | 2.542 + 0.136 | PASS repeats storage and adds file adapter, ownership, EOF, seek and injected I/O faults |
| test_esp32_platform/test_platform.c | 0.413 + 0.725 | PASS 50 processes covering 8 missing checks, 23 platform/OTA cases, 5 shutdown cases and 14 integrated startup cases |
| test_esp32_ui/test_ui.c | 1.962 + 0.634 | PASS 13 deadline, ordering, race, overflow and failure modes |
| test_startup.c | 2.630 + 0.294 | PASS 14 display and touch startup/cleanup modes |
| test_gt911.c | 2.461 + 0.131 | PASS primary, fallback, failure |
| test_assert.c | 0.244 + 0.093 | PASS expected abort handler exit 73 |
| test_validation_workload.c | 1.742 + 0.146, 1.879 + 0.155, 1.531 + 0.138, 1.647 + 0.131 | PASS reference, local, quantized and qualification full-to-local redraw |
| test_native_viewport.c | 3.539 + 0.175, 3.308 + 0.195 | PASS default and background refill. Each checked 17 allocation failures |

The nine standalone groups from ingress through assertion consumed 17.838 s including 15.481 s of compiler/linker time. The six headless variants consumed 14.586 s. Do not reuse the same object across incompatible preprocessor definitions. Reuse unchanged LVGL objects with the same headers and build flags.

Additional viewport runs with overlays disabled passed. Direct PSRAM took 3.336 + 0.179 s, Direct with validation 3.403 + 0.178 s, background-only 3.336 + 0.198 s and background with refill probe 3.318 + 0.197 s. They used Stage 2C/2E host shims. The shims are ignored artifacts. A fresh clone cannot reproduce all four from tracked inputs alone. Keep this visible as a prerequisite gap. GT911, UI startup and assertion recipes also relied on existing generated configuration headers.

### Offline builds, probes, audit and resource tools

| Entry point | Seconds | Result |
|---|---:|---|
| .vscode/Build-Tulip.ps1 -Native | 53.154 | PASS incremental IDF v5.4.1 build, 1,167,536-byte image |
| Same with -NativeAudio -NativeValidation -NativeQualification -NativeScanout DIRECT_PSRAM -ValidationWorkload LOCAL | 39.969 | PASS incremental, 1,176,032-byte image |
| test_esp32_platform/compile_esp32.py | 1.166 | PASS platform object, prerequisites and symbols |
| test_esp32_storage/compile_esp32.py without / with --amy-hooks | 2.753 / 3.908 | PASS isolated storage archive checks |
| audit/test_footprint.py, test_footprint_review.py, test_midi_protocol_model.py | 0.128 / 0.098 / 0.102 | PASS 5, 6 and 6 tests. Historical tooling and protocol model, separate from production MIDI |
| audit/test_memory_candidates.py --cc with local GCC | 0.376 | PASS candidate PNG, allocation and zeroing checks. Historical candidates only |
| audit/run.py --tool syntax | 0.216 | PASS 40 Python files, no reported syntax findings |
| audit/check_licenses.py | 0.288 | **FAIL** inventory finding above. No release-mode run |
| Measure-WindowsCoverage.ps1 | 24.695 | PASS warm campaign. Details below |

Both R11 builds used existing build trees, regenerated configuration and linked images offline. Warnings included CMake path escaping and unknown XTAL_FREQ_AUTO and SPIRAM_CACHE_WORKAROUND symbols. No fresh R11 clean time or physical runtime was measured. The firmware output sizes match the prior resource assessment. Files were backed up before rebuilding.

**Resource evidence available without new tooling.** The combined MIDI harness measures queue counts, process and worker CPU, sampled private bytes, handles, render execution and gaps. The checked AMY and control suites measure heap, deltas, PCM, pixel flushes and acknowledgement timing. The gain driver writes CSV, JSON and WAVs. Use toolchain size/section inspection, build logs, IDF maps, native_validation, native_qualification and prepare_b3c_trace.py for image, heap, stack and timing comparisons. audit/footprint.py, footprint_review.py and m1_004a_edges.py cover historical static analysis. Do not equate coverage builds, mocked CPU or host memory with device qualification.

### Inventory outside the timed campaign

- build_identity.py and test_build_identity.py cover clean, dirty, staged, untracked, configuration and unchanged output. The test creates a disposable Git fixture commit, so it was left out under the no-commit instruction. The Windows smoke identity check did run.
- probe_amy_esp32.py and probe_lvgl_esp32.py are earlier isolation probes tied to the legacy build database. They were not rerun as current native release gates. prepare_amy_core.py, prepare_idf_i2s.py and prepare_i2s_fault_validation.py are build or fault preparation inputs. The paired IDF target applications test_esp32_amy_target/main/test_audio.c and test_idf_i2s_target/main/test_i2s_faults.c require separate on-board validation.
- .vscode/Simulate-Tulip.ps1 supplies build and interactive launch. Enter-TulipIdf.ps1 sets up IDF. Historical diagnostics and operator procedures include [WinMM performance](M2_001D_RESULTS.md), [KeyStep PnP](NOJU_001D3B4_RESULTS.md) and [R11 qualification](M1_012B3C2C_VALIDATION.md). A diagnostic stall proves the exercised synchronization boundary only.
- Separate historical or non-Modula suites were inventoried without running other products. These include tulip/server/test_hardware_tags, test_latest_dedup, test_reference_tools and test_tag_versions, tulip/shared/test_amy_sequencer and test_amyboard_encoder, test_amyboard_neoslider, test_amyboard_sketch_midi_callbacks, amyboard-py/self_test and the VCV Rack board, Linux MIDI and SysEx smoke C files. amyboard_loadsweep, amyboardctl and amyworld_recorder are separate hardware/recording utilities. Vendored dependency internal tests are outside this first-party audit.
- Existing workflow files cover syntax, license inventory and AMY pin/document consistency. No upstream workflow was invoked. External static-analysis adapters and sanitizers are outside this run. No installation, board access, flash or deployment was performed.

## Reliability and timing reconciliation

With `-DWIN_MIDI_BASELINE` the measurement build took 1.320 s and --baseline produced idle, normal and burst records in 9.739, 9.666 and 9.683 s across three runs. All returned success. Idle wake rates in the first were 3.80/s for both worker and control. All normal messages were accepted. Burst RX accepted 2,240 each. TX rejected **7, 14 and 6 of 2,240** respectively. All accepted TX was submitted, no outstanding messages or driver errors. The harness verifies accounting under overload. These varying rejection counts are real and do not prove the cause of each rejection. Record drops separately from pass/fail. Neither Debug nor Release linked playback dropped messages.

Default WinMM passed the initial run and two intentional repeats (5.334, 5.446, 5.452 s). ESP ingress passed in 0.099, 0.022, 0.021 s and TX in 0.096, 0.023, 0.020 s. The ESP AMY pair mode repeated cycle and runtime fault cases in 7.289 s including preparation. No intermittent pass/fail reversal observed in this narrow sample. Suites run once have no flakiness estimate. The license failure remains open. No unittest skips in the two smoke runs. Excluded or unavailable checks above do not count as passes.

**Sequential elapsed time, derived from individual measurements**

| Scope | Seconds |
|---|---:|
| Distinct host tests, tools, probes, synthetic measurement and gain including compilation, excluding standard builds, coverage and firmware | 220.247 |
| Add warm Windows Debug + Release 8.894, warm coverage 24.695 and both incremental firmware builds 93.123 | **346.959** |
| Substitute first Debug and empty Release object builds for warm Windows builds | **445.634** |
| Entire audit, 85 timed entries including repeats, alternate build measurements, invalid mode and failure | **502.876** |

These are sums of observed commands, not a single uninterrupted CI job. The 45.640 s in explicit standalone C compile/link entries are already included. Python suites also compile and link internally. Their wrapper times cannot be split reliably from these observations. No elapsed time assigned to unrun hardware or manual work.

## Windows coverage and missing evidence

The [campaign](../tools/Measure-WindowsCoverage.ps1) used the existing pinned environment, deleted prior counters in its own build directory and selected current linked objects. Warm production build returned at 3.598 s, smoke output at 14.212 s, default WinMM at 19.616 s and reporting began around 22.718 s. Output is buffered by suite. The campaign runs Windows smoke, default WinMM, module normal/underflow/overflow and checked AMY. No smoke skips. Results reproduced the accepted baseline.

| Metric | Covered / measured | Percentage |
|---|---:|---:|
| Lines | 2,120 / 3,219 | 65.9% |
| Functions | 191 / 258 | 74.0% |
| Branches | 1,331 / 2,704 | 49.2% |

Sixteen first-party Windows/shared files have counters. Harnesses, mocks, imported fonts and third-party libraries are filtered. module_registry.c appears on the unmeasured list and needs inspection for executable lines before counting it. R11 is outside this denominator. The older [C4 baseline](NOJU_001C4_RESULTS.md) measured 1,237/2,080 lines. Never score a reduced denominator as test improvement. Keep counts and file lists by revision. At a fixed 3,219 lines the 80% objective needs 456 additional hits.

| Uncovered executable lines / branches in current report | Why the gap matters |
|---|---|
| display.c 403 / 412, keyscan.c 194 / 203 | 597 of 1,099 missing lines. Separate reachable native paths from dormant legacy code before targeting them |
| main.c 131 / 144, unix_display.c 42 / 18 | Shutdown and error paths run separately. Verify real object instrumentation when linking wrappers |
| win_midi.c 94 / 189, bridge 35 / 46, MIDI view 78 / 90 | Four standalone modes and linked PCM, blocked cleanup, loss, channel and popup exercises absent |
| NOJU view 71 / 156, Windows owner 3 / 5, NOJU module 9 / 56 | Widget interaction and rejected edits offer branch evidence even with high module line hits |

The campaign also omits Miniaudio stubs, the gain sweep, ESP mocks, probes and hardware tests. Some instrument generated glue, different production configurations or external dependencies. Report their own assertions and scope separately. Adding command invocations alone cannot yield gcov hits from ordinary objects. The linked MIDI harness includes win_midi.c with injected calls and excludes the original object. Keep one instrumented implementation per executable, identify source aliases, and verify merged counters against the active link list. Compare per-file hit deltas on the same SHA before forecasting coverage improvement.

## Proposed profiles for review

Estimates below use measured sequential sums with current launchers. They assume installed tools and valid warm objects. Stop on a build failure, preserve independent failures and distinguish unavailable prerequisites from a green run. The open asset finding would make all three profiles non-green if run now.

| Profile | Proposed scope | Estimated wall time |
|---|---|---|
| Quick | Warm Debug build, checked AMY, module trio, standard WinMM plus four special modes, Miniaudio lifecycle, audit unit checks, syntax and inventory. Add the relevant host test for touched code | 17.436 s base, typically 15–25 s. Add about 15 s for linked Debug controls on UI/MIDI work |
| Integration | Both warm Windows builds, seven Release smoke tests, both linked controls, checked AMY, Miniaudio, shutdown matrix, module and WinMM modes, ESP AMY both configs, I2S, ingress through UI assertion, audit checks and warm coverage | 177.342 s or about 3 min. Add 93 s for both firmware profiles on board or shared changes. First Windows recompilation adds about 99 s |
| Full | Integration plus gain replay and CSV comparison, instrumented MIDI baseline, workload and viewport variants, native platform/storage probes and both offline firmware builds. Include fresh build verification and targeted repetitions when qualifying | 347 s warm or 446 s with observed Windows recompilation. Allow 8–12 min for targeted repeats and variation. Fresh IDF, cold coverage, long soaks and operator time additional and unmeasured |

Full is autonomous only through the offline evidence. Keep long-running qualification separate. A 30-minute board soak alone consumes at least 30 minutes. Human time includes connecting devices and interpreting failures. An operator-free desktop still requires usable video and audio endpoints for playback. An explicitly skipped playback run is incomplete for integration.

### Reuse and scheduling

1. Retain Debug and Release compilation once per changed input set. Consume their own link response files. Keep output publication, smoke and the display shutdown suite serialized. The latter needs Debug link inputs. Do not substitute coverage objects for Release timing. The 285 LVGL compile messages among 326 per rebuilding configuration make correct incremental reuse especially valuable.
2. The ordinary module, WinMM and AMY suite overlap coverage. Keep configuration-specific integration assertions until equivalence is demonstrated. The AMY storage variant repeats ordinary storage. The ESP pair is a diagnostic subset. Repeated selectors for TX/ingress duplicate default paths. Use targeted repetitions for races or explicit alternate configs only. Keep genuine timeout paths intact.
3. Independent audit units, module tests and distinct ESP mock binaries can overlap if their output directories are separate. Run inexpensive pure checks during an unrelated build. Limit contention on the eight-job compiler. Serialize IDF profiles sharing configuration, ESP AMY preparations, storage probes with common destinations, coverage writers, playback and all CPU/timing measurements. Never run two smoke suites against a shared desktop focus or endpoint. No parallel speedup was measured.
4. Reuse results only for matching tracked and dirty inputs, dependency revisions, tool versions, flags, generated headers, harness, linked objects and fixtures. Capture version, SHA, target, configuration, skip reasons and denominators. Cache compilation preferentially. Refresh real-time and concurrency evidence for integration. Never reuse a stale success after a failed build or treat mock evidence as board acceptance.

## Minimal implementation sequence proposed

Effort and operator savings are planning estimates for a developer familiar with the harnesses. Active minutes exclude unattended runtime and overlap between rows. No current hands-on time study was available. Coverage opportunities are bounded by missing lines above. Actual gains require a paired run.

| Order | Candidate and acceptance signal | Active minutes saved per applicable integration | Effort | Risk reduction / expected coverage |
|---|---|---:|---|---|
| 1 | Consolidate existing commands and prerequisites into a short explicit list, then one small PowerShell entry point with fail/skip/expected-exit and positive marker checks. Capture timings and one summary. Resolve the asset review separately | 4–8 | 0.5–1 day | High, prevents false greens and forgotten cases. No direct line increase |
| 2 | Include four special WinMM modes and linked UI/PCM in the existing coverage script, then add shutdown paths. Compare counters and detected file set before/after | 2–4 | 1–2 days | High, MIDI and views have 278 missing lines combined, main has 131. These are ceilings |
| 3 | Preserve matching objects and separate build from execution for frequent C mocks. Document current header origins and make the existing viewport shims reproducible after review | 1–3 | 1–2 days | Medium to high, faster repeat tests and portable fault checks. No direct Windows denominator change |
| 4 | Add deterministic musical cases to existing linked C tests and compare gain CSV or selected metrics via Python | 3–6 | 1–2 days | High musical risk reduction. Mainly branch and PCM evidence |
| 5 | Summarize CPU, heap, drops, gaps, artifact sizes and PnP trace ordering from existing logs. Flag missing identity, missing acknowledgement and missing workload markers | 3–8 | 1–2 days | High diagnostic value, low direct line gain. Keep hardware operator verdicts independent |

**Musical scenarios worth adding after contract review.** Existing tests already handle the same pitch across channels, pedal release, six active voices, channel changes, device loss, parameter saturation and idle-only recall. No complete linked PCM assertion sequence was identified for repeated same-key Note On at different velocities with both Note Off encodings, a seventh note stealing a sustained voice followed by a late old Note Off, dropped Note Off or pedal-up during RX recovery followed by fresh playback, or immediate same-pitch reuse across a removed and manually reassigned source with delayed prior events. Define the expected voice and pedal policy first. Reuse the paced renderer and deterministic MIDI injection. Assert ownership, bounded release energy and continued fresh notes without relying on sleeps or subjective volume. No changes to current preset semantics are proposed here.

**Keep human or hardware gates explicit.** True USB removal identity and notification latency, distinct physical inputs, audio interface recovery, endpoint latency, listening for clicks and musical quality, physical touch/panel behavior, actual DMA/USB ownership, I2S and scanout continuity, flash interference, reboot and long-run stack/heap margin require representative equipment or human judgment. Trace correlation, counter collection, screenshot or widget-state comparison and threshold checking can be autonomous. Preserve B3C reconciliation, standalone fault and physical timing requirements before B4, then B5 combined acceptance and separate activation review. No gate is closed by this report.

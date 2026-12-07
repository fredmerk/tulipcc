# Local validation and resumption queue

Status 2026-12-07: owner temporarily has no access to the Windows development PC. This file is the durable handoff, not a request to run anything now. Work remotely on source review, isolated host tools, design and test preparation. No firmware changes, tool installation, flash, release or merge are authorized by this queue. Never mark a task PASS merely because its implementation or plan exists.

Status terminology: PREPARED = implementation/specification available but target validation pending; HOST PASS = actually executed in a non-target environment, not Windows/ESP32; NOT RUN = no execution evidence; BLOCKED = prerequisite missing; PASS = relevant target evidence recorded.

## A — first local session, no hardware or new tools

| ID | Task | Current status | Acceptance / evidence |
|---|---|---|---|
| PC-01 | Fetch and inspect tulip-hardening; preserve local/submodule changes | NOT RUN | Exact revision, root and recursive status, reviewed expected MP bootstrap diffs |
| PC-02 | Audit runner syntax and license inventory, release mode | NOT RUN (historical syntax PASS at f4a56ba) | Exact exit codes; 439 historical assets / 85 dependency rows expected at initial baseline; release checker expected to fail; investigate any unexpected failure |
| PC-03 | Footprint collector and review unit tests | PREPARED; review logic six tests HOST PASS on synthetic fixtures, exact committed source identity verified by Git blob hashes | Windows CPython tests, report output, no mutation of history |
| PC-04 | Check GitHub Actions results | NOT RUN | Report actual code/license workflow statuses; no automatic release or deploy |
| PC-05 | Execute original audit mission Batch A on isolated unchanged baseline | NOT RUN | docs/audit/CODEX_AUDIT_MISSION.md; actual compile DB, generated sdkconfig, partition table, warnings, existing tests; keep baseline separate from fixes |
| PC-06 | Obtain comparable diagnostics-off ESP32 and Windows build snapshots before functional corrections | NOT RUN | Fresh successful build evidence, exact profiles, artifact hashes, verified partition layout, local reports, sanitized JSON history |

From root in PowerShell, inspect status before any switch or pull; stop on unexpected changes. Do not reset expected MicroPython changes.

~~~powershell
git status
git fetch origin
git switch tulip-hardening
git pull --ff-only origin tulip-hardening
git rev-parse HEAD
git submodule status --recursive
git -C micropython status --short -uall
git -C micropython diff --cached
git -C micropython diff
python tools/audit/run.py --tool syntax --report .idf/audit/python.json
python tools/audit/check_licenses.py
python tools/audit/check_licenses.py --release
python tools/audit/test_footprint.py
python tools/audit/test_footprint_review.py
python tools/audit/footprint_review.py --metric app_bytes
python tools/audit/footprint_review.py --metric exe_bytes
~~~

Record each native exit code independently. --release intentionally fails; do not bypass it. Existing mission Batch A is historical and baseline-only; do not apply its branch/push instructions to hardening patches. A separate checkout may require additional workspace preparation; ask for approval rather than changing the user's existing workspace.

For PC-06, run the documented Windows build scripts (without -Flash), separately, after source state and tool/profile review. Use successful build logs and confirm actual output paths. ESP32 CMake project is micropython; expected default build path tulip/esp32s3/build/micropython.bin, but verify from generated project description/build logs rather than select by filename alone. Windows script copies the executable to tulip/windows/build-standard/tulip.exe. Create explicit profile JSON using footprint/README.md and use the collector commands there, with actual evidence paths and reviewed-bootstrap only after actual diff review. Never relabel a stale artifact with current HEAD. Historical snapshots have incomplete profile fingerprints and remain historical. Do not force them into the new comparison series.

Collect IDF size, size-components and size-files reports in the activated local environment after verifying build directory and tool version. Activation . .\.vscode\Enter-TulipIdf.ps1 changes working directory to tulip/esp32s3. Run idf.py size, idf.py size-components, idf.py size-files from there using existing configured build. Preserve output headers, version and exact commands; no guessed parser. Windows collect PE section data with existing reviewed w64devkit objdump/size, exact compiler flags and SDL2 DLL size. Keep raw logs/maps/config locally. No new binaries in Git.

## B — host validation, separately authorized tool setup

| ID | Task | Status | Acceptance / evidence |
|---|---|---|---|
| PC-07 | Exact tool version/provenance/license approval for Ruff, Cppcheck, Clang-Tidy and sanitizer configuration | NOT RUN | Follow original Batch B; no global installation or unapproved tool |
| PC-08 | Run existing analyzer adapters and evaluate sanitizer availability | NOT RUN | Exact commands, actual DBs, unsupported flags, errors and reports; no silent suppression |
| PC-09 | Validate footprint capture end-to-end including reviewed MP bootstrap, unexpected changes, stale artifact procedure and overflow | PREPARED | Disposable checkout and synthetic fixtures, no fabricated build result |
| PC-10 | Verify build-wrapper capture and IDF/PE report formats before automatic integration | BLOCKED on PC-06 | Exact schemas and build success/failure semantics; no automatic snapshot of failed build |
| PC-11 | Prioritized MEM-001/SEC-001/SEC-002 baseline tests; other targeted regressions | NOT RUN | TEST_PLAN.md; host mocks first; separate branch and approval for fixes |

## C — actual hardware, separate authorization

| ID | Task | Status |
|---|---|---|
| HW-01 | Confirm effective configuration, task stacks and affinities, safe recovery/backup | NOT RUN |
| HW-02 | Validate diagnostics off/on, metric accuracy, overhead and snapshot safety | NOT RUN; design only |
| HW-03 | Capture idle/nominal/stress heap, PSRAM, GC, scheduler, MIDI, audio and physical touch metrics | NOT RUN |
| HW-04 | Hardware regression, 100 controlled boots, 72h endurance | NOT RUN; later readiness target |

No flash, real OTA, destructive power interruption or eFuse operations without explicit authorization. Do not claim desktop evidence proves hardware. Track each result with exact revision, command, status and evidence in TEST_RESULTS.md / PERFORMANCE_BASELINE.md; append actual footprint snapshots separately. Update this queue after each session; record newly deferred local steps here instead of relying on chat memory. No production correction may be called verified before its relevant target validation.

## Offline evidence — 2026-12-07

Python 3.13.5 on isolated Linux host; command python -m unittest -v test_footprint_review, 6 tests PASS (synthetic fixtures). Source identity confirmed by matching local git hash-object to committed blob IDs: footprint_review.py 13dcd80595a8cffbb849f422d3c77a5aa68ae6f6, test_footprint_review.py f1a5adc58d8c352b1dc40ab3faae521dcea22f4c. SHA-256 respectively 0ecc629ee78a13c698c359def2fb39fa190bd33e9000fc6ec1672b1d3f613a14 and a936a77d09fef1e31f7023c87e0d717a08fb5dda3bf14f6b71dbd2ae152702f9. No Windows, actual artifact capture, original collector tests, native build or firmware execution performed. All corresponding PC tasks remain open.

## H1/H2 deferred follow-up (2026-12-07)

| ID | Task | Status |
|---|---|---|
| PC-12 | Verify exact source and apply H1 candidate patches individually in disposable checkout / approved implementation branch; run host harness | HOST PASS on isolated hunk harness; patches not applied, not target-tested |
| PC-13 | Actual LodePNG screenshot tests, allocation failure, Python VFS exception/short write, bounds and filename/arity cases; compare image output and footprint | NOT RUN |
| PC-14 | Desktop calloc behavior and alignment call-site audit, ESP32 build regression | NOT RUN |
| PC-15 | Confirm AMY parser producer serialization, MIDI task config, desktop threads and MP scheduler/GC contexts; decide queue ownership and overflow policy | PREPARED source map; target evidence pending |
| HW-05 | MIDI/USB/UART/local simultaneous traffic and scheduler saturation, audio continuity and note recovery; measure memory/latency | NOT RUN; separate hardware authorization |

See H1_MEMORY_PLAN.md and H2_CONCURRENCY_PLAN.md. Preserve baseline before patches; no changes to production code until focused implementation is authorized. Review additional screenshot observations for register/test IDs.

### Offline H1/H2 evidence

Linux x64 GCC 14.2.0 / Python 3.13.5: memory candidate hunk harness PASS; six MIDI protocol model tests PASS (6250 short serial sequences). Commands: python tools/audit/test_memory_candidates.py --cc <reviewed compiler> (local candidate copies provided with --candidates), python tools/audit/test_midi_protocol_model.py -v. Actual execution used /usr/bin/cc and isolated temporary copies, not Windows or a full Tulip checkout. Git blob identities of tested source: memory harness 92d696bcb56788370669c2c522fd0ed29f5e8404; protocol model e8d0735d14140e302ae012682f167e18a2484da2; PNG patch 6b350b2647f3bedcf30195650842ecaa649124bb; calloc patch 4c355b3d7916095768fcae88ffe93757cd89d488. Compare committed blobs before relying on identity. Add the above commands to PC-12/15 (compiler path on Windows must be the reviewed workspace GCC, not assumed global cc); still no real LodePNG, native thread, firmware or footprint results. All target tasks remain open. No new tool installed.

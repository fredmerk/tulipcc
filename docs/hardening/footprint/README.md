# Footprint history

This is a permanent H4 measurement ledger. Historical entries are transcribed from [BUILD_BASELINE.md](../../audit/BUILD_BASELINE.md), not newly measured. Compare sizes only within the same target, build profile, effective configuration and measurement definition. All integer size metrics use bytes. Do not equate image size, static RAM, peak RAM and on-device storage.

## Capture cadence

Record both targets before the first functional correction, after every successful build intended for reviewed integration and at each milestone. For documentation-only commits record nothing unless a new build is meaningful. Capture on the exact built revision after successful build, before other changes; retain the build log, map and effective configuration locally under .idf/audit/footprint/ with provenance and SHA-256. Commit only sanitized small JSON snapshots in this history (separately from source fixes if needed); do not commit binaries, maps, full logs, personal paths or secrets. Never overwrite historical entries; if erroneous, annotate and supersede by a new record. CI capture integration is planned, not installed.

## Initial host utility

`tools/audit/footprint.py` uses Python standard library and Git, does not build, flash, install tools or modify production files. It records file sizes and SHA-256, HEAD, status and recursive submodule status digests, explicit profile, effective OTA capacity and optional evidence report hashes. It relies on the operator to identify the actual freshly built artifact and successful log: a matching HEAD alone cannot prove binary provenance. Save exact build command, relevant config hashes, tool versions, staged/unstaged/untracked submodule changes and fixture information in local build evidence. Expected dirty MicroPython bootstrap state must be documented. After inspecting actual staged/unstaged/untracked changes against BUILD_BASELINE.md and explicitly reviewing them, the operator may add `--reviewed-bootstrap`. The tool rejects unexpected tracked root changes, gitlink mismatches and unexpected MicroPython paths/statuses, hashes exact contents of the known bootstrap files, and includes that fingerprint in the series identity. This is not a license or patch approval; the operator must review contents, and ignored/untracked root build inputs remain an evidence obligation. Clean and reviewed-bootstrap builds remain separate series. Other dirty snapshots cannot yield deltas.

Create a local JSON profile (example shape only; replace every placeholder with actual evidence):
```json
{
  "target": "esp32-TULIP4_R11",
  "build_type": "performance",
  "toolchain": {"esp_idf": "exact revision", "gcc": "exact version"},
  "configuration": {"sdkconfig_sha256": "actual hash", "partition_table_sha256": "actual hash", "flags": "effective options"},
  "diagnostics": "off"
}
```
For Windows use target windows-x64, exact compiler/linker/SDL2 version, build options and dependency/config hashes; distinguish debug, release and sanitizer builds. Do not put absolute paths or secrets in profile. The canonical profile digest and effective OTA capacity define a comparison series; profile changes create a new series. Source revisions vary within a series. Do not include source revision or build artifact hash in profile; these are recorded separately.

Examples from repository root in PowerShell, **after** a successful build, with actual paths selected from build output:
```powershell
$rev = git rev-parse HEAD
python tools/audit/footprint.py capture --target esp32-TULIP4_R11 --stage M0-baseline --profile .idf/audit/footprint/esp32-profile.json --built-revision $rev --build-log .idf/audit/footprint/esp32-build.log --artifact "app=<actual application bin>" --slot-bytes 3735552
python tools/audit/footprint.py capture --target windows-x64 --stage M0-baseline --profile .idf/audit/footprint/windows-profile.json --built-revision $rev --build-log .idf/audit/footprint/windows-build.log --artifact exe=tulip/windows/build-standard/tulip.exe --artifact sdl=tulip/windows/build-standard/SDL2.dll
python tools/audit/footprint.py report --metric app_bytes
python tools/audit/footprint.py report --metric ota_free_bytes
python tools/audit/footprint.py report --metric exe_bytes
```
The OTA slot value is historical; confirm actual generated partition layout (use smallest supported OTA slot if unequal). Optional artifact names bootloader, partition_table, system, drums, sdl, etc. produce separate byte metrics; do not sum overlapping/alternative images. Use --report-file map=path or size_components=path to retain report hash without committing raw report. The initial collector does not parse these reports. Report delta is absolute bytes versus preceding comparable snapshot; historical entries and unreviewed dirty snapshots display n/a. No fabricated zero for missing metrics. Negative OTA headroom exits 2 after storing evidence. A failed build is not a size result.

## Planned extensions

- ESP-IDF existing size, size-components and size-files outputs: inspect actual version/schema first; preserve region attribution (flash text/rodata, static DRAM/IRAM, etc.), separate bytes from live heap. Record largest component deltas, not object size sums that double-count sections.
- Windows PE linked sections, stripped/unstripped copies separately, DLL and distribution size; no stripping production artifacts just to improve metric. Working set/private commit at controlled runtime stages are different metrics.
- Firmware data partition image bytes, used/free filesystem and assets; compressed artifacts and partition capacity are different measures.
- Runtime H4 telemetry: heap by capability (overlapping pools must not be summed), low-water and largest block, MicroPython GC heap, task stack high-water units, measured at defined idle/workload/cleanup checkpoints. Compare like-for-like workload and diagnostic mode.
- Further validation of expected bootstrap fingerprinting, automated capture after successful builds, component-level deltas, Markdown/SVG trends and configurable regression warnings. No new external tools required initially. Never set missing values to zero.

## Budget policy

Reduction is an objective, not permission to remove functionality, safety, TLS, notices or assets without review. OTA image must fit the effective slot; provisional review triggers (not hard release thresholds): >=1% app-image growth versus previous comparable snapshot, >=32 KiB lost OTA margin, or total OTA headroom below 10%. Record explanations for meaningful increases or decreases; The capture collector checks overflow only; the separate read-only review command below flags all three provisional review triggers. No automatic CI or merge gate is installed. Measure diagnostic on/off overhead separately. No automatic footprint-driven optimization or release authorization.

## Host self-tests

Run `python tools/audit/test_footprint.py`. Covers byte accounting, hashes, missing required artifacts, series separation and canonical profile identity. Repository capture, reviewed-bootstrap detection, actual local build integration and hardware measurements still require validation. These tests are planned to be run locally; do not infer a pass from their presence.

## Budget review and export

Run `python tools/audit/footprint_review.py --metric app_bytes` (CSV) or `python tools/audit/footprint_review.py --format json`. The report checks absolute OTA headroom even for historical rows, compares deltas only within comparable target/profile series, flags >=1% app growth and >=32768 bytes lost margin, and exits 2 on overflow (even if a metric filter hides the row), 1 on invalid input. Other warnings do not fail the command. No snapshots are changed. Six synthetic unit tests executed in an isolated Linux host environment; actual Windows collector/capture and repository/target integration remain unvalidated. Test source and review source SHA-256 recorded in local queue follow-up. Run test_footprint_review.py on the PC when available. See ../LOCAL_VALIDATION.md for deferred tasks.

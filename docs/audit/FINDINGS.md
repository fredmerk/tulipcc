# Findings register

Initial hypotheses only; neither item is a confirmed defect.

| ID | Topic | Evidence | Status |
|---|---|---|---|
| ARCH-001 | Build-time modification of submodules | Upstream bootstrap patches mpy-cross Makefile; local developer reports ESP32 mpconfigport.h changes and backup file | Investigate exact patch provenance and reproducibility |
| PERF-001 | MicroPython scheduler queue depth | Developer's local diff changes MICROPY_SCHEDULER_DEPTH from 8 to 128 | Verify upstream patch; measure occupancy, overflow and callback latency |

For each finding add revision, file/function/line, reproduction, observed vs expected behavior, severity, confidence, impact, proposed fix and regression test. Assign severity only after evidence review. Track confirmed remediation in GitHub issues.

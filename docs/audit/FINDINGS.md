# Findings register

Build observations and open runtime questions.

| ID | Topic | Evidence | Status |
|---|---|---|---|
| ARCH-001 | Build-time modification of submodules | Upstream bootstrap patches mpy-cross Makefile; local developer reports ESP32 mpconfigport.h changes and backup file | Content provenance verified for both staged files and the untracked backup in [the Windows baseline](BUILD_BASELINE.md). Staging history unknown. Recheck on an independently prepared workspace. |
| PERF-001 | MicroPython scheduler queue depth | Developer's local diff changes MICROPY_SCHEDULER_DEPTH from 8 to 128 | Tulip header copy and depth 128 verified in [the Windows baseline](BUILD_BASELINE.md). Runtime impact and severity remain unknown. Measure occupancy, overflow and callback latency on TULIP4_R11. |
| BUILD-001 | AMY MIDI compilation diagnostic | AMY a3bd14b6, src/amy_midi.c:352 in parse_sysex, ring index modulo SYSEX_COPY_SLOTS. TULIP4_R11 GCC reports division by zero. See [build reproduction](BUILD_BASELINE.md). | Compiler diagnostic confirmed. A reachable zero divisor could interrupt MIDI processing. Reachability and defect severity unverified. Check target configuration and control flow before hardware validation. |

| LIC-001 | Conditional static TinyCC linkage | tulip/macos/Makefile adds libtcc.a when available; pinned COPYING LGPL 2.1 | Open: verify release linkage and source/relinking obligations; affected releases not cleared. |
| LIC-002 | MicroPython notice and exceptions | Tulip root notice 2013–2022 vs pinned upstream 2013–2024; upstream lists crypto-algorithms NONE | Open: review notices and actual file terms/inclusion. |
| LIC-003 | Gamma9001 audio provenance | AMY pinned manifest lists 155 samples in nine banks without explicit license/provenance fields; tulip/shared/tulip.mk links generated audio data | Open: obtain rights evidence or replace affected assets before release. No infringement established. |

For each finding add revision, file/function/line, reproduction, observed vs expected behavior, severity, confidence, impact, proposed fix and regression test. Assign severity only after evidence review. Track confirmed remediation in GitHub issues.

# Test plan — Tulip baseline and hardening

Status: proposed, not executed. Reference: [FINDINGS.md](FINDINGS.md), consolidated commit 438b8d6fc09fb922926651030dff55248b6971d7 (original 67 IDs; three follow-up IDs added below). Targets: native Windows x64 Desktop (D), TULIP4_R11 ESP32-S3 (E), source/build/document review (R). Host mocks (M) do not establish hardware behavior. All thresholds below are proposed engineering acceptance criteria, not measured results.

## Common protocol

- Record commit, recursive gitlinks and dirty diffs, compiler/tool versions, build flags, board revision, firmware hash, test seed, fixture hashes and instrumentation configuration. Use existing native Windows environment and separate debug builds. Review licenses before introducing tools or fixtures.
- Run baseline first, preserve failures, then rerun identical tests after fixes. Never suppress a diagnostic merely to pass. Use synthetic, self-created fixtures, dummy credentials and isolated temporary directories/network. No production service probing, irreversible eFuse changes, flash or destructive hardware operations without explicit authorization and verified recovery backup.
- Record PASS, FAIL, BLOCKED, NOT RUN or NOT APPLICABLE with reason, observed/expected results, logs and reproduction command. Keep raw logs under .idf/audit/results/ locally; redact secrets and personal paths before committing summaries. Missing instrumentation is BLOCKED, not PASS.
- For timing, use monotonic clocks, fixed workload and seed, warm-up, at least three runs; report sample count, p50/p95/p99/max and instrumentation overhead. Do not compare desktop timing directly with hardware. For memory, warm up caches, collect Python GC at defined checkpoints, measure live allocation counts and bytes, largest free block and low-water marks by capability; overlapping ESP32 heap capabilities must not be summed.
- All test IDs below are planned procedures, not existing executable tests. Codex should implement minimal isolated harnesses and document exact commands. No production fixes in audit branch.

## T-MEM — native memory

Preconditions: D debug build with reviewed ASan/UBSan-capable toolchain; E opt-in heap tracing/poisoning if available; synthetic images; allocator contract inspected. If native Windows sanitizers unavailable, document blocker and optionally use separately approved host configuration.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-MEM-01 | MEM-001 | D | Capture full and partial screenshots, including last scanline, 100 times; verify output dimensions and sanitizer report | Correct PNGs, zero invalid accesses or type-width UB |
| T-MEM-02 | MEM-002 | D/E | Warm up then capture 1000 screenshots; trace palette allocations and cleanup at checkpoints | No outstanding per-capture allocations or monotonic retained growth |
| T-MEM-03 | MEM-003 | D/E | Load valid, empty, truncated and malformed synthetic PNGs, simulate read errors | Controlled error, no invalid image use, no leaked buffers |
| T-MEM-04 | MEM-004, MEM-005 | D/M | Exercise first/last valid indices, exact-end ranges, negative and out-of-range values before narrowing | Valid ranges succeed; invalid ranges rejected without native access |
| T-MEM-05 | MEM-006, CODE-005 | D/M/E | Fail each relevant allocation in turn during display and MIDI initialization and send | Controlled failure, partial resources released, no null dereference |
| T-MEM-06 | MEM-007, MEM-008 | D/E | Repeat invalid MIDI element conversions and boundary lengths around supported API limit; track allocations | No leaked native buffers, no silent truncation, explicit rejection |

## T-MIDI — queues and callbacks

Preconditions: deterministic synthetic MIDI generator, virtual or loopback MIDI where available, trace producer/consumer contexts, sequence IDs and scheduler return values. Disconnect external sound equipment or mute output for stress tests.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-MIDI-01 | CODE-001, MIDI-002 | D/M/E | Send sequence-tagged messages through 10000 wraparound operations, then controlled bursts beyond capacity | No corrupted or duplicated messages; zero nominal loss; overload losses counted and documented, active notes recover |
| T-MIDI-02 | CODE-002, MIDI-004 | D/M | Exercise legal and malformed message lengths, including truncated note messages and oversized hook input | No out-of-bounds read; invalid messages rejected |
| T-MIDI-03 | CODE-003, AUD-006 | D/E | Saturate scheduler with bounded synthetic callbacks; trigger MIDI and audio overload notifications | Failed enqueue counted; pending work recovered or explicitly discarded according to policy |
| T-MIDI-04 | CODE-004 | D/E | Enqueue/dequeue/remove uniquely identifiable objects, force GC and inspect references | Removed slots no longer retain objects unless explicitly owned elsewhere |
| T-MIDI-05 | MIDI-001, BUILD-001 | R/D/M/E | Inspect actual SYSEX_COPY_SLOTS configuration and reachable paths; send back-to-back valid SysEx fixtures with delayed consumption | No reachable zero divisor; no silent overwrite or invalid ownership |
| T-MIDI-06 | MIDI-003, LIFE-007 | D/E | Register callbacks that remove themselves, raise exceptions or generate bounded bursts | Other callbacks continue under documented dispatch policy; bounded drain time |

## T-UI — display and touch

Preconditions: E actual GT911/display configuration; D mouse equivalent for logical tests only. Timestamp input publication, scheduler enqueue/start, LVGL processing, flush and physical response where measurable. Run idle, Python/GC load, MIDI bursts and audio playback.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-UI-01 | GFX-001, PERF-001 | D/E | At least 1000 input events per workload; record queue occupancy and latency | Proposed physical touch-to-display p95 <=50 ms under agreed nominal workload; no silent scheduler loss |
| T-UI-02 | GFX-002, GFX-003 | D/M/E | Exercise concurrent frame/input scheduling and rapid press/release pairs | No duplicate claims or lost accepted edges; explicit coalescing policy |
| T-UI-03 | GFX-004 | E | Measure LCD callback execution, scanline deadlines and cache/IRAM constraints | No missed nominal scanout deadlines; bounded callback work |
| T-UI-04 | GFX-005, GFX-006 | D/E | Alternate synthetic high-contrast frames, compare counters to actual VSYNC and inspect timeout paths | No unintended tearing in supported mode; timeout and FPS accounting accurate |

## T-AUDIO — AMY and FreeRTOS

Preconditions: inspect actual sample rate, block size, DMA depth, priorities, affinities and tick rate; calculate block budget from actual configuration. Record audio via approved loopback where available; distinguish software partial writes from measured hardware underruns.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-AUDIO-01 | AUD-001 | M/E | Inject semaphore, mutex and task creation failures in isolated debug startup | Safe startup failure, no invalid handles or orphan tasks |
| T-AUDIO-02 | AUD-002 | E | Measure worker completion and render lock wait during patch changes and polyphony; bounded stall injection only in recoverable harness | No indefinite hang; documented recovery and bounded nominal deadlines |
| T-AUDIO-03 | AUD-003 | M/E | Simulate I2S errors and partial transfers; monitor actual DMA/audio output | Errors counted, controlled recovery, zero nominal underruns |
| T-AUDIO-04 | AUD-004 | R/D/M | Verify I2S_32BIT path and exercise signed sample conversion with UBSan | No undefined behavior; correct sample conversion |
| T-AUDIO-05 | AUD-005 | E | Increase polyphony and concurrent UI/MIDI/network load to overload, then remove load | Nominal block deadlines met; overload observable and recovery without deadlock or reset |

## T-LIFE — Python application lifecycle

Preconditions: real MicroPython runtime on D/E, synthetic app with resource counters and injected callback failures; distinguish intentionally backgrounded apps from closed apps.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-LIFE-01 | LIFE-001, LIFE-004, LIFE-006 | D/E | 1000 launch/switch/close cycles; sample after warm-up and GC every 100 cycles | Screen/group/callback counts return to expected baseline; no cumulative native or Python live allocation growth |
| T-LIFE-02 | LIFE-002, EXC-001 | D/E | Inject failures at each activation/deactivation/quit stage | Cleanup completes; consistent registry and usable launcher |
| T-LIFE-03 | LIFE-003 | D/E | Create and clear at least 300 sequences in same module lifetime; test simultaneous sequences | No tag collision or exhaustion within supported concurrent limit; cleared tags reusable or explicit bounded failure |
| T-LIFE-04 | LIFE-005, EXC-003 | D/E | Duplicate names and failed module reload | Documented identity policy; previous usable state preserved or cleanly removed |
| T-LIFE-05 | EXC-002 | D/E | Close app before deferred activation, then advance scheduler | No stale callback accesses or reactivation |
| T-LIFE-06 | EXC-004, EXC-005, LIFE-008 | D/E | Inject import/cleanup errors, repeat unregister, remove arpeggiator from channel | Errors observable; teardown idempotent; correct channel state |

## T-SEC — network and updates

Preconditions: isolated authorized local test server, synthetic certificates and dummy credentials, mock OTA partitions first. No real update installation or power interruption on hardware until recovery plan explicitly approved.

| Test | Findings | Target | Procedure | Acceptance after fix |
|---|---|---|---|---|
| T-SEC-01 | SEC-001 | D/E | Compare trusted certificate, untrusted certificate, hostname mismatch and invalid validity period | Only correctly authenticated endpoint accepted; clock failure handled safely |
| T-SEC-02 | SEC-002 | R/M/E | Inspect effective boot configuration; test mock update with valid signed manifest, invalid signature, incorrect digest/length/status and incompatible version | Invalid update never activated; valid authorized update accepted under documented version policy |
| T-SEC-03 | SEC-003 | D/M | Extract synthetic valid and invalid-path archives into disposable directory; include entry-type and size violations | All writes confined to destination; invalid archive rejected and staging cleaned |
| T-SEC-04 | SEC-004, SEC-008 | M/E | Inject interruption at each update phase in mock storage; verify boot health-check order | Recoverable consistent firmware/system pair; rollback or documented recovery on failure |
| T-SEC-05 | SEC-005 | D/E | Local redirect chains, cross-origin and HTTPS downgrade cases with dummy headers | Bounded redirects and timeouts; no credential forwarding across unauthorized origins or insecure downgrade |
| T-SEC-06 | SEC-006, SEC-007 | D/E | Oversized, truncated and interrupted local responses | Bounded memory/storage; handles closed and partial files cleaned |
| T-SEC-07 | SEC-009 | R/E | Review service exposure, Wi-Fi storage, configuration and logs using dummy credentials | No unintended listening services or secret persistence/logging; explicit documented policy |

## T-LIC — license compliance

Preconditions: exact source revisions and artifact manifests; human review, no assumption that a license label is a grant for every asset.

| Test | Findings | Target | Procedure | Acceptance |
|---|---|---|---|---|
| T-LIC-01 | LIC-001 | R | Verify TinyCC linkage by target, exact terms and source/relinking obligations | Applicable obligations documented and fulfilled or affected artifact excluded with review |
| T-LIC-02 | LIC-002 | R | Compare pinned notices, exceptions, actual source/binary inclusion | Complete accurate notices and resolved terms |
| T-LIC-03 | LIC-003, ASSET-002, ASSET-003, ASSET-008, ASSET-011 | R | Trace recordings, presets, test media and generated data to exact origins | Rights evidence for each distributed item or approved replacement |
| T-LIC-04 | ASSET-004–007 | R | Compare exact font files and generated arrays to original releases and terms | Verified conversion/redistribution terms and notices |
| T-LIC-05 | ASSET-009, ASSET-010 | R | Trace graphics, photos and logos; verify candidate origins independently | Verified permissions and attribution |
| T-LIC-06 | All license findings | R/D | Run inventory checker; in disposable checkout stage synthetic unreviewed new/changed assets and gitlink changes; test release mode | Development check rejects unreviewed changes; release remains blocked until complete human clearance and actual release gate integration |

## T-BUILD — reproducibility and automated analysis

Preconditions: separate fresh checkout, existing approved Windows tools, no global changes. Preserve other upstream targets.

| Test | Findings | Target | Procedure | Acceptance |
|---|---|---|---|---|
| T-BUILD-01 | ARCH-001 | R/D/E | Prepare independent checkout; compare recursive pins and expected bootstrap patches; compile both targets | Both builds succeed; no unexplained source changes; record hashes, sizes and warnings |
| T-BUILD-02 | BUILD-001 | R/E | Reproduce warning and inspect actual macro/control flow | Diagnostic resolved by reviewed fix or documented proof of non-reachability; no suppression alone |
| T-BUILD-03 | Cross-cutting | D/R | Run syntax and license checks; reviewed Ruff, Cppcheck and Clang-Tidy against actual target compilation databases | Reports preserved; failures and unsupported flags explicit; findings triaged, no new unreviewed high-priority defects |
| T-BUILD-04 | Cross-cutting | D/E | Run existing tests, verify Desktop launch, then test candidate minimal checkout separately | Existing tests pass; no regression; dependency removal only after proof |

## System endurance and release readiness

After targeted tests, propose 100 controlled boots and 72-hour nominal soak with audio, periodic MIDI/UI activity and heap/stack/deadline monitoring. No unexpected resets, deadlocks, nominal audio underruns or cumulative resource loss. Hardware tests require explicit authorization. Record environmental conditions and stop on unsafe or unrecoverable behavior. A baseline failure is useful evidence, not permission to change production code.

## Execution order and deliverables

1. T-BUILD-03 and T-LIC-06 local checks; confirm CI results.
2. P0: T-MEM-01, T-SEC-01/02 (source and mock first).
3. Remaining desktop/mocked regressions; establish actual hardware instrumentation.
4. Authorized E measurements and endurance; license evidence work in parallel.
5. Produce docs/audit/TEST_RESULTS.md with one row per test ID, status, target, revision, exact command, expected/observed, log reference and finding IDs. Keep raw logs local. Record baseline and post-fix results separately.

Do not close findings merely because a test plan exists. All original 67 register IDs are mapped above (ranges inclusive); linked IDs retain call-site coverage. Additional open audit work in FINDINGS.md remains open. Release requires separate license clearance, resolved critical findings and reviewed regression evidence.

## Follow-up architecture tests

| Test | Findings | Target | Procedure | Acceptance |
|---|---|---|---|---|
| T-BUILD-05 | ARCH-002 | M/E | Inject task creation failures and delayed initialization in isolated startup harness | Controlled failure and explicit readiness; no invalid task use |
| T-MEM-07 | MEM-009 | D/M | Verify calloc_caps returns zeroed storage and handles invalid size products | Correct zero initialization and controlled allocation failure |
| T-LIFE-07 | EXC-006 | D/M/E | Fill scheduler before a deferred callback becomes due, test publication and teardown | Explicit failure/retry policy, no silent loss or stale callback access |

T-MEM-05 also covers MP heap allocation in main.c:248 before gc_init. Verify ESP-IDF task stack argument units in T-BUILD-05. Total planned procedures: 47, covering 70 register IDs. No execution implied.

## M1-011A retained ESP32-S3 regression requirements

The Windows Python smoke suite was retired in M1-011A. The following checks
remain relevant while TULIP4_R11 uses the shared MicroPython APIs. This is a
cross-reference to the existing audit procedures and historical tests.
The original fixtures, arguments and assertions can be retrieved with
`git show fc0e9efb1d8b96b8887c86f84547861e97b6db79:tools/test_windows.py`.
The status of these ESP32-S3 regressions is NOT RUN. Adapt fixture dimensions,
storage paths and transport to the board's supported configuration.

| Retired Windows coverage | Existing audit procedure | Retained ESP32-S3 requirement |
| --- | --- | --- |
| `test_imports_and_exit_status`, `test_native_startup_failure_and_headless_shutdown`, `test_repeated_window_close` | T-BUILD-04, T-BUILD-05, T-LIFE-02/06 | Boot and import tulip, lvgl and amy. Verify exception reporting, supported exit/cleanup paths (an exit callback can still use AMY, and cleanup completes if it raises), safe startup failure, and repeated REPL and app recovery with no orphaned work or deadlock. Use board lifecycle and input mechanisms. Windows process exit codes, headless SDL, invalid WinMM device selection and WM_CLOSE are desktop-specific. |
| `test_runtime_c_api_removed`, `test_ulab_removed` | T-BUILD-04 | Confirm the removed runtime C installation/activation/query functions remain absent and `ulab` cannot be imported. |
| `test_musical_launcher` | T-LIFE-01/02, T-BUILD-04 | Check the expected board-specific launcher and retained examples. Open Voices, Juno-6 and Drums, verify active-app and registry state, then close and recover the launcher. |
| `test_native_defaults_and_python_midi_observer` | T-MIDI-01/06 | Check native default instruments (channel 1 patch 0 with six voices and channel 10 patch 384 with one voice when configured). Inject Note On/Off through the local MIDI API and verify exactly one ordered callback per accepted message. |
| `test_midi_binding_rejects_before_narrowing` | T-MEM-06, T-MIDI-02 | For `midi_out` and `midi_local`, reject elements -1, 256, non-integers and 65,536-byte/list inputs before narrowing. Accept valid short messages and verify no allocation leaks. |
| `test_midi_output` | T-MIDI-01/02 | Verify Note On/Off, CC, pitch bend, program change and clock on a supported hardware output using a receiver or loopback. Check order, payload and loss. |
| `test_sprite_bounds` | T-MEM-04 | Reject negative, out-of-range and narrowing/wraparound sprite IDs, offsets, dimensions and active-sprite changes that violate the API. Check exact-end zero-length access, last-byte reads/writes, compositor/collision behavior at highest valid index, and no aliasing or corruption from wide coordinates or IDs. |
| `test_sprite_png_bounds` | T-MEM-03/04 | Load a one-pixel PNG from bytes and a file into the last valid sprite byte. Reject invalid, oversized or out-of-range images and preserve prior pixel data after failure. |
| `test_background_and_text_bounds` | T-MEM-04, T-UI-04 | Verify background bitmap round trips, full-screen byte count, transparent and edge blits. Reject short data, malformed PNG, wide/invalid coordinates and scroll lines, and oversized text before narrowing. Verify text framebuffer read/write. |
| `test_screenshots` | T-MEM-01/02 | Repeat PNG captures, check dimensions and signature, reject incorrect argument counts and invalid destination paths, and safely clip a capture starting at the final visible pixel. Check cleanup and allocator behavior. |
| `tools/test_windows_audio.py` | T-AUDIO-02/05 | Preserve sustained render-clock progress, sample gaps and recovery under nominal audio load. Use an appropriate on-board monotonic clock and measure actual hardware deadlines. |

The retired `test_native_midi_without_vm` is covered by the current native
Windows scripted MIDI smoke case. ESP32-S3 builds alone do not execute the
regressions above. Record future results against the existing audit IDs in
TEST_RESULTS.md. ROADMAP.md remains the active engineering plan.

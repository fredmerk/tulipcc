# Findings register — consolidated 2026-12-06

Scope: selected source reviews and Windows build baseline, not a complete audit. All findings remain open unless explicitly linked to another finding. Priorities are provisional investigation/remediation priorities, not validated severity or exploitability. P0 = investigate first (potential critical memory/security impact); P1 = high; P2 = medium; Investigate = insufficient evidence; Release gate = unresolved redistribution evidence. Linked entries retain their original IDs for traceability and are not separate remediation work items. Source evidence is not runtime reproduction. No production changes authorized by this register.

Source revision: audit-baseline c6fee76b30437afa77ad3fe5d9e102aba432f37d; AMY a3bd14b6c6594ac01ee075e30e07c511bb89c471. Source reports retain original line references. Counts: 70 IDs; {"Investigate":3,"P1":33,"Release gate":13,"P2":16,"Linked":2,"P0":3}.

| ID | Priority | Evidence / topic | Validation / remaining work | Source |
|---|---|---|---|---|
| ARCH-001 | Investigate | Build-time modification of submodules — Upstream bootstrap patches mpy-cross Makefile; local developer reports ESP32 mpconfigport.h changes and backup file | Content provenance verified for both staged files and the untracked backup in [the Windows baseline](BUILD_BASELINE.md). Staging history unknown. Recheck on an independently prepared workspace. | [Report](FINDINGS.md) |
| ASSET-002 | Release gate | AMY sounds/HS-TR-808-Drums.sf2, partial_sources, wavetables, sleepwalk media — Repository presence; exact generated outputs and runtime inclusion pending | Unknown; trace generators and source recordings | [Report](ASSET_AUDIT.md) |
| ASSET-003 | Release gate | AMY presets and Tulip shared/py/patches.py — Patch names and drum mapping confirmed; parameter data provenance pending | Distinguish original parameter sets, copied banks and recordings | [Report](ASSET_AUDIT.md) |
| ASSET-004 | Release gate | LVGL scripts/built_in_font/Montserrat-Medium.ttf and FontAwesome5-Solid+Brands+Regular.woff — lv_font_montserrat_36.c generation comment explicitly combines both; ESP32 retained object report | Expected OFL 1.1 font terms; exact version, notices and conversion conditions pending | [Report](ASSET_AUDIT.md) |
| ASSET-005 | Release gate | LVGL scripts/built_in_font/SimSun.woff — Source repository; binary inclusion unverified | High priority: commonly proprietary family; exact file rights unknown | [Report](ASSET_AUDIT.md) |
| ASSET-006 | Release gate | LVGL DejaVuSans.ttf, unscii-8.ttf; other compiled font arrays — Source presence; exact variants and generated mappings pending | Verify variant-specific terms | [Report](ASSET_AUDIT.md) |
| ASSET-007 | Release gate | assets/fonts Inter v11/v12 and Font Awesome TTF/WOFF/WOFF2 — Website/source assets; packaging pending | Expected OFL font terms; exact notices pending | [Report](ASSET_AUDIT.md) |
| ASSET-008 | Release gate | tulip/fs/tulip/ex/{bcla3,vlng3,vlsa3}.wav; amyboard equivalents and Methodical.MID — fs_create.py includes WAV and MID in system image | Recording and composition provenance unknown | [Report](ASSET_AUDIT.md) |
| ASSET-009 | Release gate | tulip/fs/tulip/ex/bunny_bounce/pix, planet_boing/pix, ex/g, im/tiny_town — fs_create.py includes PNG; inspected bunny_bounce.py and planet_boing.py load sprites and have no explicit credit lines | Identify artists and licenses; do not infer source from filenames | [Report](ASSET_AUDIT.md) |
| ASSET-010 | Release gate | assets/img, docs/pics, docs/amyboard/img, third-party logos — Source/website presence; runtime inclusion unverified | Photos, screenshots, diagrams and trademark permissions need separate review | [Report](ASSET_AUDIT.md) |
| ASSET-011 | Release gate | AMY tests/ref WAVs and experiment media — Repository/test scope; release inclusion unverified | Trace generated references and any third-party source material | [Report](ASSET_AUDIT.md) |
| AUD-001 | P1 | i2s.c:458-463 semaphore and task creation results not checked locally; amy.c:159-161 mutex creation unchecked | High conditional: failed initialization under memory pressure; inject failures and verify startup recovery. | [Report](CODE_AUDIT.md) |
| AUD-002 | P1 | i2s.c:312 waits indefinitely for worker completion; amy.c:160 mutex wait indefinite | High investigation: stalled worker or long lock owner can block audio; trace lock ordering, patch load duration and watchdog recovery. | [Report](CODE_AUDIT.md) |
| AUD-003 | P1 | i2s.c:336-344,533-541 I2S calls ignore esp_err_t, check byte counts and print from audio path | Medium/high: incomplete error recovery, logging jitter; inject driver errors and count partial transfers. Byte count is not hardware underrun measurement. | [Report](CODE_AUDIT.md) |
| AUD-004 | P2 | i2s.c:533 signed int32_t left shift of potentially negative sample in I2S_32BIT path | Medium conditional: undefined behavior under C language rules; verify target macro and UBSan host equivalent. | [Report](CODE_AUDIT.md) |
| AUD-005 | P2 | i2s.c:419-431 overload yield when busy >= block budget and blocked <150 us | Medium investigation: tick delay may exceed block budget; measure overload recovery, DMA depth, actual tick rate and starvation. Existing mitigation is intentional, not proven defect. | [Report](CODE_AUDIT.md) |
| AUD-006 | Linked | Tulip amy_connector.c:65-67 overload notification ignores scheduler return | Track under CODE-003; retain specific call-site coverage. Medium: UI notification may be lost; separate from engine recovery; overlaps CODE-003. | [Report](CODE_AUDIT.md) |
| BUILD-001 | P1 | AMY MIDI compilation diagnostic — AMY a3bd14b6, src/amy_midi.c:352 in parse_sysex, ring index modulo SYSEX_COPY_SLOTS. TULIP4_R11 GCC reports division by zero. See [build reproduction](BUILD_BASELINE.md). | Compiler diagnostic confirmed. A reachable zero divisor could interrupt MIDI processing. Reachability and defect severity unverified. Check target configuration and control flow before hardware validation. | [Report](FINDINGS.md) |
| CODE-001 | P1 | shared/modtulip.c:277-283 advances MIDI head before copying; shared/amy_connector.c:246-250 producer also advances head on overflow | High: possible concurrent overwrite/race. Trace producers, locks and core contexts; stress wraparound with sequence-tagged messages. | [Report](CODE_AUDIT.md) |
| CODE-002 | P1 | shared/amy_connector.c:57,239-245 copies at most MAX_MIDI_BYTES_PER_MESSAGE but stores original length into uint8_t; modtulip.c:282-283 reads stored length | High: potential out-of-bounds read if oversized non-SysEx message reaches hook. Trace caller bounds and test boundary lengths on host. | [Report](CODE_AUDIT.md) |
| CODE-003 | P1 | shared/amy_connector.c:67,237,254 ignores mp_sched_schedule result | Medium: dropped notification on scheduler saturation. Measure queue full events and callback recovery; distinguish notification loss from MIDI data loss. | [Report](CODE_AUDIT.md) |
| CODE-004 | P2 | shared/py/tulip_queue.py:59-65 get advances head without clearing slot; deletion also leaves stale references | Medium: bounded object retention, not unbounded leak. Test object lifetime, wraparound and remove behavior. | [Report](CODE_AUDIT.md) |
| CODE-005 | Linked | shared/amy_connector.c:538-539, shared/modtulip.c:314-318,337-341, shared/display.c:1166 onward | Track under MEM-006; retain specific call-site coverage. Medium pending allocator contract: local allocation checks absent at selected sites. Trace malloc_caps/calloc_caps and inject allocation failures. | [Report](CODE_AUDIT.md) |
| EXC-001 | P1 | ui.py:245-274 sets active before activation completes, no local rollback. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| EXC-002 | P1 | deferred activation at 274 lacks local lifetime guard; inspect defer implementation. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| EXC-003 | P2 | tulip.py:344-355 removes module before import, no rollback. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| EXC-004 | P2 | tulip.py:358-365 bare except masks failures. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| EXC-005 | P2 | midi.py:290-291 set.remove raises for missing callback. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| GFX-001 | P1 | modtulip.c:1190-1252 LVGL runs via MP scheduler; comments document historical saturation | High: variable GUI latency under Python load; measure enqueue-to-run, render duration and GC correlation. | [Report](CODE_AUDIT.md) |
| GFX-002 | P1 | modtulip.c:1205-1210 volatile check/set without atomic claim | High conditional: concurrent VSYNC/touch producers can duplicate claims; trace cores and critical sections. | [Report](CODE_AUDIT.md) |
| GFX-003 | P1 | modtulip.c:1255-1259 ignores scheduling result despite must-never-drop comment; ui.c single pending down latch, display.c:1043-1073 consumes it | High conditional: lost Python edge callbacks or coalesced rapid taps; stress test with scheduler saturation and multiple taps. LVGL latch is separate from Python callbacks. | [Report](CODE_AUDIT.md) |
| GFX-004 | P1 | display.c:183-203,233-285 and esp32s3_display.c LCD callbacks | High investigation: per-line composition and per-frame scrolling in LCD callback contexts; measure worst-case execution, deadlines and IRAM/cache safety, not just averages. | [Report](CODE_AUDIT.md) |
| GFX-005 | P2 | display.c:1016-1027 writes background concurrently scanned by bounce callback | Medium: potential tearing; confirm ownership and synchronization elsewhere before asserting race. | [Report](CODE_AUDIT.md) |
| GFX-006 | P2 | esp32s3_display.c:197-221 ignores notification timeout result; display.c:230-231,284-285 updates shared counters | Medium: FPS and utilization may be inaccurate; count actual VSYNC and snapshot counters safely. | [Report](CODE_AUDIT.md) |
| LIC-001 | Release gate | Conditional static TinyCC linkage — tulip/macos/Makefile adds libtcc.a when available; pinned COPYING LGPL 2.1 | Open: verify release linkage and source/relinking obligations; affected releases not cleared. | [Report](FINDINGS.md) |
| LIC-002 | Release gate | MicroPython notice and exceptions — Tulip root notice 2013–2022 vs pinned upstream 2013–2024; upstream lists crypto-algorithms NONE | Open: review notices and actual file terms/inclusion. | [Report](FINDINGS.md) |
| LIC-003 | Release gate | Gamma9001 audio provenance — AMY pinned manifest lists 155 samples in nine banks without explicit license/provenance fields; tulip/shared/tulip.mk links generated audio data | Open: obtain rights evidence or replace affected assets before release. No infringement established. | [Report](FINDINGS.md) |
| LIFE-001 | P1 | ui.py:94-95,118 creates screen and keyboard group; 188-213 and 285-290 delete children but not explicitly screen/group | High conditional native resource retention; inspect LVGL binding ownership/finalizers and keypad detachment, count native objects across cycles. | [Report](CODE_AUDIT.md) |
| LIFE-002 | P1 | ui.py:188-213 invokes deactivate and quit callbacks before cleanup without finally | High: callback exception aborts subsequent cleanup; inject exceptions at each stage. | [Report](CODE_AUDIT.md) |
| LIFE-003 | P1 | sequencer.py:116-129 monotonic SEQUENCE_TAG; 169-172 clear removes events but does not recycle tag; comment explicitly documents 256 default limit | High: finite tag exhaustion with repeated sequence construction in same module lifetime; verify actual config and AMY out-of-range behavior; test 300+ creations and independent sequences. | [Report](CODE_AUDIT.md) |
| LIFE-004 | P1 | midi.py:284-314 global callback set; juno6.py:642-643 unregisters on quit, 663 registers | High conditional: failed/missing teardown retains callback and referenced state; test callback counts and exceptions. | [Report](CODE_AUDIT.md) |
| LIFE-005 | P2 | ui.py:121 registry keyed by name, 209 deletes by name; tulip.py:344-355 reload removes sys.modules entry only | Medium: duplicate names and retained module/global references; trace launcher and import ownership before claiming leak. | [Report](CODE_AUDIT.md) |
| LIFE-006 | P2 | ui.py:212 gc.collect before repl_screen.present | Medium: synchronous GC may delay UI and cannot reclaim still-rooted/native resources; measure duration and heap after quiescence. | [Report](CODE_AUDIT.md) |
| LIFE-007 | P1 | midi.py:308-314 drains until empty and invokes callbacks without local exception isolation | Medium: sustained producer or failing callback can delay scheduler and other consumers; test burst load and callback failure. | [Report](CODE_AUDIT.md) |
| LIFE-008 | P2 | midi.py:70-73 sets self.arpeggiator_per_channel.synth = None rather than indexed entry | Medium: apparent attribute assignment on mapping; verify mapping type and exercise removal. | [Report](CODE_AUDIT.md) |
| MEM-001 | P0 | display.c:656-659 uint32_t outsize passed as size_t* to lodepng_encode | Critical candidate on Windows x64: 8-byte output through 4-byte object; verify signature and test screenshot with ASan; use correct size_t and check write_file conversion. | [Report](CODE_AUDIT.md) |
| MEM-002 | P1 | display.c:622-631 initializes LodePNGState and adds palettes; 658-667 no state cleanup | High: likely per-screenshot palette allocation retention; verify vendored LodePNG implementation and heap trace. | [Report](CODE_AUDIT.md) |
| MEM-003 | P1 | modtulip.c:1017-1042,1335-1360 logs PNG decode error but proceeds to image use; file allocation/read unchecked locally | High: invalid image/dimensions, allocation failure; verify decoder contract and test malformed/truncated PNG, allocation failure, file errors. | [Report](CODE_AUDIT.md) |
| MEM-004 | P1 | modtulip.c:1059 onward indexes scrolling arrays with unchecked converted line_no; display.c:1191-1194 allocates V_RES elements | High: out-of-bounds write for invalid input; validate signed input before narrowing and indexing. | [Report](CODE_AUDIT.md) |
| MEM-005 | P1 | modtulip.c:1376-1378 creates bytes from sprite_ram+mem_pos with unchecked length | High: out-of-bounds read; validate against SPRITE_RAM_BYTES with overflow-safe subtraction. | [Report](CODE_AUDIT.md) |
| MEM-006 | P1 | display.c:1166-1196 allocates 21 buffers then calls resets; amy_connector.c:539 external_map allocation then writes | High conditional: allocator failure contract unresolved; check wrappers, fail safely and unwind partial initialization. Persistent boot allocations are not inherently leaks. | [Report](CODE_AUDIT.md) |
| MEM-007 | P1 | modtulip.c:314-319,337-342 allocates native MIDI buffer then mp_obj_get_int can raise before free_caps | High conditional: exception bypasses native cleanup; verify allocator and MicroPython exception semantics, test invalid list elements repeatedly. | [Report](CODE_AUDIT.md) |
| MEM-008 | P2 | modtulip.c:303-342 size_t lengths narrowed to uint16_t at send boundary and loop | Medium: silent truncation and oversized allocation; validate API limits and element ranges before conversion. | [Report](CODE_AUDIT.md) |
| MIDI-001 | P1 | single SysEx buffer can overwrite unread message; verify producer contexts and consumer synchronization. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| MIDI-002 | P1 | overflow drops oldest silently; add counters and assess note-off recovery. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| MIDI-003 | P2 | midi.py:311-312 iterates mutable callback set; test callback self-removal. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| MIDI-004 | P2 | midi.py:238-262 permits two-byte note-on with None velocity; verify parser reachability. | Follow-up source observation; targeted regression required. | [Report](CODE_AUDIT.md) |
| PERF-001 | Investigate | MicroPython scheduler queue depth — Developer's local diff changes MICROPY_SCHEDULER_DEPTH from 8 to 128 | Tulip header copy and depth 128 verified in [the Windows baseline](BUILD_BASELINE.md). Runtime impact and severity remain unknown. Measure occupancy, overflow and callback latency on TULIP4_R11. | [Report](FINDINGS.md) |
| SEC-001 | P0 | shared/py/tuliprequests.py:122-123 TLS CERT_NONE | Critical investigation: unauthenticated HTTPS on ESP32, including update downloads. Require trusted CA and hostname verification, test invalid certificates and clock handling. Windows win_http.c:58-72 uses WinHTTP secure flag without explicit certificate bypass. | [Report](SECURITY_AUDIT.md) |
| SEC-002 | P0 | shared/py/tulip.py:297-311 streams firmware to OTA then sets boot; no explicit status, authenticated digest, signature or expected length check in this function | Critical conditional: verify ESP-IDF secure boot, image validation and rollback configuration; signed update manifest and bounded verified download. Do not infer arbitrary firmware execution without checking boot protections. | [Report](SECURITY_AUDIT.md) |
| SEC-003 | P1 | shared/py/world.py:133-143 downloads and extracts TAR; tulip.py:489-517 uses archive paths directly | High: extraction not confined to destination; validate normalized paths, entry types, quotas and overwrite policy, stage extraction. Test in isolated temporary directory. | [Report](SECURITY_AUDIT.md) |
| SEC-004 | P1 | tulip.py:278-319 writes system partition directly and continues after exceptions | High: interrupted or incompatible system update; design recovery and firmware/system compatibility checks. | [Report](SECURITY_AUDIT.md) |
| SEC-005 | P1 | tuliprequests.py:173-195 recursive redirects reuse headers, omit timeout argument | High: enforce redirect limit, HTTPS policy and origin-sensitive credentials. | [Report](SECURITY_AUDIT.md) |
| SEC-006 | P1 | win_http.c:94-112 grows response buffer without explicit bound; world.py:133-134 saves response without explicit quota | High: memory/storage exhaustion; bound sizes and verify expected lengths. | [Report](SECURITY_AUDIT.md) |
| SEC-007 | P2 | tuliprequests.py:186-188 only catches OSError; tulip.py:297-315 lacks explicit response close/finally | Medium: cleanup on parser/transfer errors; test malformed responses and interrupted downloads. | [Report](SECURITY_AUDIT.md) |
| SEC-008 | P2 | shared/py/_boot.py:43 marks app valid | Medium: establish ordering relative to audio, filesystem and UI readiness; verify rollback configuration and failure recovery. | [Report](SECURITY_AUDIT.md) |
| SEC-009 | Investigate | esp32s3/network_wlan.c:241 WIFI_STORAGE_RAM | Investigation: positive driver credential storage policy; inspect user configuration, provisioning, logging, NVS encryption and active services. | [Report](SECURITY_AUDIT.md) |

| ARCH-002 | P1 | esp32s3/main.c:380-440 starts tasks with fixed delays, without local creation result checks | Inject startup failures and verify readiness / cleanup. | [Report](ARCHITECTURE_AUDIT.md) |
| MEM-009 | P1 | shared/polyfills.c:113-120 Desktop calloc_caps returns malloc(size*count) | Verify zero initialization contract, overflow and actual callers; host regression. | [Report](ARCHITECTURE_AUDIT.md) |
| EXC-006 | P1 | shared/tsequencer.c:20-25 clears deferred slot regardless of scheduler return | Saturate scheduler in harness; verify delivery or explicit failure and safe publication. | [Report](ARCHITECTURE_AUDIT.md) |

## Shared validation campaigns

| Campaign | Coverage | Acceptance proposal |
|---|---|---|
| T-MEM | MEM, CODE-002, CODE-005 | Host sanitizer and malformed-input tests; no invalid access; allocation failure cleanup; repeated screenshot heap baseline |
| T-MIDI | CODE-001–004, MIDI, BUILD-001, AUD-006, LIFE-007 | Sequence-tagged wraparound and saturation, SysEx ownership, callback failures, valid message lengths, explicit loss counters and recovery |
| T-UI | GFX, PERF-001 | Measure touch-to-display p50/p95/p99/max, queue occupancy and losses, real VSYNC, audio continuity; proposed p95 <=50 ms |
| T-AUDIO | AUD | Verify actual build macros, task affinities, render/lock timing, I2S failures, overload and DMA underruns; no nominal underruns |
| T-LIFE | LIFE, EXC | 1000 lifecycle cycles, 300+ sequence creations, exceptions, late callbacks, idempotent close, no cumulative resource loss |
| T-SEC | SEC | Isolated authorized tests: invalid TLS certificates, rejected unauthenticated updates, bounded downloads, safe archive paths, interrupted update recovery; inspect effective boot config without eFuse changes |
| T-LIC | LIC, ASSET | Exact provenance, terms, notices and source/binary obligations; no unresolved distributed material |
| T-BUILD | ARCH, BUILD | Independent clean Windows and ESP32 builds, verify patch provenance, warning reachability and dependency inclusion |

## Q1-A08 sprite bounds integration

The review patch on main at `829068ed` takes the sprite-specific changes
from `quality/error-handling` at `df47e218`. The compositor and C loader
bounds come from `27188e5a` and `16cdef98`. The Python sprite checks use
`15e35c70` and the sprite portions of `90317637`. Sprite PNG loading uses
the file-read helper from `7796b6a8` and the checked decode from
`90317637`. The descriptor writes precede the active-count update, as
in `df47e218`, which also supplied the sprite bounds regression.

The integration builds use the dirty main worktree at
`829068ed1b0cd1db58364e163cfe18ed8225a8fd` with repository version
`0.0.0-dev`. Windows targets `windows-x86_64`. Standard Windows Debug
passed `test_sprite_bounds` and `test_sprite_png_bounds`. The PNG
test verified loading from bytes and a file at the end of sprite RAM,
and rejection of malformed data, oversized images and invalid offsets.

Native Windows Debug passed the LVGL pointer and held-note shutdown
smoke test. The native entry and SDL/display prerequisites still omit
MicroPython runtime and generated VM headers. ESP32-S3 `TULIP4_R11`
built with ESP-IDF 5.4.1 as `tulip-windows-baseline-25-g829068ed-dirty`.
The application image is 3,168,384 bytes with 567,168 bytes free in the
smallest app partition. Validation was build-only on ESP32-S3.
`git diff --check` passed. Build and test logs are in
`.idf/q1-a08-integration/`.

Descriptor concurrency remains open. Standard Windows can update
descriptors on the Python thread while SDL draws. On ESP32-S3 the LCD
callback can read descriptors while the VM updates them. The compositor
validates its captured offsets and dimensions, but the fields and active
count still lack synchronization. Mixed descriptors can affect rendering
and the code does not establish race freedom under the C memory model.
Hardware validation still needs a `TULIP4_R11` scanout stress run with
repeated sprite registration and movement, including the right edge,
and bounce-callback timing under representative display and audio load.
Deferral is acceptable for native Windows. SDL still calls the shared
compositor on the main thread, and the native runtime has no concurrent
sprite descriptor writer. The finding remains open for the VM and firmware paths.

## Q1 error-handling integration

Reviewed `quality/error-handling` at `df47e218a4e286591391237110fcb01c4715ebd4`
against `main` at `8704fa947c102f6a6fce8169e90c8bcf2aa44f9c`. The source
audit and its revision history are under `docs/quality/` at the source SHA.
The verified local archive `.idf/q1-integration/quality-error-handling.bundle`
preserves the source commits and requires their shared base `f63664fa`.
The decisions below apply to the M1-009 source layout.

| Findings | Disposition |
|---|---|
| Q1-A01, Q1-A02, Q1-A05 | Integrated the WinMM and audio wait failures and Juno oscillator-map guard. A failed WinMM input worker reports input loss so the normal note-release path can run. On an audio wait failure the control thread requests shutdown and keeps AMY alive until the UI and any VM have quiesced. |
| Q1-A03, Q1-A07, Q1-A11, SEC-006 | Integrated console EOF on failed wait and original WinHTTP error reporting and handle cleanup. These paths still serve Windows standard during migration. Native console attachment remains in `win_console.c`. The HTTP response-size policy remains open. |
| CODE-001, MEM-007, MEM-008 | Serialized the MicroPython short-message observer ring on threaded ports and validated MIDI payloads before narrowing. The M1-009 native MIDI bridge and WinMM queues remain independent of the VM. |
| Q1-A08, MEM-005, sprite portion of Q1-A10/MEM-003 | Already integrated on `main`, including sprite registration ordering, the compositor bounds, raw and PNG sprite loads, and the widened rectangle calculation. The outstanding descriptor race is described above. |
| Q1-A09, Q1-A10, Q1-A13, MEM-003, MEM-004 | Integrated background bitmap, blit and scroll guards, background PNG decoding through the existing checked decoder, and text framebuffer bounds. Preserved destination clipping for non-alpha blits. |
| MEM-006, Q1-A14, Q1-A15 | Integrated bounded CV maps and channel checks. Mapping bytes use atomic accesses where shared with render hooks. The source's VCV startup correction also removes the fallible SysEx assembly allocation. AMYboard, web and VCV variants were reviewed in source. |
| GFX-002, EXC-006 | Integrated atomic claims for the VM display scheduler's pending words and retry of deferred calls when the scheduler is full. Native LVGL retains its direct delivery path. |
| Q1-A12 | Integrated deferred-slot publication. Native Windows omits `tsequencer.c` and never installs AMY's Python sequencer hook, so the periodic callback race is outside that runtime. The standard Windows and firmware VM paths still have removal and shutdown lifetime races. The patch in `dc486fe8` can overwrite a retired callback root and pair a new callback with an old period, so it remains deferred. |

- Q1-A04 Windows audio backend failures now return through Tulip shutdown with exit status 1. The Windows build applies `win_miniaudio.patch` to a generated copy of the exact pinned AMY source. Buffer, context, device and worker startup failures unwind acquired resources. Tulip then stops AMY and cleans up MIDI and display before returning. AMY core initialization remains open. Its void startup API ignores a failed `global_init()`, and the core has no general partial-initialization cleanup contract.
- Q1-A06 retains the module's terminal corruption state.
- The Python scheduler can still drop touch, keyboard and MIDI notifications under saturation. SysEx observers still share a single receive buffer. The CV input override still publishes its value and enable flag separately. The non-Windows desktop display allocation failure, ESP32 display-task readiness wait, and blocking I2C in the ESP32 CV render hook remain open.
- The source's broader Python-layer findings belong to bindings and applications scheduled for removal. Pinned AMY defects and the native MIDI CC double dispatch remain recorded in the source audit and roadmap.

Both Windows Debug builds passed using `Build-Desktop.ps1` with workspace GCC
15.2.0. They report VERSION `0.0.0-dev`, revision
`8704fa947c102f6a6fce8169e90c8bcf2aa44f9c`, `dirty=true` and target
`windows-x86_64`. The WinMM queue regression, injected worker wait failure,
module lifecycle and canary tests, and build-identity test passed.
The final Windows smoke run passed 19 tests with device access. It skipped
the opt-in physical MIDI output test. The sandboxed run could not open the
playback device.

`Build-Tulip.ps1` built ESP32-S3 `TULIP4_R11` with ESP-IDF 5.4.1 and
project version `tulip-windows-baseline-26-g8704fa94-dirty`. The image is
3,169,136 bytes and leaves 566,416 bytes (15%) in the smallest app partition.
ESP32-S3 validation was build-only. `git diff --check` passed. Logs and the source archive are under
`.idf/q1-integration/`.

The residual review rebuilt both Windows Debug targets at the same version,
revision and dirty state. All four focused startup and shutdown smoke tests
passed. A separate sandboxed playback-open failure also reached LVGL teardown
and returned status 1. Logs are under `.idf/q1-residual/`.
`quality/error-handling` can be retired after human review of the integration.
The verified source archive preserves its history, and the outstanding findings
above remain tracked in this register.

## Q1-002 simplification integration

Reviewed the six commits in `df47e218..origin/quality/simplification` at
`2eea2a17f9cd267fc1b2abd4096304f7f5401f43`. The verified local bundle
`.idf/q1-002/quality-simplification.bundle` preserves those commits and the
original audit, results and validation checklist. It requires base `93b839b7`.

| Source | Decision |
|---|---|
| A-01 `8ba24284` | Shared the ESP32/VCV synth lookup and AMYboard DAC write. Preserved atomic CV map reads, the oscillator bounds check, and the existing DAC channel and conversion behavior. |
| A-02 `4a79fd38` | Named background pixel addressing and removed dead branches and the unreferenced palette helper. Retained the background bounds and blit clipping. |
| A-03 `2e89f8b3` | Shared the bytes and list input handling for the two Python MIDI send bindings. Retained length and byte validation and buffer cleanup on conversion errors. |
| A-04 `916d3600` | Used one interlocked audio-status reader at all four current Windows call sites. Startup and shutdown continue through the Q1 error-handling paths. |
| A-05 `4b8042fe` | Already covered by the shared `bg_scroll_line()` check on all five bindings in `main`. |
| `2eea2a17` | Preserved in the source archive. The older checklist and proposed follow-ups remain historical evidence. The text and CV input bounds fixes identified there are already in the Q1 integration. |

Windows native and standard Debug builds passed with GCC 15.2.0. Both report
VERSION `0.0.0-dev`, revision `6747059bd2f9e0ef03b7cbf31126ba62b9d2e8a6`,
`dirty=true` and target `windows-x86_64`. Nine focused display, MIDI and audio
smoke tests passed with device access. ESP32-S3 `TULIP4_R11` built with ESP-IDF
5.4.1 as `tulip-windows-baseline-27-g6747059b-dirty`. The two existing
unknown Kconfig symbol warnings recurred. The changed AMYboard and VCV CV
routing blocks passed syntax-only compilation. Hardware CV and physical MIDI
were outside this validation. `git diff --check` passed.
Logs are under `.idf/q1-002/`. The source branch can be retired after human
review of this integration.

## Additional open audit work (not counted as defect IDs)

- [TARGET_DEPENDENCIES.md](TARGET_DEPENDENCIES.md): fresh minimal checkout validation, TinyUSB retained sections, large esp_app_desc data and Windows transitive runtime dependencies.
- [LICENSE_POLICY.md](LICENSE_POLICY.md): 439 main-tree assets and 85 recursive dependencies inventoried; nested and generated content checks, human review and actual release gate integration pending. The older 30/85 note in LICENSE_AUDIT.md is historical.
- Static runner: user reported 50 Python files parsed without errors on Windows at f4a56ba; not MicroPython runtime validation. External analyzers, sanitizers, CI results and license checker execution pending.
- Asset external provenance references require independent verification against exact files; no clearance inferred.
- Architecture map, effective bootloader settings, service exposure, dependency advisories, allocator contracts and runtime measurements remain incomplete.

## Remediation workflow

Validate P0 first, then P1; keep license clearance as a parallel release gate. Before fixing, record reproduction or source proof, affected target and acceptance test. Create separate focused issues/commits in stabilization branch; no automatic issue creation or production changes in audit branch. Close only with reviewed fix and test evidence, or documented false-positive rationale. Preserve upstream attribution.

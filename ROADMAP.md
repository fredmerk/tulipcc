# Modula roadmap

One product, one permanent main branch, short-lived task branches and reviewed integration. Preserve attribution, pins, notices and license obligations.

## Release contract and remaining work

TULIP4_R11 (ESP32-S3) is the product and real-time design reference. Native Windows x86-64 is a supported release target and the rapid development simulator. **Both require acceptance.** This roadmap owns scope and dependencies. GitHub issues specify execution. [GOVERNANCE-001](docs/GOVERNANCE_001_RESULTS.md) is the documentation review before further musical features.

Use standard C, existing bounded services and serialized ownership. Both native targets boot without embedded MicroPython or TinyCC. Host CPython remains build and test tooling. Instruments define musical policy and use the [public AMY boundary](docs/INSTRUMENTS.md). Keep driver waits, storage and unbounded work out of rendering.

**1.0.0 feature freeze, 29 December 2026.** [Decision](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191622460) for both targets. The [001–128 UI change](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8191731893) and [#35][audit-music] are accepted changes. Continue fixes, stabilization, qualification, installation, recovery, tests, documentation and packaging. Scope additions require owner approval.

**R11 qualification scope — owner decision, 2027-01-01.** External electrical, optical and absolute timing measurements are [low-priority P3 debt](docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation). They are optional and cannot block B3C, B4, B5, production activation review or release. This supersedes earlier measurement requirements in issues and reports. Record these quantities as unmeasured. Retain functional hardware checks, software deadlines and investigation of actual faults.

### R11-INSTALL-EXECUTION-001

[#13](https://github.com/fredmerk/tulipcc/issues/13) remains open. The
[private clean installation](docs/R11_RECOVERY_001.md#13-supervised-result-on-2027-01-01)
was accepted on one development unit. [Portable verification and clean
previews](docs/INSTALL.md#check-a-portable-kit-without-a-board) run offline.
[Read-only inspection](docs/R11_RECOVERY_001.md#execution-and-recovery) matched the development unit.
The [supervised update](docs/R11_RECOVERY_001.md#supervised-ota1-result)
on that unit confirmed OTA1 `887e35d73f74` and preserved VALID OTA0.
Fred [accepted the nominal path](https://github.com/fredmerk/tulipcc/issues/13#issuecomment-8280120636)
at main 1f20112c after play, stop, restart and recall of slot 127 with TRS
on channel 1. The unit-specific backup waiver gives no general data retention evidence.
Generic hardware installation, backed-up updates and recovery after
interruption or failed first boot still require qualification.

### 1.0.0 decision after OTA1

- Credit the known board's standalone install, return to Tulip and nominal
  update, NOJU play and the [RC2 results](docs/RELEASE_RC2_001_RESULTS.md)
  (Full 24/24 and timed sessions on both targets). Keep #40 accepted within
  its limits. Apply the [selection rule](docs/WINDOWS.md#validation-profiles)
  to the remaining evidence. No routine repeat of endurance or broad QA.
- Ask Fred to confirm supported Windows endpoints, R11 USB/TRS devices
  and representative upgrade and recovery configurations first. Retain
  existing requirements until any narrowing receives explicit review.
- Close functional B3C including the isolated short note review, then B4
  transport under load and B5 combined startup, faults and safe shutdown.
  Keep production audio gated. Reconcile preset failure, pending UI, bank
  isolation and combined-load evidence against the checklist on both targets.
  Qualify remaining supported Windows device transitions.
- Keep #13 open for generic installation, backed-up migration and physical
  recovery. Group outstanding hardware checks on a recoverable candidate
  where compatible. Keep interruption and failed first boot distinct.
- Verify reproducible final artifacts, compatibility and remaining evidence
  before human sign-off. Distribution stays suspended. Ask Fred which source
  and binary formats to ship before resolving package-specific gaps under
  #54 below. No format is dropped by this review.

### LICENSE-SIMPLIFY-001

[#54](https://github.com/fredmerk/tulipcc/issues/54) consolidates the
[license policy](docs/audit/LICENSE_POLICY.md) and [source options](docs/LICENSE_SOURCE_SIMPLIFY_001.md#minimal-source-option).
Use the current policy for the historical milestones below. Reuse unchanged
evidence within its recorded limits. Windows #50 covers one private ZIP.
R11 #52 removed the disputed object and still needs its own review.
All 19 parent assets remain pending. Keep distribution suspended until
rights, composition and acceptance are established for both source formats
and both binaries at one version and commit, followed by Fred's explicit
permission. A populated AMY checkout has a separate scope.

### LICENSE-FINAL-REVIEW-001

[#49](https://github.com/fredmerk/tulipcc/issues/49) records the [decision by scope](docs/LICENSE_FINAL_REVIEW_001.md).
The Windows review that followed is recorded in [#50](https://github.com/fredmerk/tulipcc/issues/50#issuecomment-8266186582).

### LICENSE-RUNTIME-001 (accepted)

[#48](https://github.com/fredmerk/tulipcc/issues/48) follows accepted
#47. Review the [report](docs/LICENSE_RUNTIME_001.md) and [linked runtime evidence](docs/audit/LICENSE_RUNTIME_001.csv),
including startup, mixed import archives and newlib file notices.
Keep sources and both native distributions on hold.

### LICENSE-LVGL-001 (accepted)

[#47](https://github.com/fredmerk/tulipcc/issues/47) ([results](docs/LICENSE_LVGL_001.md)) isolates offline font
generation, replaces the undocumented newline and retires two unused
conversions. Keep the minimal Unscii fallback. Fred accepted the tables,
render and documented provenance. All distributions remain on hold.

### RELEASE-LICENSE-003 (accepted documentary baseline)

[Results and distribution decisions](docs/RELEASE_LICENSE_003.md)

[#46](https://github.com/fredmerk/tulipcc/issues/46) follows accepted
#45. Preserve the validated Windows bitmaps, the HAL MIT attribution,
the documented Iowa piano lineage and mathematical generator evidence
within their original scope. [All 24 pending resources](docs/audit/RELEASE_LICENSE_003.csv)
remain present. Review the native runtime evidence and retained source
rights separately. Keep all three distributions suspended. No change
to the installation or recovery work.

### RELEASE-LICENSE-002

[#45](https://github.com/fredmerk/tulipcc/issues/45) extends accepted
#44. See the [comparison and rights review](docs/RELEASE_LICENSE_002.md).
24 source assets remain pending after 54 retirements. Review the historical site cleanup, Windows text substitutions,
LVGL and Xtensa license evidence and the exact private archives. Keep
source and both binary releases on hold until outstanding rights and
human archive review are complete. Preserve AMY, NOJU and the freeze.

### RELEASE-LICENSE-001

[License evidence and owner decisions](docs/RELEASE_LICENSE_001.md)
for [#44](https://github.com/fredmerk/tulipcc/issues/44) update the
#43 inventory. 165 historical paths retired, 78 pending assets remain.
Hold source and both native distributions for AMY, font, target-specific
runtime and exact archive review. Keep installation and #13 separate.

### RELEASE-CONTENT-001

[Native exclusion and distribution evidence](docs/RELEASE_CONTENT_001.md)
for [#43](https://github.com/fredmerk/tulipcc/issues/43) supersedes the
#42 bank inventory for the two new previews. Juno, DX7 and Gamma banks
are excluded from those binaries. Keep source rights, remaining AMY
material, font provenance, runtime notices and human archive sign-off
open. The [release check](docs/audit/LICENSE_POLICY.md) ties decisions
to exact packages. Keep #13, B4/B5 and the #42 support limits below.
No change to the freeze, #26 schedule or release authorization.

### RELEASE-FINAL-001

[Distribution review and evidence](docs/RELEASE_FINAL_001.md) for [#42](https://github.com/fredmerk/tulipcc/issues/42) on accepted main 50a11c7d. Both preview packages stay private.

- **Distribution blockers.** Unresolved linked AMY content and fonts, transitive notices and the closed license gate on both targets. R11 also retains #13, B4/B5 and outstanding production-path acceptance. Keep the existing acceptance checklist and definitive artifact review open.
- **Support limits for review.** Only the observed configurations below. Exclude two-input switching, MIDI output, general duplex, other boards and driver guarantees. Keep rollback data compatible.
- **Owner decisions.** [#40 accepted](https://github.com/fredmerk/tulipcc/issues/40#issuecomment-8259958116) the Windows residual risk and manual restart. Reopen on recurrence. No repeat Live trial. Reuse RC2 Full and both timed sessions within scope. VERSION, integration, tag and distribution still require explicit decisions.
- **Deferred evidence.** External B3C measurements are non-blocking P3 debt under the current release contract. Track Xtensa failures and investigate any recurrence or inconsistent output. Keep #26 in 1.0.1.

### RELEASE-AUDIT-001

**[Fred approved internal RC2 preparation](https://github.com/fredmerk/tulipcc/issues/37#issuecomment-8253822728) for [#38](https://github.com/fredmerk/tulipcc/issues/38).** Limit qualification to the known TULIP4_R11 with its display, touch, TRS and USB KeyStep, and documented native Windows x86-64 audio/MIDI configurations. Record actual devices and drivers. Keep the feature freeze and #26 in 1.0.1. The audit below used clean f6f17a1f0541 (0.0.0-dev). RC2 is an internal lot name. Public 1.0.0 remains blocked on both targets.

Early functional B4/B5 exercises are approved within this scope during qualification. B3C remains incomplete. Review the remaining functional risks below within the supported configuration. Keep #13 open for recovery and #32 as RC1 evidence. [#29 closed on RC2 Writes](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8257198100) after a physical TRS stop with USB-KEY empty. No hardware activation follows from this decision.

[RC2 evidence](docs/RELEASE_RC2_001_RESULTS.md) includes Full 24/24, 73 minutes on the known R11 and at least 60 minutes of Windows play with Live closed. Reuse them. **Historical Windows incident** [#39](docs/RELEASE_RC2_001_RESULTS.md#audio-interruption-before-timed-play) records lost audio followed by an AMY event pool abort during a separate run involving Live. [WINDOWS-AUDIO-001](docs/WINDOWS_AUDIO_001_RESULTS.md) demonstrates the stalled-render mechanism and tests a controlled exit. Fred lifted this blocker in #40 with the physical cause and real restart unverified. The successful session qualifies only the observed configuration. Keep Xtensa incidents as debt only with reproducible clean builds. Investigate recurrence or inconsistent outputs before proceeding. Preserve compatible backups, check both artifacts and retain all public gates below.

#### What carries forward

| Target and evidence | Accepted scope and limits |
| --- | --- |
| Both, [RC1 lot][audit-rc] `9478f97b`, [report](docs/RELEASE_QUALIFICATION_001_RESULTS.md) `45c91705` | Internal Windows Release ZIP and experimental R11 Writes, embedded 0.0.0-dev. Full 24/24 without skips. All 128 Program Changes on Windows Debug/Release and both R11 host simulations. Release peak 301 us over 1,061 blocks, 336 RX / 16 TX without loss. Deliberate saturation rejected 5/2,240 TX. Simulated Volatile/Writes each passed 512 blocks and 3,072 TRS messages. No physical timing inferred. |
| R11 Writes [#32][audit-owner] / [#30][audit-presets] `9478f97b` | Fred confirmed 001-128, old presets, Save to a free slot, live changes, menus, PANIC and persistence after restart. Retain #32 as the internal baseline. #30 is complete. |
| R11 Writes [#33][audit-diag] / [#34][audit-cold] `63187e2d` | Fred confirmed touch, TRS and selected USB play, sound, presets, PANIC and cold persistence. Three diagnostic snapshots showed about 240 KiB internal and 13.9 MiB PSRAM free, zero drops and one stable MIDI error. Overruns unavailable. At next normal start compare before traffic and after TRS to locate that count. Investigate growth or a new fault. |
| R11 Writes [#36][audit-pref] `d23b276c` | Remembered USB at boot and late attach, held chord released on removal without stale replay, explicit TRS and Unassigned retained across restart. Credit these cases on the tested keyboard. |
| R11 instrumented Volatile [#35][audit-probe] `240c6a06` | Six Copper voices, 10 s sweeps. Fixed 5 ms retry amplified real lock contention (113/200). One tick delivered 200/200 at both 3% and 0%, 328/165 retries, at most 10 ms to acceptance. No late blocks, minimum margins 1,985/2,469 us. At zero the silence check remained, with zero noise renders or filter calculations. Two USB triggers establish neither sustained input nor acoustic latency. |
| R11 OTA0 [Writes verification][audit-write] and [Fred's acceptance][audit-music] `f6f17a1f` | 1,311,984 bytes verified. FAST24 (09 B), playing response, live Noise 0-5% and silence at zero, MIDI menu dismissal, Save, Reset, recall, PANIC and restart accepted. Host checks cover 25 controls and latest value after contention. Keep this listening result separate from the Volatile timings. |

[Changes since RC1](https://github.com/fredmerk/tulipcc/compare/9478f97b8a3632885b99b3f47982f9d0e4693b79...f6f17a1f054180218b2eed54900101a1c673d68a) affect diagnostics, MIDI preference and routing, shared voice control, NOJU, menus and preset storage on the native targets. Reuse unaffected navigation, shutdown simulations, recovery history and listening evidence. Focus on changed paths and missing conditions. **Preset rollback** [#35][audit-write] reads v1/v2 with names intact and Noise at zero. An explicit v3 save cannot be read by older firmware. Preserve pre-upgrade records and preferences separately and restore data compatible with the chosen firmware.

#### Remaining decisions and minimum evidence

| Gate and existing evidence | Proposed disposition, risk and success condition |
| --- | --- |
| R11 B3C [development captures](docs/B3C_RESUME_001_RESULTS.md), [Volatile][audit-probe] | Use on-board traces and functional observations on the known R11. External measurements are [P3 only](docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation). Retain formal B3C → B4 → B5 review in order. |
| R11 audio [B3C](docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation) | Reuse deadlines, fault traces and listening. Short I2S discontinuities or residual output after a fault can escape detection. Check continuity and post-fault silence by listening and reviewing software traces. Record the limits of detection. Review the isolated short note before release. |
| R11 display and touch [#34][audit-cold] | Reuse observed responsiveness on rank 1. Check visible stability and touch response under load. Absolute latency and electrical continuity remain unmeasured. |
| R11 interrupt timing [B3C](docs/B3C_RESUME_001_RESULTS.md) | Retain software peaks as warnings. Mask duration, absolute interrupt latency and end-to-end input-to-sound delay remain unbounded by these results. Review software peaks and investigate missed deadlines or observable faults. |
| R11 [#29][audit-stop] and [RC2 physical evidence](https://github.com/fredmerk/tulipcc/issues/38#issuecomment-8257194537) | Complete on the known R11. Writes passed the strict continuous trace check and operator observation with TRS active and USB-KEY empty. |
| R11 B4 [#36][audit-pref] and [host QA](docs/QA_001B2_RESULTS.md) | For remaining supported USB/TRS I/O under load confirm readiness, completion, loss/overload handling, overlap and sustain release, stop/restart and bounded contention without stale events. Exclude unqualified devices only by review. |
| R11 B5 [#34][audit-cold] and [runtime faults](docs/R11_RUNTIME_001_RESULTS.md) | On normal supervised path combine startup, UI fault, storage delay/failure and stop. Require first fault visible, producers quiescent, safe release or retention, no stuck notes or deadline misses, stack and heap margins maintained. Keep production audio gated. |
| R11 [#13][audit-install] `37ce9d2f`, [offline packages](docs/R11_NATIVE_002_RESULTS.md), [#34][audit-restore] | Credit return to Tulip, standalone installation from blank and nominal OTA1 on one board. Keep #13 open. Verify a backed-up upgrade with v1/v2 records, preferences and physical rollback with v3 data. Read back compatible data without loss. No user backup exemption. |
| R11 recovery [#34][audit-cold] and [RC1 simulations][audit-rc] | Offline interruptions do not prove field recovery. On authorized recoverable hardware exercise interrupted installation and failed first boot separately. Require documented ROM recovery to a bootable known image, restored user data and working touch. Preserve independent GT911 recovery for Tulip. ESP flash alone cannot restore it. |
| Windows x86-64 [RC2](docs/RELEASE_RC2_001_RESULTS.md#devices-and-scope), [Miniaudio](docs/TECHNICAL_DEBT.md#windows-miniaudio-lifecycle) | Alternate output, explicit and default capture and rejection of an unavailable input checked on RC2. #40 accepted controlled exit on injected stalls and overload. Real output removal, slow teardown, callback quiescence and unchecked join remain limits for wider device support. |
| Windows [KeyStep](docs/RELEASE_RC2_001_RESULTS.md#timed-windows-session), [WinMM](docs/TECHNICAL_DEBT.md#windows-winmm-lifecycle) | Credit channel change, held-note removal, reconnect, reselection and startup preference. One physical input available. Qualify two-input switching and failed replacement under pedal, output and duplex or explicitly narrow the device matrix by review. Require no stale notes and confirmed release or safe retention. |
| Both, [RC2 sessions](docs/RELEASE_RC2_001_RESULTS.md), [Windows crackles](docs/TECHNICAL_DEBT.md#windows-noju-audio-crackles) | Reuse both timed sessions. The [last remembered selection](docs/RELEASE_RC2_001_RESULTS.md#which-sound-returns) is independent of the saved contents. Windows verified both. R11 confirmed manual recall and MIDI preferences. Preserve combined-load and stability gates, investigate audio anomalies and qualify fixes on affected paths. |
| Both, [QA profiles](docs/QA_001B2_RESULTS.md), [stability](docs/STABILITY_001_RESULTS.md), [Xtensa](docs/TECHNICAL_DEBT.md#xtensa-compiler-crashes-unresolved) | Stable repeated R11 hashes do not explain compiler crashes. Preserve diagnostics on recurrence and block inconsistent outputs. Reproduce clean pinned native builds independently of embedded MicroPython, record toolchains, commands, version, SHA, dirty state, targets, manifests and hashes. Apply the [validation selection rule](docs/WINDOWS.md#validation-profiles) to the frozen candidate. Require all applicable checks to pass and review exclusions. |
| Both, [inventory](docs/audit/LICENSE_AUDIT.md), [policy](docs/audit/LICENSE_POLICY.md), [notices](THIRD_PARTY_NOTICES.md) | Before distribution reconcile actual source, ZIP, firmware, dependencies and assets against pins, provenance, licenses and required notices/source. Resolve PNG and preset provenance or exclude unresolved content. Inventory success alone grants no rights. Require human sign-off on artifacts, compatibility, recovery and critical defects. |

After 1.0.0 defer broader device coverage outside the approved matrix and optional tooling alongside the separately scheduled modularity review. No unresolved safety, audio, data or rights issue on a supported configuration moves to backlog by default.

#### Short development preflight

The #13 [first trial](docs/R11_RECOVERY_001.md#first-ota-trial) needs separate
selection approval and a current verified backup. It is outside the following
same-slot procedure.

Only for an authorized app update on the unchanged known R11 ([#34][audit-cold], [#35][audit-write]). Finish writes, perform Hold STOP and maintain stable power and cables. Confirm identity, flash geometry, security state, independent ROM access, verified backups and recovery tools. Compare boot prefix and table with the reference and validate both OTA records, CRCs, state and selection each time. The last verified selection after #13 is **OTA1**. Recheck both slots and the running application before any change. Preserve OTA0 as fallback.

Verify the exact build, target, profile, image integrity, hash, size and sector-rounded erase bounds inside the selected partition. Write only the application. Preserve the other slot, NVS, files, preferences, OTA metadata and GT911. Verify transfer, read back the entire written range including FF padding and recheck the unchanged boot/table/OTA prefix before any separately authorized start. No routine new 32 MiB backup or full reread. Stop on any divergence and return to detailed preflight. Exclude initial installation, recovery, hardware or layout changes and end-user procedures.

[audit-rc]: https://github.com/fredmerk/tulipcc/issues/32#issuecomment-8194382548
[audit-owner]: https://github.com/fredmerk/tulipcc/issues/32#issuecomment-8195871881
[audit-presets]: https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8195878627
[audit-stop]: https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8194388176
[audit-diag]: https://github.com/fredmerk/tulipcc/issues/33#issuecomment-8218068147
[audit-restore]: https://github.com/fredmerk/tulipcc/issues/34#issuecomment-8229207689
[audit-cold]: https://github.com/fredmerk/tulipcc/issues/34#issuecomment-8227991095
[audit-pref]: https://github.com/fredmerk/tulipcc/issues/36#issuecomment-8230638126
[audit-probe]: https://github.com/fredmerk/tulipcc/issues/35#issuecomment-8251549393
[audit-write]: https://github.com/fredmerk/tulipcc/issues/35#issuecomment-8252036242
[audit-music]: https://github.com/fredmerk/tulipcc/issues/35#issuecomment-8252268740
[audit-install]: https://github.com/fredmerk/tulipcc/issues/13#issuecomment-8149712840

### Sequential product objectives

Owner decision, 2026-12-29. The product reference is a stage instrument, not a feature demonstration: audio and MIDI take priority over display, touch, preset operations and storage. A delayed non-musical operation is acceptable when its state is visible and musical behavior remains correct. A crash, stuck note, lost musical input within the supported workload, false Save acknowledgement or audible interruption attributable to a secondary operation is a release blocker. Do not add features merely to complete the roadmap.

The following three objectives are sequential. Only Objective 1 is active. The detailed release gates below remain authoritative; this section groups them into product decisions, not a replacement qualification plan. An issue or a passing offline test does not authorize the next objective, hardware activation, integration or release.

#### Objective 1 — Modula 1.0.0: a trustworthy NOJU instrument (active)

**Scope:** Retain the accepted preset behavior from [#30](https://github.com/fredmerk/tulipcc/issues/30), including the separately approved Writes path, and complete the existing 1.0.0 release contract on native Windows and TULIP4_R11. Do not add another instrument or begin the modularity review now.

Acceptance checklist:

- [ ] **Presets — functional contract:** selection, live recall, Program Change, edit indication, Save, Reset and restart behave as documented. Factory 001–064 stays read-only and User 065–128 writable. Local selection and MIDI Program Change show the requested EMPTY or INVALID position, play original Init and preserve the remembered selection. Reject malformed requests without changing sound. Reset strictly reloads the acknowledged sound. Startup has separate recovery rules. No false success, silent data loss or partial publication on rejected/interrupted operations.
- [ ] **Presets — predictable UX:** while a load is pending, disable/grey the relevant controls as specified in #30; ignore rather than accumulate repeated LVGL preset-navigation events during the load. Acknowledged selection, visible pending state and actual audible sound remain consistent. Preserve the accepted MIDI Program Change and live musical continuity contracts; do not conflate the UI event policy with a change to MIDI ingress semantics.
- [ ] **Presets — reusable service:** the shared host owns navigation/selection coordination, persistence, record identity and structural validation; the instrument owns its musical payload, schema and validation. Demonstrate via an existing host fixture or minimal test descriptor with a different ID/schema that the same service works without NOJU-specific logic or duplicated persistence. Reject incompatible records and isolate banks. Document the instrument-facing contract. No second musical instrument or new framework is required for this proof.
- [ ] **Audio/MIDI priority:** matched combined-load measurements cover held chords, sustain, fresh notes and releases, Program Change, touch and slow/failed storage. Meet existing target-specific deadlines and documented operating envelope; no attributable audible gap, stuck note, unexpected retrigger, unacknowledged loss or render-path blocking I/O. Record worst observed time against the block period, queue peaks/loss, memory and before/after evidence. PANIC remains immediately available.
- [x] **Timed musical sessions:** [RC2 evidence](docs/RELEASE_RC2_001_RESULTS.md) covers at least 60 minutes per target with live changes, controls, MIDI, Save and restart. Require no crashes, stuck notes, unintended sound changes or unusable UI on supported configurations. The separate Windows abort was addressed and accepted in #40. Retain formal physical qualification.
- [ ] **Release gate:** the [selected evidence](docs/WINDOWS.md#validation-profiles) and formal M4 prerequisites are satisfied, including B3C → B4 → B5, #13 standalone installation/recovery, supported Windows endpoints, both clean builds, compatibility, provenance/licensing and explicit owner sign-off. No unresolved release-blocking defects. Reuse applicable evidence; do not rerun unchanged campaigns without justification.

**Exit:** owner accepts the documented candidate on both targets and separately authorizes VERSION/tag/distribution as appropriate. Preserve the accepted 1.0.0 reference. Clear blockers only; defer non-blocking enhancements and speculative optimizations.

#### Objective 2 — Robust internal instrument modularity (1.0.1, #26; deferred)

**Scope:** Make internal modularity dependable, since it is the core of Modula. Start after Objective 1 acceptance and explicit owner scheduling with a bounded review of the existing static C registry, module lifecycle and shared services. Prefer statically linked instruments built together with Modula on R11 and Windows. One active instrument, sequential stop-before-load, existing AMY/MIDI and services. No separate instrument build, runtime installation, dynamic loader or standalone SDK is required. No broad framework rewrite or simultaneous instruments.

**Forward compatibility:** keep instrument logic independent of host internals through a small documented interface, stable instrument identities, explicit lifecycle/resource ownership and versioned preset schemas. Avoid dependencies that would unnecessarily prevent a future standalone SDK; do not freeze a binary ABI, choose a plugin format, add indirection or implement a speculative loader. Document concrete constraints and revisit them when a real external SDK requirement exists. [#26](https://github.com/fredmerk/tulipcc/issues/26) remains deferred as a separate later feasibility review for independent builds, runtime installation and exclusive maintenance/web workflows; it is not an entry or exit gate for Objectives 2 or 3.

Acceptance checklist:

- [ ] **Contract:** document the existing minimal descriptor and source-level instrument API (identity, applicable compatibility, resource requirements, initialization, activation, stop/quiescence, release, parameter/preset interface and failure reporting). Extend only for demonstrated needs. Verify incompatible metadata/schema rejection where applicable, bounded ownership and no private AMY access; no external binary ABI is required.
- [ ] **Lifecycle:** prove cold start, activate, switch, deactivate, restart and repeated switching using NOJU plus a minimal non-musical test module where needed; exercise rejected/failed activation, pending callbacks, MIDI input and sustain, timeout/failed release and safe recovery. No stale event replay, stuck notes, double release, use-after-release, leaked resources or false readiness. Retain resources if release cannot be confirmed; restore a known valid selection where safe, otherwise explicit silence.
- [ ] **Reuse and isolation:** reuse the Objective 1 generic preset and MIDI services, isolate banks by stable instrument identity, reject mismatched schemas, preserve saved data and preferences through transitions. Verify that one instrument cannot alter another instrument's stored bank.
- [ ] **Bounded resources and performance:** run at least 100 deterministic automated switch cycles with representative failure cases separately; record memory/resource counters and timing, and demonstrate no growth attributable to lifecycle leaks. On both targets, measure normal playback and controlled transition behavior against 1.0.0, with no regression of accepted audio/MIDI deadlines or playing behavior. A deliberate instrument switch may interrupt sound; it must do so predictably and safely.
- [ ] **Developer workflow:** document a short in-tree C instrument template, the static registry and existing Modula build/test instructions on Windows and R11. A minimal fixture can be registered and built together with the product without duplicating shared services or altering unrelated host internals. Run applicable regression checks on both targets and perform authorized physical lifecycle checks on R11.

**Exit:** owner approves the bounded internal modularity approach before implementation, then separately accepts the evidence before starting Objective 3. A standalone SDK, independent instrument builds, web installation, dynamic executable loading and optional engine features remain out of scope. Schedule only concrete requirements explicitly accepted by the owner.

#### Objective 3 — NONA: validate internal modularity through a real second instrument (deferred)

**Scope:** Build NONA, an original string-machine-inspired instrument, with its own synthesis and UI through the accepted internal instrument interfaces, registered statically and built with Modula. Define its musical controls, sound and resource envelope in one later task. Reuse AMY, MIDI, preset services, lifecycle and validation; establish the first repeatable instrument-development workflow rather than a new host architecture.

Acceptance checklist:

- [ ] **Instrument delivery:** NONA builds and plays on native Windows and R11, with the agreed original sounds and controls; all controls behave as specified. Preserve third-party provenance and licenses.
- [ ] **Modularity proof:** register/activate/switch between NOJU and NONA using the same documented path; retain independent banks, correct MIDI behavior and clean shutdown. No parallel active instruments, forked preset service, duplicate lifecycle or instrument-specific host workarounds.
- [ ] **Musical acceptance:** owner approves sound, responsiveness, live control and practical free play; meet the existing audio/MIDI and resource envelope on both targets. Run applicable regression checks including NOJU and authorized R11 physical play and switching.
- [ ] **Development cost:** record actual effort/time if available, changes by instrument versus shared core, and reasons for every required shared API change. Compare with documented NOJU effort where evidence permits, otherwise mark the baseline unavailable. Most new implementation work should be instrument-specific; do not manufacture a numeric speedup or compare unlike scope.

**Exit:** owner accepts NONA and the reusable in-tree development workflow. An autonomous SDK is not required. Address only demonstrated shared-interface gaps with minimal, reviewed and tested shared changes; queue other ideas for later prioritization.

**Scope control for all three objectives:** one active objective, one coherent task at a time, one final human review per task. Park unrelated findings and feature ideas in the existing backlog. Reopen accepted work only for a concrete regression, unmet acceptance criterion or owner-approved need. Use targeted checks during development, one applicable final campaign, and qualified evidence reuse; no repetitive full audits merely for reassurance. No new instrument before both predecessor gates are accepted. No automatic scheduling, merge, flash, activation or release.

### Playable behavior required on both targets

Run the same musical checks on Windows with mouse, audio and physical MIDI, then on R11 with touch, onboard audio and supported physical transports. Record acknowledged controls, rendered output, listening results, queue loss, memory and deadline margins under combined load. Host evidence alone cannot qualify R11.

| Capability | Integrated today | Evidence required for 1.0.0 |
|---|---|---|
| Live editing | [NOJU-LIVE-EDIT-001](docs/NOJU_LIVE_EDIT_001_RESULTS.md) received [owner acceptance](https://github.com/fredmerk/tulipcc/issues/17#issuecomment-8127430555). The original 24 applicable targets support live changes in the shared engine and linked Windows tests. The [R11 UART trial](docs/B3C_RESUME_001_RESULTS.md) exercised selected live edits. All-control touch acceptance remains open. | Exercise each applicable control with six voices, held keys and pedal. Verify responsive readback, stable timing, smooth audible changes and Note Off. Enable every applicable musical control during play. Any idle-only exception requires a documented musical justification or measured technical constraint, supporting evidence and explicit owner approval. All 25 controls including [Noise][audit-write] remain editable. Preserve latent width, filter settings and values on muted tones until audible. |
| Sound bank | One validated bank per instrument. Factory 001–064 is read-only. [NOJU-BANK-001](docs/NOJU_BANK_001_RESULTS.md) fills 001 Init and 002 Bass through 016 Night Bloom. 017–064 are empty. User 065–128 are writable on Windows and in experimental Writes. Volatile disables Save. | Demonstrate selection, edited indication, Save, Reset and restart, including empty slots, corrupt data and failed writes. Preserve playing targets on malformed requests. For in-range selections use the navigation policy below. Restore the remembered sound, use Init on first boot and follow the [startup recovery contract](docs/ROBUSTNESS_001_RESULTS.md#reset-after-startup-recovery). Reset reloads the acknowledged slot strictly. |
| NOJU-LIVE-001 | [Live recall and named Save](docs/NOJU_LIVE_001_RESULTS.md) [accepted for integration](https://github.com/fredmerk/tulipcc/issues/18#issuecomment-8129154568). The implementation preserves active voice assignments and offers circular 001–128 navigation and number/name search. The [#30 navigation decision](https://github.com/fredmerk/tulipcc/issues/30#issuecomment-8179080904) keeps every position visible. EMPTY and INVALID apply original Init and display the browsed slot without remembering the fallback. | During held and pedal-sustained chords, select multiple presets rapidly. Reach the latest accepted timbre without silence, unintended retrigger or audible steps. Preserve velocity, envelope continuity, sustain and later Note Off within six voices and 36 oscillators. Check pending and accepted selection separately. |
| MODULA-HEADER-001 | [#19 review candidate](docs/MODULA_HEADER_001_RESULTS.md) groups the NO-JU mark, disk, selector, MIDI lamp, channel, master and local PANIC in the Windows bar. Strict Revert to saved stays outside the 128 slots. | Verify touch, readability, audible stopping time, clean fresh playing and counter acknowledgement. Use the [supervised R11 path](#supervised-r11-play) for any early experiment. Qualify the normal path separately. |
| MIDI Program Change | NOJU-LIVE-001 routes Windows Program Change through validated recall. R11 external MIDI requires separate experimental or production approval. | Route a supported channel's zero-based program 0–127 to the same bank slot through the owner and validated recall path. Program 0 selects slot 0 (Init, NOJU ID 1). Only the UI adds one. Programs 0, 63, 64 and 127 display 001, 064, 065 and 128. Validate 1–128 before subtracting one for numeric lookup. Preserve stable IDs, filenames, existing names and preferences. Never add one to a wire value for storage. Apply the same Init fallback as local navigation while preserving held voices and sustain. Check 0, 3, 4, 15, 16, 63, 64 and 127, empty, invalid and wrong-channel traffic, UI acknowledgement and the same live continuity as local selection. |
| MIDI selection and D3B5 | Windows releases keys and sustain on channel change, uses one input handle, and releases on matched removal independently of cleanup. Reconnect requires Refresh and explicit selection. [D3B5](docs/NOJU_001D3B5_RESULTS.md) is accepted for Windows software. Startup restores the channel and attempts a unique preferred input. R11 remembers the selected transport under [#36][audit-pref]. | Test **two physical inputs**, channel changes, held notes and pedal, loss, unrelated removal, reconnect, failed replacement, shutdown and restart. Persist the preferred input and channel separately from sound. Test unique, absent and ambiguous startup identities and explicit clearing under [D3B5](#additional-modula-100-requirements). No automatic hotplug substitution. |
| Storage during play | [PRESET-ASYNC-001](docs/PRESET_ASYNC_001_RESULTS.md) passed Windows shutdown under stalled storage. Windows uses a background writer and cached recall. Experimental R11 Writes uses the shared owner and background worker with explicit completion and shutdown. Verify the production path separately. | Measure slow and failed saves during playing and editing. Require timely notes and releases, responsive controls, uninterrupted audio, honest acknowledgement and coherent restart. Qualify actual R11 flash interference and interrupted writes. This outcome does not prescribe an implementation. |

### Release dependencies

1. Keep offline preparation separate from hardware activation. Close **B3C → B4 → B5** in order. B3C uses functional R11 evidence and software timing only. B4 adds supported USB and MIDI ownership. B5 combines normal startup, supervision, failure recovery and confirmed shutdown. Verify the integrated UI fault response before production audio. The [supervised R11 path](#supervised-r11-play) may exercise limited integration earlier without closing any milestone. Flashing and activation each require separate explicit approval.
2. [R11-NATIVE-001 #13](https://github.com/fredmerk/tulipcc/issues/13) remains a **release prerequisite**. The [installation audit](docs/R11_NATIVE_001_RESULTS.md) was accepted in #13. [Offline package evidence](docs/R11_NATIVE_002_RESULTS.md) was integrated in #22. Credit [#34][audit-restore] for the tested unit. Require release evidence for standalone installation without a preinstalled Tulip app or filesystem image, as well as backed-up upgrades, failed boot, interrupted installation, data recovery and rollback on approved configurations. Include the persistent GT911 configuration in the Tulip recovery plan. Restoring the ESP flash alone does not restore the controller.
3. Complete the [detailed release gates](#required-milestones-and-dependencies), including Windows endpoint and driver tests, both target artifacts, pre-tag stabilization, compatibility evidence and licensing. The [current inventory passes](docs/B3C_RESUME_001_RESULTS.md#offline-verification). Preserve historical PNG failures and unresolved Xtensa incidents. No issue assignment authorizes hardware, release or deployment.
4. [Owner decisions for 1.0.0](https://github.com/fredmerk/tulipcc/issues/14#issuecomment-8126692203) require an immediately accessible, transport-independent PANIC and 16 original factory sounds in slots 0–15. Reserve 16–63 for future factory sounds. PANIC fences older input, clears held notes and sustain, silences voices including tails, preserves the preset, channel and assignment, and accepts a fresh note immediately. Additional instruments, legacy ports and optional acceleration are outside the release minimum.

### Supervised R11 play

[Issue #28 audit](docs/R11_PLAYABLE_001_RESULTS.md) led to the [#29 offline candidate](docs/R11_PLAYABLE_002_RESULTS.md) for the known development R11. The experiment combines limited B4 input and B5 supervision before formal B3C acceptance. The [#30 experiment](docs/R11_PLAYABLE_003_RESULTS.md) adds MIDI TRS and READY/LOADING navigation. Drop ordinary touch input at the source while loading and wait for release before rearming. Preserve PANIC and Hold STOP. Supervised Writes has run on the development unit with direct GT911 coordinates at 1024 × 600, rank 1. [#30][audit-presets] is accepted. [#29](https://github.com/fredmerk/tulipcc/issues/29#issuecomment-8257198100) is complete. Keep production audio off and external services inactive by default. Only the #13 Writes candidate enables startup confirmation.

1. Review the offline evidence for the shared NOJU owner, Direct PSRAM display, MIDI admission, PANIC, local stop, recovery and blocked Save. Reuse the RC2 Writes evidence for #29. Keep Writes limited to explicitly approved, backed-up trials.
2. Admit one input only. Follow [#36][audit-pref] for remembered input, late USB attachment and explicit Unassigned. Credit the RC2 TRS Hold STOP with USB-KEY empty. Require verified power and independent ROM recovery, loss fencing, safe silence, confirmed release or retention, and protection of Tulip and user files. Qualify flash interference and interrupted writes before production. A volatile bring-up cannot count as a successful Save trial.
3. Review the exact candidate and recovery evidence before any device work. Require separate permission for hardware access, app write and runtime activation including the intended writes and restarts. Only after the essential preflight may the owner play freely without a PC, UART script or periodic readings. Stop on unsafe behavior. Review observations as development evidence only.

Keep formal acceptance in order. B3C requires functional board checks and software traces, B4 full transport qualification and B5 normal combined operation. Preserve verified backups and independent recovery for the lab. [#13](https://github.com/fredmerk/tulipcc/issues/13) remains a separate release prerequisite. Neither [#22 package](docs/R11_NATIVE_002_RESULTS.md) is a playable image. [#27](https://github.com/fredmerk/tulipcc/pull/27) remains independent and [#26](https://github.com/fredmerk/tulipcc/issues/26) deferred.

### Evidence and workflow

| Term | Meaning for a named target and scope |
|---|---|
| Implemented | Present in the cited revision. Distinguish task branch from main and disabled features from active paths. |
| Validated | Specified checks passed on the recorded configuration. List failures, skips and exclusions separately. |
| Accepted | Human review approved the stated scope. Record the decision and remaining gates. |
| Qualified | Required measurements and physical or operational evidence meet the agreed limits on the named artifact and supported configuration. |
| Deferred | Work awaits separate scheduling or approval. A deferred release prerequisite still blocks release. | P3 external measurements have been removed from the prerequisites.

Use one objective per temporary branch from accepted main. Follow the [validation selection rule](docs/WINDOWS.md#validation-profiles), publish evidence and stop for explicit integration approval. Record skips with reasons and remaining checks. Extend scenarios through QA-001C/D using existing tooling. The long-term 80% line objective is non-blocking. Report numerator and denominator with scope changes.

[ROBUSTNESS-001](docs/ROBUSTNESS_001_RESULTS.md#final-verification-and-acceptance) was accepted and integrated at 37ad1914. Final Full on d1c0af83 failed only the known PNG inventory check, 21 passed, one failed, zero skipped. No licensing waiver.

## Milestone history and supporting evidence

Entries below describe the named milestones. Historical Tulip and Juno references identify earlier configurations. Use the release contract above and M4 for current dependencies.

## M0 — Windows foundation (accepted 2026-12-11)

Native Windows build, simulator, audio/MIDI/UI smoke tests and revision identification. [Results](docs/M0_RESULTS.md) and [contributor setup](docs/WINDOWS.md). Windows engineering acceptance passed with KeyStep input and Discrete 4 playback; ESP32-S3 build passed. Baseline tag `tulip-windows-baseline` remains pending explicit approval.

## M1 — Native migration (current)

- Completed steps recorded: [M1-001 runtime C compilation removal](docs/M1_001_RESULTS.md), [M1-002 application trimming](docs/M1_002_RESULTS.md), [M1-003 ULab removal](docs/M1_003_RESULTS.md).
- [M1-004A dependency audit](docs/audit/M1_004A_ARCHITECTURE.md) records the Windows and ESP32-S3 lifecycle and dependency evidence.
- [M1-005 native audio and MIDI results](docs/M1_005_RESULTS.md) records native instrument startup, MIDI delivery, and playback validation.
- [M1-006 native LVGL results](docs/M1_006_RESULTS.md) records Windows widget rendering, mouse-controlled AMY volume, and shutdown during native MIDI playback. The Python simulator smoke tests and `TULIP4_R11` firmware build passed.
- [M1-007 native storage and boot results](docs/M1_007_RESULTS.md) records native Windows data directory initialization, storage regression coverage, and the deferred ESP32-S3 mount and AMY file-hook migration.
- [M1-008A native module foundation](docs/M1_008A_RESULTS.md) defines the static instrument registry and guarded state slot, with focused Windows Debug validation.
- [M1-008B single native instrument](docs/M1_008B_RESULTS.md) registers the existing Juno-6 and runs its lifecycle during Windows native startup and shutdown.
- [M1-008C module architecture review and final validation](docs/M1_008C_RESULTS.md) covers M1-008D, including the Windows and ESP32-S3 regression matrix. The static registry can describe multiple instruments. The initial runtime uses one registered instrument and one active instance, with instrument selection and concurrent instances deferred.
- [M1-009A residual MicroPython dependencies](docs/M1_009A_RESULTS.md) records the native Windows runtime, linker and build dependencies.
- [M1-009B native AMY and MIDI isolation](docs/M1_009B_RESULTS.md) separates the native connector and Juno from Python observers and formatting.
- [M1-009C native Windows entry point and console](docs/M1_009C_RESULTS.md) isolates console attachment and the native entry from Python HAL calls.
- [M1-009D native Windows display isolation](docs/M1_009D_RESULTS.md) removes display-mediated MicroPython headers from the native entry and isolates Python screenshot, keyboard and LVGL scheduling glue.
- [M1-010A standalone native Windows build](docs/M1_010A_RESULTS.md) separates the native C source list and Make rules from MicroPython. Fresh Debug and Release builds, native smoke tests, dependency inspection and the standard Windows Debug regression build passed.
- [M1-010B independent native Windows validation](docs/M1_010B_RESULTS.md) passed fresh Debug and Release builds with MicroPython uninitialized, dependency inspection and eight smoke executions. Four audio-dependent executions were blocked by playback device initialization.
- [M1-011A Windows legacy cleanup](docs/M1_011A_RESULTS.md) makes the standalone C build the sole Windows target, removes the obsolete Windows VM infrastructure and retires Python-only Windows tests. Native Debug, all seven smoke cases, dependency inspection and the ESP32-S3 regression build passed.

**Historical preparations (M1-011B through M1-012B3B2).** Deferrals here refer to each original build. The native boot and linkage work continued through B3C and dependency retirement. Earlier requests for review are retained in their reports. Use M4 for outstanding approvals.

- [M1-011B shared instrument module](docs/M1_011B_RESULTS.md) moves Juno-6 into the shared native module sources. Windows Debug, all seven native smoke cases, the module foundation and MIDI queue tests, and the TULIP4_R11 firmware build passed. The three module sources compile into the ESP32-S3 main archive; native module activation and final image retention remain deferred while the existing firmware instrument initialization runs.
- [M1-011C ESP32-S3 native storage foundation](docs/M1_011C_RESULTS.md) reuses pinned LittleFS with version-preserving mounts, bounded native file handles and explicit failure handling. Disposable image tests passed for disk formats 2.0 and 2.1, including mount failure without writes or erases. The isolated native archive and TULIP4_R11 regression firmware built successfully. Native linkage, exclusive runtime ownership and hardware validation remain deferred.
- [M1-011D native ESP32 AMY file hooks](docs/M1_011D_RESULTS.md) prepares the five AMY callbacks using the existing eight native storage handles and an exclusive non-render control task. Storage and hook tests, isolated ESP32-S3 compilation and the TULIP4_R11 regression firmware passed. Native activation, file-backed PCM, transfer and dump paths remain deferred pending execution-context ownership and error recovery.
- [M1-011E native ESP32-S3 platform services](docs/M1_011E_RESULTS.md) prepares PSRAM/NVS/event-loop readiness, explicit service checks and OTA confirmation gated on complete native startup. All 31 mock scenarios, isolated ESP32-S3 compilation and the TULIP4_R11 regression firmware passed. Native startup and hardware OTA validation remain deferred.
- [M1-011F1 native ESP32-S3 LVGL foundation](docs/M1_011F1_RESULTS.md) reuses the native LVGL configuration with a PSRAM capability allocator. All 285 engine sources, the allocator and six display sources compiled without MicroPython prerequisites or runtime references. The TULIP4_R11 regression firmware built successfully. Native firmware linkage, memory and lifecycle validation, touch, UI scheduling and hardware audio/display timing remain deferred.
- [M1-011F2 native ESP32-S3 LVGL execution and touch](docs/M1_011F2_RESULTS.md) prepares one display-task owner with deadline/notification waits, ordered GT911 pointer samples, explicit readiness and shutdown, and a native fail-stop allocation assertion. All 13 host lifecycle/notification scenarios and the assertion test passed. Isolated ESP32-S3 compilation and the existing TULIP4_R11 firmware build passed. Native linkage, hardware startup, memory, touch and audio/display timing validation remain deferred.
- [M1-011G native ESP32-S3 AMY probe](docs/M1_011G_RESULTS.md) compiles the pinned AMY engine without MicroPython prerequisites or runtime references. Per-source `TULIP` definitions preserve the existing R11 memory caps, oscillator distribution and section placement. Both compilation profiles and the existing TULIP4_R11 firmware regression build passed. Native firmware linkage, host hooks and runtime hardware validation remain deferred.
- [M1-012A standalone native ESP32-S3 build and linkage](docs/M1_012A_RESULTS.md) links the prepared AMY, LittleFS, platform, LVGL/display, GT911 and shared instrument components in a native TULIP4_R11 image using the existing pins and hardware profile. The native image fits with 68% application partition headroom. Linker and compiler dependency inspection, the legacy firmware build and Windows native regression checks passed. Native service startup, USB host integration, hardware validation and deferred AMY file operations remain pending.
- [M1-012B1 platform and storage startup](docs/M1_012B1_RESULTS.md): initialize the native platform, mount both existing LittleFS volumes, report readiness and unwind partial startup failures. The native owner remains alive and the complete readiness/OTA gate stays closed.
- [M1-012B2 LVGL and touch activation](docs/M1_012B2_RESULTS.md): start the existing native display and GT911 tasks after platform/storage readiness, bound startup waits, report display/touch readiness and retain shared buffers until shutdown and quiescence are confirmed. Native and legacy builds and focused host lifecycle regressions passed. Combined hardware acceptance remains in M1-012C.
- [M1-012B3 AMY, I2S and instrument activation](docs/M1_012B3_RESULTS.md). The original lifecycle blocker led to B3A checked initialization, B3B checked backend shutdown and B3C integration. The original finding is superseded by those checked paths. Physical qualification and production activation remain open.
- [M1-012B3A checked AMY core initialization](docs/M1_012B3A_RESULTS.md) introduces a versioned build-local patch at the existing AMY pin. Checked allocation and mutex acquisition, partial cleanup, offline restart, and shared Juno six-voice allocation and rollback are validated on Windows.
- [M1-012B3B checked I2S startup and cooperative shutdown](docs/M1_012B3B_RESULTS.md) implements checked AMY backend acquisition, first-block submission readiness, bounded stop acknowledgements and retention after timeout using the existing two audio tasks. Concurrent host fault injection and both R11 firmware builds passed. Pinned ESP-IDF internal allocation failure paths require review and target fault validation before activation. Independent engineering review accepted on 2026-12-22 (conditional go for offline B3C-1); its findings are addressed in M1-012B3C-1a.
- [M1-012B3B1 targeted ESP-IDF I2S backports](docs/M1_012B3B1_RESULTS.md) applies the verified upstream DMA allocation and cleanup and PM lock failure corrections to a build-local v5.4.1 component. Focused host tests and the AMY backend regression suite passed. ESP32-S3 fault-injection validation is recorded in M1-012B3B2. Independent engineering review accepted on 2026-12-22.
- [M1-012B3B2 reversible hardware validation](docs/M1_012B3B2_RESULTS.md): passed on TULIP4_R11 on 2026-12-21, based on the operator report. The DMA allocation and PM lock fault cases passed and the complete flash was restored and verified. M1-012B3C-2a independently reconciled the original raw evidence, both target results, authorized range, session-specific bootloader review and complete flash restoration. See the B3C-2a reconciliation and remaining review gates below.
- M1-012B3C integrated the checked audio backend and then-current shared Juno-6 instrument with native startup. Human review accepted the tested R11 configuration for conditional development use. Full hardware qualification and production activation remain open. Keep external MIDI inactive outside a specifically approved [experiment](#supervised-r11-play) or later authorized qualification. Keep AMY file operations inactive. OTA confirmation is limited to #13 Writes.
  - M1-012B3C-1 implemented offline integration with native audio off by default. Later approved target trials are recorded separately below.
    - [M1-012B3C-1a audio lifecycle review findings](docs/M1_012B3C1A_RESULTS.md) adds native TX DMA clearing after transmission, bounded instrument render-lock acquisition with an ESP core pin, and a one-shot audio-task fault notification. The consolidation correction scopes DMA clearing to native ESP32 builds and retains the legacy SDK defaults. Backend, core, module and Windows smoke tests and both R11 firmware builds passed at the original stage.
    - [M1-012B3C-1b native audio startup integration](docs/M1_012B3C1B_RESULTS.md) connects the owner service and shared Juno instrument to native startup, bounded recovery and failed-startup shutdown. Native audio remains disabled by default. Focused host startup and audio integration checks and both native R11 build configurations passed.
    - [M1-012B3C-1c standalone target audio validation preparation](docs/M1_012B3C1C_RESULTS.md) documents the app-only target candidate, selected fault injections and offline inspection. Standalone target execution is recorded in B3C-2b.
  - M1-012B3C-2: before approving production native audio, review the B3B2 reconciliation and standalone target fault results, then qualify the integrated audio-enabled R11 candidate for scheduling, heap capabilities, audio continuity and display response under load, storage coexistence and acknowledged shutdown. Flashing and production activation each require explicit approval.
    - [M1-012B3C-2a B3B2 evidence reconciliation](docs/M1_012B3B2_RESULTS.md#independent-raw-evidence-reconciliation--m1-012b3c-2a) confirms the original device/security records, exact test image, reviewed bootloader exception, both target results and full byte-identical restoration.
    - [M1-012B3C-2b standalone R11 audio validation](docs/M1_012B3C2B_RESULTS.md) passed the instrumented target fault, startup, stop, heap and recovery cases in one boot. Complete flash restoration was byte-verified and the operator confirmed normal Tulip operation.
    - [M1-012B3C-2c display development validation](docs/M1_012B3C2C_VALIDATION.md#display-architecture-consolidation) passed the 8 KiB development soak and matched display comparisons through Stage 2E. Direct PSRAM remains the preferred R11 candidate. Stage 2D background-only bounce is the validated fallback and native build default. Scanout selection is independent of validation. Production native audio stays OFF by default. The MD5 performance investigation is closed. [End-user installation and recovery](docs/TECHNICAL_DEBT.md#end-user-installation-and-recovery) remain outside development qualification and are required for 1.0.0.
    - [UART-only R11 qualification](docs/M1_012B3C2C_VALIDATION.md#qualification-results-and-stop) passed the 30-minute integrated soak, concurrent scratch VFS workloads and two audio fault recoveries. The original shutdown blocker was corrected. [Orderly shutdown and all three display fault continuations](docs/M1_012B3C2C_VALIDATION.md#r11-shutdown-continuation-results) passed within the software-observable scope.
    - [Final R11 development confirmation](docs/M1_012B3C2C_VALIDATION.md#probe-free-r11-confirmation-result) passed a normal probe-free Direct boot and 60 seconds of guarded idle with a stable panel and quiet audio. This records the image at the time of confirmation. Preserve this evidence and the completed qualification captures.
    - [Historical gates and consolidation findings](docs/M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review) cover physical I2S and LCD continuity, actual interrupt masking and absolute interrupt latency, unexplained timing peaks, the isolated short note, and production runtime fault handling. Apply the current B3C scope below, complete functional hardware qualification and obtain separate approval before production audio activation. Future lab writes use the approved app-only procedure with the existing recovery backups.
    - [B3C-RESUME-001](docs/B3C_RESUME_001_RESULTS.md) prepared a development-only Direct/Local NOJU candidate with manual UART notes, edits, volatile recall and PANIC. Both offline builds and targeted host checks passed. The approved OTA 1 app-only write and subsequent R11 UART smoke passed, including live control markers and acknowledged shutdown. The supervised run confirmed responsive touch during full redraw, audible continuity, PANIC and clean shutdown. [Supervised development accepted](https://github.com/fredmerk/tulipcc/issues/20#issuecomment-8147984999). External measurements are now optional P3 work.
- M1-012B4 covers USB and MIDI ownership. Formal qualification follows B3C-1 and B3C-2. Only the [supervised R11 path](#supervised-r11-play) can bring limited input integration forward with separate approval.
- M1-012B5 covers combined startup and failure handling after B4. [R11-RUNTIME-001](docs/R11_RUNTIME_001_RESULTS.md) addressed UI supervision in software. Verify the normal combined owner response on hardware before production audio activation. Preserve service task affinities, validate confirmed release and retention, and keep AMY file operations deferred against the technical debt prerequisites.
- M1-012C: hardware validation. Flashing requires explicit approval.
- Native C replaces embedded MicroPython boot, launch and bindings on both supported targets. The build and test tooling still uses host CPython.
- Retain only necessary components. Keep Windows audio, MIDI, UI and ESP32 build working at each merge.

### MicroPython dependency retirement

Complete with human acceptance. Native Windows x86-64 and ESP32-S3 TULIP4_R11 build and run independently of MicroPython and TinyCC. Clean-build validation remains a 1.0.0 acceptance requirement. Windows Miniaudio and WinMM lifecycle qualification and the R11 B3C, B4 and B5 qualification and activation gates remain open.

- **A. Historical reference preservation.** Complete with human acceptance in `bdcf5fff`. The [legacy Tulip source references and build manifest](docs/LEGACY_TULIP_BUILD_MANIFEST.md) records exact pins, bootstrap inputs, provenance and the limits of earlier build evidence.
- **B. Exact LittleFS extraction.** Complete. Native R11 and its storage checks use four byte-identical `lfs2` files from the pinned MicroPython source, with the original compile flags, disk-format behavior and license. Legacy R11 retains its original source paths. The final ELF review accounted for the native image differences. See [source identity, storage regressions and R11 artifact review](docs/MICROPYTHON_RETIREMENT_B_RESULTS.md).
- **C. Native R11 SDK defaults.** Complete with human acceptance. Native R11 reads byte-identical copies of the two pinned defaults from its board directory. Input order, configuration precedence, legacy paths and activation defaults are preserved. Native and legacy R11 builds produced byte-identical configurations and firmware before and after the change. See [Stage C validation](docs/MICROPYTHON_RETIREMENT_C_RESULTS.md).
- **D. Clean-clone independence validation.** Complete with human acceptance. Native Windows Debug and Release and native TULIP4_R11 built from the accepted Stage C revision with only AMY initialized. Compiler prerequisites, linker inputs, runtime symbols and focused native checks were verified. The operator passed both playback-dependent tests using the isolated Windows Release executable. See the [Stage D results](docs/MICROPYTHON_RETIREMENT_D_RESULTS.md). Clean native build independence remains a 1.0.0 acceptance requirement alongside target qualification.
- **E. Legacy build and submodule retirement.** Complete. Active legacy build entry points, CI bootstrap paths and the MicroPython gitlink are retired. Historical references, build records and attribution are preserved.
  - **E1 and E2.** Complete with human acceptance. The [MicroPython recovery record](docs/MICROPYTHON_RETIREMENT_E1_E2_RESULTS.md) documents the verified backup and restore procedure. The retained platform probe passed using native R11 metadata in the AMY-only checkout. AMY and LVGL standalone probes remain tied to their historical validation records.
  - **E3.** Complete after final integration review. Native TULIP4_R11 is the default firmware build. The legacy platform build entry points and Linux CI job are retired. Windows Debug and Release built successfully, and before/after R11 firmware and effective configuration were byte-identical. See the [Stage E3 results](docs/MICROPYTHON_RETIREMENT_E3_RESULTS.md).
  - **E4.** Complete with human acceptance. The MicroPython gitlink, nested bootstrap and unused binding infrastructure are retired. The verified recovery archive, original modified checkout, native LVGL, configuration, dependency pins and license records are preserved. See the [Stage E4 retirement results](docs/MICROPYTHON_RETIREMENT_E4_RESULTS.md).
  - **E5.** Complete with human acceptance. Windows Debug and Release and both R11 profiles passed from a fresh AMY-only checkout. Both Windows configurations passed all seven smoke tests, including playback. See the [clean-checkout validation and retirement summary](docs/MICROPYTHON_RETIREMENT_E5_RESULTS.md).

## M2 — Simple architecture and robustness

- [M2-001A execution model](docs/architecture/EXECUTION_MODEL.md) maps Windows and ESP32-S3 contexts, queues and deadlines and proposes a minimal model with AMY and one active instrument. Historical analysis followed by the integrated lifecycle sections.
- [M2-001B Windows MIDI baseline](docs/M2_001B_RESULTS.md) completed with synthetic RX/TX and real WinMM TX runs, queue losses, latency and polling wake counts. Control polling measured with a harness stand-in. Physical RX traffic and render deadlines remain unmeasured. Native Debug and MIDI queue tests passed.
- [M2-001C event-driven Windows MIDI RX](docs/M2_001C_RESULTS.md) completed. Shared notification and drain protocol, loss recovery, shutdown priority and failure fallback validated. Idle control wakes and synthetic RX latency decreased. Native Debug and Release, all seven smoke cases in each configuration, and MIDI queue tests passed.
- [M2-001D event-driven Windows MIDI TX](docs/M2_001D_RESULTS.md) completed. TX work notifications, bounded worker fairness, nonblocking producer contention and failure recovery validated. Idle worker wakes and real WinMM submission latency decreased. Producer notification cost measured. Native Debug and Release, all seven smoke cases in each configuration, real-port idle shutdown and MIDI queue tests passed.
- [M2-001E Windows lifecycle](docs/M2_001E_RESULTS.md) is complete and received human acceptance. The readiness and shutdown correction preserves the 28 FPS frame cadence. All 11 focused cases passed, and the operator passed both Windows Release playback cases. The documented Miniaudio and WinMM limitations remain open for release qualification.
- [NOJU-001D3B3A Windows MIDI input switching](docs/NOJU_001D3B3A_RESULTS.md) is accepted for offline development. The original candidate staging was superseded by D3B4B. Physical two-device switching remains unverified.
- [NOJU-001D3B3B MIDI input selection in the Windows popup](docs/NOJU_001D3B3B_RESULTS.md) has human acceptance with a physical Arturia KeyStep. The popup reports the acknowledged assignment, pending changes and failures. Physical two-device switching remains open.
- **NOJU-001D3B4A — physical diagnosis accepted.** Native PnP qualification passed all three diagnostic scenarios on Windows with the KeyStep. [Approved lifecycle contract](docs/architecture/EXECUTION_MODEL.md#midi-and-instrument-lifecycle) · [D3B4A physical results](docs/NOJU_001D3B4_RESULTS.md#d3b4a-final-physical-results)
- **NOJU-001D3B4B — sequential input switching accepted.** The operator accepted physical transitions with one Arturia KeyStep. Physical two-device qualification remains open. The Windows worker uses one input handle and one assignment snapshot. Opening a replacement waits for musical release and confirmed retirement. D3B4C added native removal handling. [Behavior and validation](docs/NOJU_001D3B4_RESULTS.md#d3b4b-sequential-switching)
- **NOJU-001D3B4C — Windows removal handling, physical behavior accepted.** A matching native interface removal gates MIDI reception and wakes the control owner for musical release. Physical two-device qualification remains open. Refresh updates the catalog. Reconnection requires explicit assignment. [Validation and operator procedure](docs/NOJU_001D3B4_RESULTS.md#d3b4c-native-removal-handling)
- [M2-001F ESP32-S3 MIDI ingress](docs/M2_001F_RESULTS.md) received human acceptance for offline development. Synthetic UART, USB and local input validated parser ownership, complete-message merging, recovery from loss and shutdown. Focused Windows host tests and native R11 compilation passed. Formal hardware qualification remains with M1-012B4.
- [M2-001G ESP32-S3 MIDI TX](docs/M2_001G_RESULTS.md) received human acceptance for offline development. Synthetic transports validated queue ownership, destination fairness, completion and buffer retention. The host suite, notification and stale-completion mutation checks, Windows MIDI and M2-001F regressions, and native R11 compilation passed. Formal hardware qualification remains with M1-012B4.
- M2-001H: validate ESP32-S3 native lifecycle and UI notification integration. Measure audio and scanout on hardware before changing task placement or timing.
- [CLEAN-BASELINE-001](docs/CLEAN_BASELINE_001_RESULTS.md) was [accepted](https://github.com/fredmerk/tulipcc/issues/25#issuecomment-8152288501) and integrated at `257796d8` with expanded Windows software coverage. Physical acceptance gates remain open.
- Completed development tooling: the [Windows native coverage pilot](docs/WINDOWS.md#windows-measured-scope-coverage-pilot) received human acceptance. At least 80% line coverage of first-party testable native code remains a long-term, non-blocking objective.
- The [Windows quick-win task](docs/WINDOWS.md#accepted-windows-quick-wins) is complete and received human acceptance. It propagates fatal SDL texture-lock errors through normal cleanup and adds regressions for MIDI loss release and partial WinMM startup cleanup. The operator's final Windows measured-scope run recorded 42.9% line, 32.6% branch and 53.9% function coverage with all seven smoke cases passing.
- The [native Windows graphics build cleanup](docs/WINDOWS.md#native-graphics-build-inputs) is complete and received human acceptance. The native Windows build omits the unused legacy raster and u8g2 inputs. The operator passed all seven smoke cases with zero skips. The measured scope at that milestone is 53.5% lines, 37.8% branches and 65.5% functions across 13 files.
- Clear module ownership and one-way dependencies: applications -> services -> core/platform interfaces -> hardware implementations. No circular dependencies; keep only boundaries with a real purpose.
- Consistent error reporting, propagation and recovery; explicit resource ownership and cleanup. No blocking, allocation or logging in time-critical audio paths unless measured and justified.
- Define and measure audio deadlines, sustained throughput, MIDI queues, display responsiveness and memory budgets under representative and stress workloads. Record underruns, overruns, queue losses and worst observed times. Guarantee required throughput within a defined operating envelope; do not claim guarantees from averages alone.
- Reuse and re-triage existing audit findings for retained code. Fix relevant defects; avoid unrelated rewrites.
- [Technical debt register](docs/TECHNICAL_DEBT.md) records deferred native activation prerequisites and links the detailed milestone and audit evidence.
- Review the native MIDI CC double dispatch on channels with a mapping and no instrument. Both AMY and the connector fallback currently dispatch those mappings. [M1-009B mapping evidence](docs/M1_009B_RESULTS.md#validation)
- [NOJU-ARCH-001](docs/NOJU_ARCH_001_RESULTS.md) is accepted. Keep instrument policy and the original sounds in NOJU, with bounded voice editing and render synchronization in shared AMY. See NOJU-LIVE-EDIT-001 for current edit behavior. R11 gates remain in force.

- [ROBUSTNESS-001](docs/ROBUSTNESS_001_RESULTS.md) is accepted for offline development. Final Full failed only on the existing PNG inventory discrepancy. Validate control batches and short MIDI frames before mutation. Startup may recover one independent NOJU value in memory after structural validation. Existing hardware gates remain open.
- [PRESET-001](docs/PRESET_001_RESULTS.md) is accepted. [PRESET-ASYNC-001](docs/PRESET_ASYNC_001_RESULTS.md) addresses the historical synchronous Windows peak of 139 ms. [#12](https://github.com/fredmerk/tulipcc/issues/12) is accepted in software scope. R11 flash interference, timing and power loss remain unqualified. NOJU-LIVE-001 adds Windows live selection, Program Change and named user sounds. MIDI preferences remain separate. Interchange remains outside scope.

### QA validation automation

- **QA-001A accepted.** [Audit and timings](docs/QA_001A_RESULTS.md).
- **QA-001B1 accepted.** [Test selection and evidence](docs/QA_001B1_RESULTS.md).
- **QA-001B2 accepted.** [PowerShell validation profiles and review evidence](docs/QA_001B2_RESULTS.md).
- **QA-001C.** Expand coverage using existing harnesses and comparable denominators.
- **QA-001D.** Extend deterministic simulation where gaps remain.

## M3 — Measured optimization (after M1 and M2)

- MATH-001: profile retained audio and graphics code; identify expensive repeated operations, mathematical simplifications and block/SIMD candidates. Assess ESP-DSP and ESP32-S3 PIE/FPU and existing AMY/LVGL routines.
- Only implement portable primitives and target-specific variants where measured gains justify them. Preserve numeric format, precision, saturation and audio quality; validate against reference C and measure worst observed execution time. Check licenses before introducing dependencies.
- Keep this task deferred until native migration and error handling are complete. Optional accelerations do not block 1.0.0 if throughput requirements are met. Hardware-specific work requires hardware measurements.

## M4 — Modula 1.0.0 (native Windows and TULIP4_R11)

Release one product version for both targets. Apply the [playable contract](#playable-behavior-required-on-both-targets) to NOJU using the static module API, serialized control ownership and responsive LVGL interface. The following milestones retain detailed acceptance evidence and outstanding checks.

### Required milestones and dependencies

1. **Windows audio lifecycle.** The Windows Miniaudio helper retirement is complete and received human acceptance. Focused glue tests passed, and the operator passed both Release playback cases, including close during a held note. Synchronous Miniaudio driver startup and teardown, including the internal join and its unchecked wait result, remain open for release qualification. Preserve responsive cancellation, bounded failure reporting and explicit retention when quiescence is unconfirmed. [Validation and remaining Miniaudio requirements](docs/TECHNICAL_DEBT.md#windows-miniaudio-lifecycle)
2. **Windows WinMM lifecycle.** The software correction is complete and received human acceptance. Main coordinates readiness, traffic quiescence, and shutdown using the existing message-aware waits. The worker retains ownership until port release is confirmed. The final concurrency regressions and both operator Release playback tests passed. Physical WinMM input and output device qualification remains a Modula 1.0.0 release prerequisite. [WinMM lifecycle results and limits](docs/TECHNICAL_DEBT.md#windows-winmm-lifecycle)
3. **Presets for the first native instrument.** Keep the existing static NOJU module and AMY engine. NOJU is the provisional public name pending name review. [NOJU-001B1](docs/NOJU_001B1_RESULTS.md) is accepted for development. The native builds exclude the inherited factory bank and load an independently authored startup sound. [NOJU-001B2](docs/NOJU_001B2_RESULTS.md) is accepted for development. The operator passed both Windows Release playback cases and accepted all four original sounds. B2 adds idle recall on the control owner. [NOJU-001C1](docs/NOJU_001C1_RESULTS.md) is accepted for development. It adds owner-side live pan and parameter readback with the NOJU dependency boundary preserved. [NOJU-001C2](docs/NOJU_001C2_RESULTS.md) is accepted for development. It adds live tone levels and low-pass cutoff and resonance. The operator passed both Windows Release playback cases and accepted 100 ms smoothing, the delayed sweep, and the original preset releases. [NOJU-001C3](docs/NOJU_001C3_RESULTS.md) is accepted for development. It adds oscillator and envelope parameters with the documented idle-only restrictions. The operator accepted all four listening examples with the existing presets and passed both Windows Release playback cases. [NOJU-001C4](docs/NOJU_001C4_RESULTS.md) is accepted after the operator passed both Windows Release playback cases. C4 consolidates the parameter contract, validates the combined host workload, and records the outstanding R11 requirements. [NOJU-001D1](docs/NOJU_001D1_RESULTS.md) has operator visual and Windows Release playback acceptance. [NOJU-001D2](docs/NOJU_001D2_RESULTS.md) has physical MIDI, musical and ergonomic acceptance and passed both Windows Release playback regressions. At D2 all 24 controls and built-in preset selection use owner readback. [NOJU-GAIN-001](docs/NOJU_GAIN_001_RESULTS.md) completed the accepted offline Windows gain-staging assessment within the tested scope. Keep the current gain structure and original presets. Physical audio qualification and the occasional Windows crackles remain open. Validate audible startup and recall on both targets at final acceptance. Verify exclusion of unresolved preset data from the distributed source and binary packages. Keep AMY file hooks, file transfer and dumps inactive. The [NOJU-UI-001 design reference](docs/design/NOJU_UI.md) records the visual direction and native rendering constraints. [Native naming cleanup](docs/NOJU_NAMING_CLEANUP.md) is accepted after both Windows Release playback cases passed and all four listening renders matched byte for byte.
4. **R11 runtime fault handling (offline B5/M2-001H work).** [#23 software evidence](docs/R11_RUNTIME_001_RESULTS.md) was [integrated](https://github.com/fredmerk/tulipcc/issues/23#issuecomment-8150955180) at `b4ab6616`. Qualify terminal UI stop, confirmed release or retention and overload recovery of the active sound on the normal R11 path before production audio activation.
5. **R11 B3C qualification.** Close B3C-1 and B3C-2 with the linked evidence and human review, including the B3B2 reconciliation and standalone fault results. Reuse the accepted development captures and complete the remaining integrated physical checks under the agreed workload and compatibility envelope. Check playback continuity, silence after faults, display stability and touch response on the board using observation, listening and software traces. Review software timing peaks against deadlines and explicitly assess the isolated short note. Keep storage coexistence, heap, timing and lifecycle criteria. Preserve the approved app-only lab procedure and verified recovery backups. [Open B3C gates](docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)
6. **R11 native USB and MIDI (B4).** Begin formal B4 qualification after full B3C acceptance. The [experiment](#supervised-r11-play) may integrate the single USB input earlier only with separate approval. Reuse M2-001F/G for the supported UART and USB MIDI paths, with actual USB host/client readiness and confirmed transport completion. Validate disconnect, loss, overload, stop/restart, source-specific note release, overlapping notes and sustain. Keep file-capable messages blocked. Qualify supported USB devices and MIDI I/O on R11, including execution-time and contention measurements under load. Host preparation can reuse the existing synthetic evidence. Physical integration needs a board and the supported peripherals. [Ingress prerequisites](docs/M2_001F_RESULTS.md#m2-001g-and-b4-prerequisites), [TX prerequisites](docs/M2_001G_RESULTS.md#b4-prerequisites)
7. **R11 combined acceptance (B5/M1-012C).** Early supervision for [experimental play](#supervised-r11-play) gives no B5 acceptance. After B4, validate the normal startup and shutdown sequence with the supported services active, including orderly stop, first-fault reporting, USB/MIDI producer quiescence, and confirmed release or retention with storage and display present. Complete the board acceptance for NOJU playback, presets, touch and UI responsiveness. Preserve the B5 production-audio blocker until the normal owner path is accepted. Flashing and production audio activation each require separate approval. Keep USB host, external MIDI and OTA confirmation subject to their existing readiness and activation gates.
8. **Compatibility, installation and recovery.** Draft the support matrix and procedures offline. Publish the Windows versions and audio/MIDI device configurations actually qualified. For TULIP4_R11, publish supported board and chip revisions, flash/PSRAM, security settings, bootloader and partition layout, compatible original Tulip images and storage formats. Verify image integrity, length and slot fit. Demonstrate backed-up, reversible installation with interrupted-install and failed-first-boot recovery, rollback or return to compatible Tulip even when Modula cannot boot, and preservation or verified restoration of supported user data. State compatibility limits, data-loss risks and backup requirements, and obtain explicit acceptance before installation. Exercise the procedure on approved representative hardware before end-user activation. [Installation and recovery prerequisites](docs/TECHNICAL_DEBT.md#end-user-installation-and-recovery)
9. **Dual-target release candidate.** Mandatory pre-tag stabilization remains open. [STABILITY-001B](docs/STABILITY_001_RESULTS.md#stability-001b-targeted-stabilization) has human acceptance for the host test correction. [Xtensa compiler crashes](docs/TECHNICAL_DEBT.md#xtensa-compiler-crashes-unresolved) remain unresolved. Reproduce both builds from a clean checkout using the recorded pins, toolchain versions, build commands and target configurations. Require complete [MicroPython build independence](#micropython-dependency-retirement) for native Windows and TULIP4_R11 and their required native checks. Record version, Git SHA, dirty state, target and distributable artifact checksums. Tie the Windows and R11 acceptance evidence and installation/recovery sign-off to the candidate artifacts. Review the source and binary inventories, exact provenance, bundled assets, notices and redistribution obligations for both artifacts. Clear licensing blockers and unresolved critical defects on the supported configurations. Obtain human approval before setting `VERSION` to `1.0.0`, tagging `v1.0.0` or distributing either artifact. Reproducibility and license inventory work can start offline. [License release policy](docs/audit/LICENSE_POLICY.md), [third-party notices](THIRD_PARTY_NOTICES.md)

No oscilloscope, logic analyzer, optical probe or equivalent external timing setup is required for Modula 1.0.0. Offline implementation, host fault tests, compatibility documentation and release preparation can proceed independently. Native audio stays disabled by default pending explicit production approval.

### Additional Modula 1.0.0 requirements

- **D3B5 — Persistent MIDI preferences.** Modula owns the last successfully selected input and channel independently of NOJU. Prefer minimal versioned storage without a new framework. At startup automatically restore the channel and restore the input only when available and uniquely identifiable. Keep preferred and active assignments distinct. Show unavailable remembered devices disabled. Never silently substitute a different device. Explicit Unassigned clears the saved input preference.
- **NOJU-LIVE-001 — Live preset transitions.** Allow preset changes during playback. Transition sounding voices to the latest selection while preserving held notes, velocity, sustain, envelope continuity and subsequent Note Off. Avoid unintended retriggering and audible discontinuities. Keep six voices and 36 oscillators. Distinguish pending selection from the accepted target. Validate CPU, memory, render timing and listening behavior on both targets. [Live recall results and listening checklist](docs/NOJU_LIVE_001_RESULTS.md). Physical R11 qualification remains open. [Earlier NOJU-001D3A validation](docs/NOJU_001D3A_RESULTS.md)

### Optional and post-1.0.0 work

- M3 acceleration remains optional when the supported workload meets its deadlines. Reopen completed graphics optimization or coverage tooling only on evidence of a regression. The 80% line coverage objective remains long-term and non-blocking.
- Keep deferred AMY file operations, file-backed PCM, MIDI file transfer and dumps behind their existing ownership and deadline gates. They are outside the built-in preset scope. Continue legacy-only cleanup after 1.0.0 where it does not block the two native deliverables.
- After 1.0.0 stabilization, evaluate ESP-IDF 6.1 for API and firmware compatibility, audio/display timing, flash and RAM use, and retirement of the I2S backports. Dependency migration requires its own validation and human approval.

## M5 — Ambient machine

After both 1.0.0 targets are accepted, follow the [sequential product objectives](#sequential-product-objectives): first qualify internal static instrument modularity, then validate it with NONA. An autonomous instrument SDK remains optional later work under #26. Other instruments (FM, sampler, granular, MIDI controller), broader ESP32-S3 hardware support, local web interface, modulation and effects remain backlog ideas to prioritize separately after those gates. Extend the module API only for concrete requirements.

- **Deferred — Versioned component interfaces and compatibility handshake.** Review at the next module API architecture milestone, before introducing multiple instrument implementations. Track the product version, each component's version and the interface version it implements separately. Reuse the existing module descriptor and lifecycle for a minimal pre-activation check of interface compatibility and required capabilities. Apply the principle to instruments, hardware backends and graphical interfaces. Reject incompatible components explicitly before activation.

## Working rules

One task, one clear objective, a small change and evidence of validation. Prefer simple C and existing interfaces. No premature abstractions or optimizations. Audit and hardening documents are evidence, not competing plans. Preserve attribution, notices and dependency provenance. No automatic upstream release or deployment.

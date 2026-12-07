# Tulip hardening roadmap

Status: proposed implementation plan, 2026-12-07. Integration branch: `tulip-hardening`. Baseline reference: merge commit 47a1e8cdd4a9c01e5e2f06bf025cef913a0c3020, containing the documentary audit from `audit-baseline`. The [findings register](../audit/FINDINGS.md) contains 70 observations (including linked entries and license questions); the [test plan](../audit/TEST_PLAN.md) defines 47 procedures. Neither count means confirmed defects or executed tests. No production fixes or release approval are implied by this roadmap.

## Objective and scope

Make the existing Tulip platform robust, predictable, maintainable and demonstrably safe to use as the basis for future Modula work. Preserve its musical behavior, audio engine, platform support, public APIs and existing workflows unless a narrowly justified change is reviewed. Do not introduce Modula-specific UI or instruments here. Prefer small upstreamable fixes over a rewrite. Focus initial runtime validation on native Windows Desktop and TULIP4_R11 ESP32-S3; record other targets as untested where appropriate.

## Baseline and entry gates

- Retain the immutable reference above and the audit-baseline branch. Complete Batch A from [CODEX_AUDIT_MISSION.md](../audit/CODEX_AUDIT_MISSION.md) as a baseline-only operation on an isolated checkout of that reference/audit branch, or explicitly authorized equivalent unchanged reference. Keep original results separate from post-fix measurements; do not edit the historical mission to pretend it has run. Review/integrate evidence deliberately; no automatic merge of the audit branch.
- Record tool versions, exact gitlinks, staged/unstaged/untracked submodule changes, build flags, target, workload, fixture hashes and results. Windows native is the default local environment; no global configuration changes or WSL requirement.
- Run the existing syntax and license checks; verify actual CI results. External tools/sanitizers require exact provenance and license review and compatible tooling. Record blockers rather than install unapproved tools or hide failures.
- Before a specific functional change, obtain a failing baseline test or reviewed source proof of the defect, affected target and planned regression test. If a target test cannot yet run, mark the change unvalidated; do not integrate as a verified fix. A global unfinished audit does not prevent preparation of a focused patch.
- Start H4 minimal diagnostics in parallel with P0 investigations H1/MEM-001 and H5/SEC-001, SEC-002. Do not delay security work until all other tracks finish. Instrumentation must itself be tested and measured.

## Workstreams and primary ownership

Every original finding ID is assigned once below. Cross-track review and tests may overlap; this is a planning assignment, not a severity reassessment or a closure. Linked CODE-005 and AUD-006 retain their identities and follow their parent remedies.

| Track | Primary finding IDs | Planned branch (create only when needed) | Dependencies |
|---|---|---|---|
| H1 Native Memory Safety | MEM-001, MEM-002, MEM-003, MEM-004, MEM-005, MEM-006, MEM-007, MEM-008, MEM-009, CODE-002, CODE-005, AUD-004 | hardening/memory-safety | Targeted baseline/proof; H4 as needed |
| H2 Concurrency & Messaging | CODE-001, CODE-003, CODE-004, MIDI-001, MIDI-002, MIDI-003, MIDI-004, AUD-006, BUILD-001, EXC-006, GFX-002, GFX-003, LIFE-007 | hardening/concurrency | H1 buffer/ownership contracts, H4 queue instrumentation |
| H3 Application Lifecycle | LIFE-001, LIFE-002, LIFE-003, LIFE-004, LIFE-005, LIFE-006, LIFE-008, EXC-001, EXC-002, EXC-003, EXC-004, EXC-005, ARCH-002, AUD-001 | hardening/app-lifecycle | H1 allocation/ownership contracts; H2 callback and cancellation contracts; H4 counters |
| H4 Diagnostics & Observability | PERF-001, GFX-006 | hardening/diagnostics | Baseline configuration and measurement protocol |
| H5 Security & Robustness | SEC-001, SEC-002, SEC-003, SEC-004, SEC-005, SEC-006, SEC-007, SEC-008, SEC-009 | hardening/security | Targeted source/mock baseline; H1/H2 contracts where relevant, no full-track dependency |
| H6 Performance & Determinism | GFX-001, GFX-004, GFX-005, AUD-002, AUD-003, AUD-005 | hardening/performance | H4 measurements and relevant H1–H3 fixes; H5 for network workloads |
| Cross-cutting: build and licensing | ARCH-001, LIC-001, LIC-002, LIC-003, ASSET-002, ASSET-003, ASSET-004, ASSET-005, ASSET-006, ASSET-007, ASSET-008, ASSET-009, ASSET-010, ASSET-011 | Reviewed focused changes, no automatic branch creation | Applies throughout |

## H1 — Native Memory Safety

Offline source-derived candidate patches and remaining work: [H1_MEMORY_PLAN.md](H1_MEMORY_PLAN.md). Isolated hunk harness passed on Linux; no production patch or target validation yet. See LOCAL_VALIDATION.md.

Goals: correct widths, validated bounds before narrowing, overflow-safe lengths, deterministic allocation/error cleanup and explicit ownership. Begin with MEM-001 screenshot output size contract, then MEM-009 Desktop calloc semantics and MEM-002 PNG state cleanup. Review exact library contracts and all affected call sites before patching. Address malformed inputs, partial initialization and native/Python exception boundaries in small patches. AUD-004 requires the enabled build-path and AMY pin policy review.

Validation: T-MEM-01–07, T-MIDI-02, relevant T-AUDIO-04; native Windows sanitizer feasibility, targeted host harnesses and ESP32 allocation checks. Exit: no invalid accesses, undefined behavior or outstanding allocations in covered cases; valid input behavior retained; target limitations recorded. Do not infer platform-wide memory safety from isolated tests.

## H2 — Concurrency & Messaging

Offline producer/consumer review and sequential protocol model: [H2_CONCURRENCY_PLAN.md](H2_CONCURRENCY_PLAN.md). Six synthetic model tests passed; actual parser synchronization and target concurrency remain unverified.

Goals: inventory actual producer/consumer contexts, specify queue ownership, publication and overflow semantics, then fix MIDI/SysEx and scheduler notification loss. Decide synchronization only after tracing task/ISR contexts; volatile alone is not synchronization. No allocation, logging, unbounded waits or blocking locks introduced in real-time/ISR paths. Preserve supported MIDI ordering and explicit overload recovery; separate lost data from lost notifications. Validate BUILD-001 reachability before changes; AMY changes need separate approval.

Validation: T-MIDI-01–06, T-UI-02, T-LIFE-07, T-BUILD-02. Exit: zero nominal message corruption, duplication and loss under agreed workloads; counted and documented overload behavior, recovery, bounded callback work, no stale callbacks. Test on host and target where applicable.

## H3 — Application Lifecycle

Goals: explicit resource ownership, readiness and failure-atomic startup; idempotent close; exception-safe teardown and rollback; reusable sequence resources and application-scoped callback lifecycle. Determine native LVGL binding finalizers and keypad ownership before deletion; preserve intentionally backgrounded audio. Avoid introducing a framework or changing public APIs without need.

Validation: T-LIFE-01–07, T-BUILD-05, T-AUDIO-01, T-MEM-05. Exit: 1000 launch/switch/close cycles, 300+ sequential sequence creations, injected failures and deferred callbacks without cumulative live resource growth, invalid accesses or unusable launcher. Readiness checks must reflect actual initialization, not fixed sleeps alone.

## H4 — Diagnostics & Observability

Current offline preparation and pending target validation are tracked in [LOCAL_VALIDATION.md](LOCAL_VALIDATION.md). Source reuse review and proposed snapshot API: [DIAGNOSTICS_CONTRACT.md](DIAGNOSTICS_CONTRACT.md). Host-only footprint budget review and CSV/JSON export are available; target capture and CI integration still pending.

Permanent footprint tracking is part of H4 and applies to all tracks: see [diagnostics design](DIAGNOSTICS_DESIGN.md) and [footprint history](footprint/README.md). Preserve the historical baseline, capture comparable target/profile snapshots before functional changes and at integration milestones, and review meaningful growth. Reduction is a goal, not a reason to compromise safety or functionality. Host-only capture must not add firmware overhead. Runtime telemetry remains opt-in. The initial collector records artifacts; automated CI and section/runtime metrics are planned.

Goals: opt-in, bounded instrumentation with explicit metric units, ownership, snapshot and reset semantics. Begin with measurement of scheduler occupancy/high-water/failures, MIDI losses, monotonic timing, heap by capability, actual VSYNC and audio deadline/error counters. Define nominal versus overload workloads. Use existing facilities where valid; do not invent hardware underrun counts from software write failures. Counters must be safely published across tasks/cores; no synchronous logging, dynamic allocation or display updates in critical paths. Separate collection from UI, provide a lightweight readout/export first; a Diagnostics app is optional later, not a prerequisite.

Validation: T-UI-01–04, T-AUDIO-02/03/05, T-MIDI-03, T-LIFE-01, PERFORMANCE_BASELINE.md. Exit: repeatable metrics, defined accuracy and instrumentation overhead, no measured unacceptable audio/timing regression, default production behavior unchanged with instrumentation disabled. Never represent simulated values as measurements.

## H5 — Security & Robustness

Goals: authenticated TLS, verified and bounded updates, safe archive handling, predictable recovery, service/credential review. Prioritize SEC-001 and SEC-002 source/config review and local mock tests. Define trust roots, clock/error behavior, signed manifest and firmware/system compatibility before OTA implementation. Do not assume effective secure boot or rollback from source defaults. Use isolated authorized test endpoints and dummy credentials; never test against upstream production services. No eFuse writes or hardware flashing without separate authorization and recovery plan. Do not weaken authentication as a workaround.

Validation: T-SEC-01–07. Exit: verified peer identity, rejected invalid/unauthorized updates in covered tests, confined file operations, bounded network resources, recovery evidence, documented effective hardware protection state and unresolved limitations.

## H6 — Performance & Determinism

Goals: establish a repeatable reference before optimization; reduce measured scheduler delay, touch latency, rendering jitter and audio deadline misses while preserving musical behavior. Use fixed workloads, actual sample rate/block size and clocks; capture p50/p95/p99/max and sample counts. Do not change priorities, affinities, DMA or locking strategy based on intuition. Preserve supported Linux/macOS/Web/other targets as far as possible; report unvalidated platforms.

Validation: T-UI-01–04, T-AUDIO-02–05, system endurance. Exit: agreed nominal workload with proposed physical touch-to-display p95 <=50 ms, zero observed nominal audio underruns, no regressions in memory/MIDI/lifecycle or audio quality, documented overhead and overload behavior. 100 controlled boots and 72-hour soak are proposed later readiness targets, not claims or mandatory prerequisites for every small PR.

## Dependencies and milestones

```mermaid
flowchart TD
 B[Baseline and targeted proof] --> H4[H4 Diagnostics]
 B --> H1[H1 Memory safety]
 B --> H5[H5 Security P0]
 H4 --> H2[H2 Concurrency]
 H1 --> H2
 H1 --> H3[H3 Lifecycle]
 H2 --> H3
 H4 --> H3
 H4 --> H6[H6 Performance]
 H1 --> H6
 H2 --> H6
 H3 --> H6
 H5 --> G[Reviewed integration and readiness]
 H6 --> G
 H3 --> G
```

Arrows describe required contracts/evidence, not a demand to complete entire workstreams before starting another. Cross-cutting licensing and build checks apply to every milestone.

| Milestone | Deliverable | Gate |
|---|---|---|
| M0 — Prepare | Roadmap, agent rules, unchanged baseline and test inventory | Human review; local checks/results still pending |
| M1 — Evidence and P0 | Minimal diagnostics design, baseline harnesses, MEM-001 and SEC-001/002 investigation | Reproduction or source proof; targeted tests and reviewed patches |
| M2 — Core safety | H1/H2/H3 incremental fixes | Focused regression evidence; Windows and ESP32 builds for shared C changes before verified integration |
| M3 — Robustness and performance | H5 remaining work, H6 measurements and optimizations | Security mocks/recovery evidence; fixed workload comparisons |
| M4 — Stabilization readiness | Reviewed integration, endurance results, legal clearance | No unresolved critical findings or licensing obligations in distributed scope; explicit release authorization and actual release workflow gate |

## Branch and change policy

- Keep main unchanged unless the user explicitly authorizes a reviewed merge. Keep tulip-hardening as integration branch; create focused branches from its current reviewed tip as needed. Documentation-only planning may be committed directly to tulip-hardening when requested. Preserve audit-baseline and exact reference history.
- One coherent cause/fix per change; link finding IDs and test IDs, describe behavior before/after, target coverage, failure modes, compatibility, license impact and rollback. Avoid unrelated formatting/refactors. Prefer tests before fixes; do not merge on a hypothetical pass.
- Do not silently update submodule pins or upstream services. Changes to AMY/MicroPython require explicit separate approval and reproducible fork/upstream workflow, with no autonomous upstream PR submission or merge. Preserve attribution.
- Keep upstream automatic release/deploy instructions informational only. Inspect fork workflow triggers before any merge that might publish; no publication without explicit authorization, legal clearance and implemented release gate. Passing development inventory CI is not clearance.
- Use Markdown and GitHub issues only as needed; no extra framework. Do not create dozens of issues automatically. Keep FINDINGS.md the evidence register, TEST_PLAN.md the test contract, TEST_RESULTS.md the evidence log, PERFORMANCE_BASELINE.md measured data. This roadmap is workstream ownership, dependencies and milestones; do not duplicate results.

## Definition of done for an individual fix

1. Root cause, exact source revision and affected target established; accepted behavioral contract and license status documented.
2. Minimal reviewable patch, tests and expected failure behavior; no unapproved dependency updates.
3. Before/after regression results or reviewed source proof plus targeted executable validation. Relevant existing tests and builds pass; unavailable tests explicitly blocked. Desktop does not replace ESP32 timing verification.
4. No silent loss, unexpected audio regression, new critical defect, or license regression; rollback feasible.
5. Update finding and test evidence with exact commands/results and commit references. Mark fixed only with sufficient verified evidence; otherwise candidate/unvalidated or blocked. Human authorizes merge/release.

## Initial queue (not started)

- H0 baseline checks from Batch A, without production changes; verify license inventory and CI. ARCH-001 belongs here.
- H4 design metrics and snapshot API, instrumentation budget and opt-in build behavior.
- H1/MEM-001 verify LodePNG contract and design minimal type-safe fix + test; H1/MEM-009 and MEM-002 next.
- H5/SEC-001 and SEC-002 review effective configuration and prepare isolated tests in parallel.
- Keep unresolved licensing evidence and actual release gate implementation visible; no distribution clearance.

No implementation, new branch, issue, build, test, flash or release was performed by creating this document.

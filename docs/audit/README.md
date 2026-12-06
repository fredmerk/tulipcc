# Baseline audit

Reference: 92ec036ffab27ed3c5bbaf1a13431ac3ee2ccbe8 (Windows integration merge). Scope: Tulip firmware, native Windows Desktop, shared C/Python, build system and all distributed dependencies/assets. Other targets and services are included in license inventory and architecture mapping; runtime testing initially focuses on TULIP4_R11 and Windows.

Order: (1) provenance and license inventory, (2) architecture and build reproducibility, (3) code and security review, (4) performance measurement, (5) prioritize findings and review exit criteria. No application fixes during this phase. Use separate branches for remediation.

Reports: [licenses](LICENSE_AUDIT.md), [architecture](ARCHITECTURE_AUDIT.md), [code](CODE_AUDIT.md), [security](SECURITY_AUDIT.md), [performance](PERFORMANCE_BASELINE.md), [findings](FINDINGS.md).

Exit criteria: scope and exclusions documented; dependency inventory reviewed; critical paths reviewed; baseline measurements recorded or explicitly blocked; findings triaged with evidence and validation plans. Unresolved licensing questions block affected distribution. Audit completion is not certification.

Local builds and hardware tests require a developer's Windows machine and board. Record logs and exact revisions; do not commit secrets, private data or generated binaries.

## Handoff

Source review consolidation: [architecture](ARCHITECTURE_AUDIT.md), [findings](FINDINGS.md), [47 planned tests](TEST_PLAN.md), [local execution mission](CODEX_AUDIT_MISSION.md), [results register](TEST_RESULTS.md). Source-only review is not exhaustive; licensing, effective configuration and runtime validation remain open. No merge or release authorization.

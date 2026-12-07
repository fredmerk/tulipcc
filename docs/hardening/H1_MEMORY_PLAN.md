# H1 — native memory safety preparation

Status: offline candidate patches, not applied to production. Reference 116ad94de1914ac3b2b0b6b0e71784656177f210; inspect source again before applying. No finding closed. Use separate authorized implementation branch, baseline test first, then apply one candidate at a time. Preserve upstream notices and no dependency changes.

## Prepared candidates

- candidates/H1-MEM-001-002.patch: display.c screenshot encode output uses size_t, checks encoder return and output size before narrowing to the uint32_t write_file API, initializes output pointer and cleans LodePNG state. Exact pinned lodepng.c:5840 onward writes size_t through output pointer, initializes outputs; lodepng_state_cleanup:5093 frees both color states; allocator hooks:76–98 use malloc_caps/free_caps. This is intentionally a partial screenshot safety fix, not complete exception-safe teardown. Palette add errors, allocation failure, VFS exceptions/short writes, region clipping and display_stop synchronization remain separate follow-up. Existing function returns void; silently skipping failed output is not final error-reporting policy. Review behavior with maintainer before integration.
- candidates/H1-MEM-009.patch: Desktop calloc_caps (polyfills.c:113–120) uses calloc with size_t operands and a checked product. ESP branch unchanged. Desktop alignment argument remains ignored as before: verify actual alignment requirements of LVGL/display buffers separately. Zero-size result follows C allocator contract. Does not fix allocator failure handling at caller sites.
- Candidate patch files are exact source-derived unified diffs, not applied. The isolated host harness extracts the exact added hunk bodies (not full functions and not applied to production files), uses stubs for screenshot encoder/write/free/state functions and the actual host allocator for calloc. It cannot prove real LodePNG/MP/ESP32 behavior.

## Further H1 work, ordered

| Finding | Source proof / next step | Regression |
|---|---|---|
| MEM-003 | modtulip.c:1017–1042,1335–1360: signed file_size result assigned to uint32_t, allocation/read unchecked, decode error logged but image still used. Establish file_size/read_file contract, exception cleanup, checked dimensions/products and explicit errors; do not allocate from unvalidated file length. | T-MEM-03, synthetic empty/truncated/malformed files, simulated short reads, OOM, dimension boundary |
| MEM-004 | modtulip.c:1059 onward: line_no narrowed before indexing V_RES arrays, including separate scroll setters. Inspect every setter and public reset contract; validate signed range first. | T-MEM-04, first/last and invalid negative/oversized indices, 0 vs 5 argument reset policy |
| MEM-005 | modtulip.c:1376–1378: narrowed mem_pos and length passed to mp_obj_new_bytes. Validate before narrowing, allow exact-end empty range only if API contract supports it; use length <= capacity-offset. Audit sprite write helpers and PNG dimensions as separate cases. | T-MEM-04 |
| MEM-006 / CODE-005 | display.c:1166–1196, main.c:248, amy_connector.c:539: allocations precede use. Map all owners and cleanup ordering; don't free live DMA/worker buffers. Inject each failure before adding rollback. | T-MEM-05, T-BUILD-05 |
| MEM-007/008 | modtulip.c:303–342: size_t length narrowed to uint16_t, item conversion after allocation may raise. Validate length and element range; choose MicroPython-managed temporary buffer or explicit NLR guard after verifying API ownership/GC contract; preserve synchronous send lifetime. | T-MEM-06 |
| AUD-004 | pinned AMY i2s path signed shift. Verify active macro; AMY patch requires separate authorization. | T-AUDIO-04 |
| CODE-002 | native MIDI message length exceeds fixed 3-byte slot if reachable. Validate before copy/store and before downstream dispatch as appropriate; coordinate H2 ownership. | T-MIDI-02 |

## Additional source observations (candidate IDs, pending register review)

H1-SCREEN-01: modtulip.c:1530–1546 uses strcpy into char fn[50]; 1..5 argument binding accesses args[1..4] when n_args>1. Source proof of missing bounds/arity validation, reachable behavior to test. Prefer direct string pointer with verified lifetime, require 1 or 5 args, validate signed values before int16 conversion, document compatibility. Do not copy filename unboundedly. H1-SCREEN-02: display.c:611–650 clamps x,y,w,h independently; x+w and y+h not confined. bg_tfb is both composition source and screenshot destination; review clipping, row wrap and data aliasing separately. display_bounce_empty:240–247 uses y modulo V_RES, but scan_x beyond row can still read outside the bounce allocation near its last row. No claim of reproduced memory corruption. Add to FINDINGS/TEST_PLAN during review; do not silently renumber existing IDs.

## Validation

Read LOCAL_VALIDATION.md. Host unit tests may be run without target; actual production builds, screenshot image equality, MP exception cleanup, target heap and footprint still pending. No firmware flash. Candidate patches may not be marked fixed without target validation.

## Host evidence and patch application

`python tools/audit/test_memory_candidates.py --cc <reviewed compiler>` compiles the added hunk bodies in an isolated C99 harness using -Wall -Wextra -Werror. On Linux x64 GCC 14.2.0 / Python 3.13.5, five PNG stub cases (success, encoder error, null output, zero output size, size above UINT32_MAX) and calloc zero initialization passed. Stubs count cleanup calls; they do not prove actual memory release, actual PNG output, overflow allocation failure, VFS exceptions or target correctness. No baseline sanitizer reproduction. The candidate patches contain zero unchanged context; before use verify exact preimage at the source reference and run `git apply --check --unidiff-zero <patch>` in an authorized isolated checkout. Do not apply a shifted or modified preimage blindly. Prefer regenerating normal-context diffs in the implementation branch. No source files have been patched here.

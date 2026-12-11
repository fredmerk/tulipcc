# M0 Windows foundation — 2026-12-11

M0 is **in progress**, not complete. `ROADMAP.md` remains the sole active plan.
Work is on `modula/m0-windows-stability`; no merge, release, tag, deployment or
hardware flash was performed.

## Identity and environment

- Product version: `0.0.0-dev`.
- Base Git revision: `61b7415e90077d8e07ca29382823be4dad1f86c6`.
- Source state: dirty (M0 edits, pre-existing MicroPython bootstrap changes,
  and pre-existing untracked `tulip/esp32s3/sizefile.txt`).
- Target: `windows-x86_64`; native PowerShell/Git Bash/w64devkit, no WSL.
- GCC 15.2.0, Make 4.4.1, Git 2.54.0.windows.1, PowerShell 5.1.26100.9818,
  Python 3.11.9, NumPy 2.4.6, SDL2 2.30.9; existing local tools.
- Recursive submodule revisions match before/after; no gitlink was changed.
  AMY `a3bd14b6c6594ac01ee075e30e07c511bb89c471`, MicroPython
  `82e69df33e379bf491bea647e217d6d56c5b8090`, TinyCC
  `97a6d8c75f40fd7eaf7646c131e65023fb3f01ec` retained.

Raw logs are retained locally under `.idf/m0/` (ignored, not a distributable
artifact). They include recursive dependency lists, build logs and runtime
test output. Historical audit evidence remains unchanged. See
[Windows setup](WINDOWS.md) for commands and prerequisites.

## Changes and evidence

| Area | Result / scope |
| --- | --- |
| Native build | Existing build passed; fresh Debug and Release object trees passed; incremental Debug builds passed. Debug uses `-O0 -g`; Release uses `-Os -DNDEBUG` with symbols retained. |
| Pristine host compiler build | Pinned unmodified `mpy-cross` Makefile initially failed on GCC 15 fixed-width string initializer warnings under `-Werror`. Fresh build passes with the wrapper's narrowly scoped `CFLAGS_EXTRA=-Wno-error=unterminated-string-initialization`; no dependency source edit needed. |
| Build identity | `--build-info` and adjacent JSON agree on version, full revision, dirty state, target and configuration. Real disposable-Git tests pass for clean, unstaged, staged, untracked and version changes; unchanged metadata preserves header timestamp. Explicit `--ignore-submodules=none` includes locally hidden MicroPython changes. |
| Startup / shutdown | Audio now starts after VM initialization; audio/sequencer producers stop before VM teardown. Main joins VM and frees SDL/display resources after rendering stops. Allocation/thread creation failures are checked; script exceptions return 1 and `SystemExit(7)` returns 7. |
| Shutdown regression | Initial WM_CLOSE test reproduced fatal uncaught NLR at the idle REPL. An outer exception boundary fixes that path. Three repeated WM_CLOSE cycles with stdin pipe held open pass. |
| Display / interaction | SDL window creation, resize and targeted keyboard command injection pass. Windows resize retains VM display buffers and uses SDL logical size for aspect ratio and input mapping. Renderer/texture creation and lock failures are checked. |
| Screenshots / MEM-001, MEM-002 | Real x64 simulator: 12 repeated 64×48 PNGs, PNG header/dimension checks, edge crop, invalid path and invalid arities pass. `size_t` output length replaces the invalid cast; palette state and encoded buffers are freed, including VFS exceptions. Filename stack copy removed; crop bounds constrained. No sanitizer/leak-profiler certification. |
| Desktop allocation / MEM-009 | `calloc_caps` uses libc `calloc`, avoiding 32-bit product arithmetic and restoring zero initialization. Existing candidate harness passes with workspace GCC after adding its bin directory to the child process PATH. Harness covers candidate bodies; real simulator build/startup exercises production allocation. |
| Audio | Device enumeration succeeds. Outside sandbox, real audio initialization and shutdown pass. Three low-level notes (440, 554.37, 659.25 Hz) on Discrete 4 playback 1/2 completed, process exit 0. User explicitly confirmed “Trois notes nettes, sans craquement.” This is a short listening check, not a sustained deadline measurement. |
| MIDI | Six existing protocol-model tests pass; these are model tests, not production concurrency/hardware evidence. Pinned AMY Windows `run_midi`/`stop_midi` are empty: external MIDI remains unsupported and unvalidated. |
| Automation | Seven inherited release, web preview/cleanup and flashing hardware-CI workflows moved intact to `.github/disabled-workflows/`; they cannot trigger or dispatch there. Non-deployment audit/build checks retained. |
| Licenses | Inventory checker exit 0; `--release` checker exit 1 due to existing redistribution gates. No dependency, license or notice removed. |

Debug smoke suite: all four groups pass, including keyboard and exit-callback
assertions (19.269 s). Exit callbacks can use AMY before shutdown; callback
exceptions preserve a nonzero exit code and still clean up. Final Release
smoke suite: all four groups, including keyboard and exit-callback assertions,
pass in 19.076 s (`release-complete-smoke.log`).
Initial build warnings include MicroPython `moductypes.c` fixed-width
strings, AMY `instrument.c` pointer-to-integer casts and the existing Make
recipe override notices. These warnings are not treated as resolved audit items.

Final artifact identities (local test builds, not published releases):

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Debug EXE | 34,824,202 | `88249cbb9f14b2d10f99cb71add2f6b4448fca744e7450643060e62e345f1b66` |
| Release EXE | 29,810,446 | `e0e43d8907186ffa9304fdbd1ba0447c441a9c353348f5c9f7967c5bec3a5ad0` |
| SDL2.dll | — | `b67bca20a0a35c0e0689495f9f3095526aa6575543c2678646c1593107410800` |

The launch location currently contains the last successful **Release configuration**.
Both configuration object trees are retained. Artifact identity JSON files are
`.idf/m0/debug-artifact.json` and `.idf/m0/release-artifact.json`.

Runtime commands: `python tools/test_windows.py`,
`python tools/test_build_identity.py`,
`python tools/audit/test_memory_candidates.py --cc <workspace-gcc>`,
`python tools/audit/test_midi_protocol_model.py -v`.
Smoke tests use Discrete 4 playback/capture device index 0 in this session.
Device indices are enumeration-dependent; verify with `tulip.exe -l`.

The first sandboxed smoke runs failed opening audio (both default and explicit
device 0). The same executable outside the sandbox passed imports, screenshots
and script exit tests. The remaining close failure was a real code defect,
reproduced and corrected separately. Do not classify sandbox audio failures as
successful audio validation or suppress them in the test suite.

## Remaining acceptance work

- Add and validate a native Windows physical MIDI backend while preserving the
  dependency pins; then stress MIDI queue bounds/ownership from CODE-001/002.
- Manual mouse controls, clipboard/paste, instrument UI and device-switching
  coverage; automated text injection is narrower than full user interaction.
- Sustained audio continuity, latency, scheduler saturation and shutdown during
  demanding playback; the short listening test does not close these items.
- Further retained display/VM/audio shared-state races from H2 require focused
  investigation. Arbitrary user code that catches interrupts or blocks inside
  a native extension can still delay window-close shutdown; no forced thread
  termination is used.
- Allocation failure injection, short-write and leak/sanitizer testing; native
  calloc does not establish an over-aligned allocation contract on every host.
- Independent new-contributor checkout/tool provisioning test. Fresh object
  builds here use existing pinned submodules and generated AMY drum inputs;
  this is not proof of a pristine-machine setup or bit-identical output.
- ESP32/non-Windows regression builds for shared screenshot/allocation changes
  remain unrun. No architectural migration, MicroPython/TinyCC removal or
  dependency revision change is included.
- Resolve existing redistribution provenance/license gates before release.
  The roadmap baseline tag is deferred until baseline acceptance is complete.

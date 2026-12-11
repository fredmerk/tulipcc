# M0 Windows foundation — 2026-12-11

M0 is **in progress**, not complete. `ROADMAP.md` remains the sole active plan.
Work is on `modula/m0-windows-stability`; no merge, release, tag, deployment or
hardware flash was performed.

## Initial build identity and environment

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
| MIDI (initial pass) | Six existing protocol-model tests pass. The follow-up below records the production WinMM adapter and endpoint checks. |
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

At the end of the initial pass, the launch location contained the Release
configuration. Both configuration object trees were retained.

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

- Verify physical MIDI input and output end to end. The follow-up covers
  Windows queue bounds/ownership. CODE-001 concurrency on other targets remains
  open.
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
- Independent machine tool provisioning and bit-identical output remain open.
  The clean checkout follow-up uses the same installed portable tool versions.
- Non-Windows desktop regression builds for shared changes remain unrun.
- Resolve existing redistribution provenance/license gates before release.
  The roadmap baseline tag is deferred until baseline acceptance is complete.

## Native Windows MIDI follow-up

The pinned Windows AMY start/stop functions are stubs. The simulator uses the
existing AMY output hook and feeds received short messages to AMY from the VM
event poll. The new `win_midi.c` backend depends only on Win32/WinMM and the C
runtime. Future native modules can call its C API without starting a VM.

One worker owns the WinMM handles, receives thread messages, and calls the
output driver. Input and output queues hold 256 complete records each. Pushing
copies the bytes under a try-lock and counts drops when full or contended.
Audio callbacks never call the driver or wait for the queue lock. Input is
drained on the VM thread in batches of at most 16, alongside local MIDI, so
the Windows driver cannot concurrently mutate the existing VM MIDI queue.
The shared hook rejects empty or oversized short messages before processing.
Shutdown stops AMY producers, disables the queues, joins the driver worker,
resets/closes ports and discards queued records. WinMM thread messages do not
invoke an application callback and their time field is the Windows message
post time. See [Microsoft's WinMM input documentation](https://learn.microsoft.com/windows/win32/api/mmeapi/nf-mmeapi-midiinopen)
and [short message layout](https://learn.microsoft.com/en-us/windows/win32/multimedia/mm-mim-data).

| Check | Result |
| --- | --- |
| Native queue harness | PASS with GCC 15.2.0, `-std=c11 -Wall -Wextra -Werror`. Tests exact short message lengths and validation, source copy, ring wrap, two concurrent producers saturating the 256-entry queue, 9,744 expected drops, synthetic `MM_MIM_DATA` through the real worker loop, and joined shutdown. |
| Physical endpoint probe | Windows enumerated Arturia KeyStep 32 as input 0 and output 1. Three open/start/reset/close cycles returned success. WinMM accepted 2 sends per cycle, with 0 driver errors and 0 reported queue drops. |
| Physical end-to-end | Pending. A 60-second input window recorded 0 note-ons and 0 loopback matches. Output driver acceptance does not establish arrival at a receiver. |

The adapter handles complete short messages. SysEx, hotplug, stuck-note
recovery under saturation, and timing under a busy VM remain open. The queue
harness exercises the adapter itself. It does not close shared MIDI concurrency
findings for ESP32 or other hosts. Raw hardware and build logs are under
`.idf/m0/`.

The Debug simulator suite passed all five groups in 21.773 s with both KeyStep
ports enabled for the MIDI send test and the three window-close cycles. The
send test checked two accepted sends and zero driver errors or output drops.
The executable identifies as `0.0.0-dev`, revision
`3b59cd6e5bdabb488184d98e464216b9f1282da3` plus the dirty MIDI changes later
committed as `407d9a2a`, target `windows-x86_64`.
The exact test can be repeated with `M0_MIDI_IN=0` and `M0_MIDI_OUT=1` set for
`python tools/test_windows.py` on this device enumeration.

## Sustained playback and ESP32-S3 follow-up

Three-minute Discrete 4 playback 1/2 test, capture index 0, eight oscillators.
The starting Release artifact identifies as `0.0.0-dev`, base
`61b7415e90077d8e07ca29382823be4dad1f86c6`, dirty, `windows-x86_64`.
Process exit 0, 182.046 s wall time including startup/shutdown, 720 samples
at 250 ms intervals, 180,000 ms VM time and 179,919 ms AMY time. AMY time
advanced every sample. The pinned Windows audio path never calls
`amy_overload_check`, so its zero render-load readings are unavailable
telemetry. This sampling cannot detect sub-250 ms interruptions or measure
render callback deadlines. Raw summary: `.idf/m0/audio-sustained.json`.

A separate WASAPI loopback probe built from the pinned miniaudio header measured
the actual Discrete 4 playback 1/2 endpoint during a 90-second quiet 440 Hz tone
on the MIDI-enabled Debug artifact. Playback and capture both exited 0. At
48 kHz stereo, the capture produced 9,039 peak windows of 10 ms. After trimming
one second at both active-signal boundaries, all 8,794 interior windows remained
above 0.0001 full scale (−80 dBFS). Peak amplitude across those windows ranged
from 0.0005046 to 0.0024423, with median 0.00188235. The probe measures captured
signal presence and cannot detect missing callback time, shorter dropouts,
driver underrun counters or deadline margins. Raw peaks and local probe source
are under `.idf/m0/`.

ESP-IDF 5.4.1 built `TULIP4_R11` / ESP32-S3 twice with the documented
`.vscode/Build-Tulip.ps1`, including after the shared MIDI length guard was
committed at `407d9a2a15282d593ad2d13b04a0c7363981e566`. Source state was
dirty because of the existing MicroPython edits and local files. The second
build compiled `amy_connector.c` and produced a 3,348,400-byte
`micropython.bin`, SHA-256
`1afead49425fd8b54290d554342960880b3c2b7c22c789f0a49282fa8188a951`.
Partition check passed with 387,152 bytes free. Existing `cv_channel`
unused warning remains. Log: `.idf/m0/esp32-midi-final.log`.

## Independent Windows checkout

A separate detached checkout under `.idf/m0/fresh/` used locally copied Git
objects and checked out the 85 recursive submodules at their gitlinks. It
started without generated inputs. The documented Debug build wrapper reused
only the existing portable toolchain, Python and SDL2 installation. It built
`mpy-cross` from the unmodified pinned Makefile, generated the 136-sample AMY
drum bank, compiled and linked. The root and submodules stayed clean. The
embedded and adjacent identities matched: Modula `0.0.0-dev`, revision
`407d9a2a15282d593ad2d13b04a0c7363981e566`, `dirty=false`, `windows-x86_64`,
`Debug`. The executable was 34,899,340 bytes, SHA-256
`745c0dc96814cade86ffd970eeefdd31967e897aea1a2793905714e6af66676e`.
This reproduces the build procedure with clean sources. A second machine and
bit-for-bit equivalence under different checkout paths remain unverified.
Logs: `.idf/m0/independent-build.log` and `.idf/m0/independent-artifact.json`.
The clean build passed all four baseline simulator test groups in 19.894 s.
The revised audio tool also passed a 10-second check on that executable.
It counted 40 samples, 9,996 ms of AMY clock progress and no stalled samples.
Logs: `.idf/m0/independent-smoke.log` and `.idf/m0/clean-audio.json`.

## M0-005 WinMM validation

The development branch matched `origin/modula/m0-windows-stability` at
`7675e096c7366470e10ea23e2c54324cc9675e40` before this pass. Build identity for
the tests below is Modula `0.0.0-dev`, that base revision plus dirty M0-005
source, target `windows-x86_64`. The pre-existing MicroPython modifications and
untracked size report were present. GCC 15.2.0 and the existing SDL2 2.30.9
were used. The inventory check passed for 439 assets and 85 dependencies.

| Build configuration | EXE bytes | SHA-256 |
| --- | ---: | --- |
| Debug | 34,863,496 | `67c85548a62b379d059d8376fea9ceba29d456ef05657ccefd33aac8bc450442` |
| Release | 29,852,464 | `216facc7c175b4b4f6c4fa7a4ea5eda006804ecd6fb41d164c2a86da507dd190` |

Raw build, smoke, audio and physical capture logs are under
`.idf/m0/m0-005-*`.

M0-005 adds native UTF-8 device enumeration and serializes start and stop.
Only the driver thread uses the selected indices and open handles. The public
send path checks synchronized output availability, then tries to copy the
message to the bounded queue. The input-only worker waits on Windows messages
or the stop event. Output sessions also poll their transmit queue. The
simulator continues to use AMY's output hook and event delivery on the VM
thread. See [Windows setup](WINDOWS.md) for the public API and test commands.

| Validation | Result |
| --- | --- |
| Native MIDI harness | Three consecutive passes of the final harness. It validates all seven channel-message families across 16 channels and MIDI Clock, copies and wraps records, saturates both queues, decodes the six requested messages through the worker, and stops and joins while the input producer is still posting. No physical driver is used for this injected-traffic test. |
| Debug build and simulator | Build passed. Five smoke tests passed in 21.150 s with KeyStep input 0 and output 1. WinMM accepted Note On, Note Off, CC, Pitch Bend, Program Change and Clock with zero output drops or driver errors. Three window closes with both ports open passed. |
| Debug audio regression | Discrete 4 playback/capture 0 with both MIDI ports open. 40 samples over 10,000 ms VM time, 10,002 ms AMY clock progress, 250 ms maximum sample gap, zero stalled intervals. |
| Release build and simulator | Build passed. All five smoke tests passed in 21.191 s, including the same six KeyStep sends and three close cycles with both ports open. |
| Release audio regression | Same Discrete 4 and KeyStep configuration. 40 samples over 10,000 ms VM time, 10,002 ms AMY clock progress, 250 ms maximum sample gap, zero stalled intervals. |
| Physical receive and loopback | The updated Debug simulator listened to KeyStep input 0 for 75 seconds. WinMM accepted the two test sends on output 1. The process exited 0 with zero driver errors and zero queue drops. No incoming messages or loopback matches were observed, so physical receive and far-end output delivery remain unverified. |

The backend handles short MIDI messages. SysEx, runtime hotplug, recovery
after a dropped Note Off, and output latency under load remain unverified
or unsupported. Audio clock progress does not measure callback deadlines.
The WinMM driver can delay its own close, so shutdown joins the worker and
relies on the driver returning. No production worker is forcibly terminated.

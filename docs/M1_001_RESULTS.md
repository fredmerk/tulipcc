# M1-001: Runtime C compiler removal

The task branch started from accepted M0 commit
`c0bc3fae35b9d7f4035ec154219cd4acabd394bf`. Its initial tip was older,
so it was fast-forwarded to that exact commit before editing. The M0
acceptance record and previously measured artifacts remain in
[M0 results](M0_RESULTS.md).

The change removes all three runtime C DSP backends. macOS no longer
builds or stages TinyCC. AMYboard firmware no longer compiles xcc700 or
requires the ELF loader component. The web targets no longer compile
xcc700 or append the WebAssembly instantiation glue. The shared bindings,
runtime dispatch code and compiler-only demo were removed. AMY's existing
CV render hook remains in place. The active server reference catalogue
no longer advertises the retired APIs.

The TinyCC checkout, Git link, `.gitmodules` entry and local submodule
registration were removed. Historical guides moved to
[the audit archive](audit/archive/user_c_dsp_design.md). The original
TinyCC LGPL wording and xcc700 copyright and MIT notice are preserved in
[LICENSES](../LICENSES/README.md). The retained TinyCC license text has
normalized line endings and trailing whitespace. The historical source
notices are available in the pinned source and M0 Git history.

The license inventory passes with 439 assets, 84 recursive dependencies
and two direct gitlinks. Compared with M0, TinyCC is the sole removed
submodule. Its pinned tree contained 544 files and 4,509,773 bytes of
tracked content. The xcc700 subtree contained five files and 77,157 bytes,
including the notice retained separately. These are source footprint
figures. The existing AMY, MicroPython and nested Git revisions match the
M0 pin inventory. ULab and VERSION `0.0.0-dev` are unchanged.

Source scans of the active target code, workflow definitions, build
scripts and user documentation found no retained compiler path. Expected
matches remain in historical evidence, notices and the regression that
checks the retired APIs are absent. Older simulator data directories may
still contain a previously copied demo; fresh system assets omit it.

Validation uses the Windows workspace toolchain and ESP-IDF 5.4.1.
Local logs are under `.idf/m1-001/`. The changed Python files and shell
scripts passed syntax checks. The full server reference test could not
start in the available Python environment because `requests` is missing.
The reference catalogue was checked directly from its parsed definition:
the four categories remain, every configured root exists, and the archived
guides are outside the active catalogue. No server dependency was installed.

The tested implementation revision is `e724ab8c3566fbfda309d8e3e24de7a166157203`.
The Windows target was `windows-x86_64`. Its build identity reported
`0.0.0-dev` and `dirty=true` because of pre-existing local files and submodule
edits. The ESP32-S3 target was `TULIP4_R11`. Neither measured target enabled
the runtime C compiler at M0, so removal reduces the dependency footprint
without a corresponding reduction in those image sizes.

| Artifact | M0 bytes | M1-001 bytes | Difference |
| --- | ---: | ---: | ---: |
| Windows Debug EXE | 34,863,496 | 34,863,496 | 0 |
| Windows Release EXE | 29,852,976 | 29,852,976 | 0 |
| ESP32-S3 application | 3,348,400 | 3,348,400 | 0 |

The ESP32-S3 build passed with 387,152 bytes free in the app partition.
Its SHA-256 is `1ae90e0631d6793929404d7976e6ee81c11df761934c3c9b1d5a9d9a0c955513`.
The firmware ELF and all 1,563 entries in the compilation database were
checked for the removed compiler and loader. No matching symbol or compile
entry was present. The existing unknown Kconfig symbols and unused CV
variable warnings remain.

Windows Debug passed all six simulator tests in 23.746 s, covering identity,
startup and shutdown, KeyStep output, screenshots, and absence of the six
removed binding names. Discrete 4 playback with both KeyStep ports open
advanced the AMY clock by 10,002 ms over 40 samples in a 10,000 ms VM test
with no stalled interval. The Debug executable symbol scan and link input
scan found no compiler entry. Its SHA-256 is
`bcbfd7dbe0da7693a7895e3b8d8661acaf18a93d0904e868846950109fccb666`.
The standalone WinMM queue regression also passed.

A separate Debug playback check sent a local MIDI Note On and Note Off
through the existing AMY path. Discrete 4 WASAPI loopback measured a
median peak of zero before the note, 0.00495 full scale while held, and
zero after release. The simulator and recorder exited successfully.
This measures audio produced by the local MIDI path. The KeyStep output
regression separately verifies WinMM driver acceptance on physical ports.

The Release image SHA-256 is
`3422e047bb0993ef5e8cfade1202d22b2f3816007f8a2234454ed809bb461898`.
Its PE symbol and link-input scans also found no runtime compiler reference.
All six Release simulator tests passed in 21.935 s. With both KeyStep
ports open, the Discrete 4 clock check collected 40 samples over 10,000 ms
of VM time and 10,002 ms of AMY time with no stalled interval.

The macOS, browser, and AMYboard-specific build configurations were reviewed
for removed references. They were not built in this validation. No
AMYboard-specific image size delta is claimed. The ESP32 evidence is a
firmware build and partition check. Flashing and hardware runtime validation
remain separate. No physical input listening session was recorded on this
M1 build; the physical MIDI output exercise, native queue regression and
local MIDI-to-audio capture were run.

# NOJU native naming cleanup

Base `fead88232f7e240e054437e60401d80fefcd05f4`, with accepted C3 on
`main` and both C3 Windows Release playback passes recorded. The rename
has human acceptance for the native Windows x86-64
and TULIP4_R11 targets.

## Names and compatibility

The native source is now `tulip/shared/modula/noju_module.c`. The registry
descriptor symbol is `modula_noju_module`, its identifier is `noju`, and
its display name is `NOJU`. The preset and parameter headers already used
the NOJU name. No header move was needed. Native Windows logs, the R11
audio owner lookup, and the qualification labels and tests use the new
names. Capture scripts that match the old text need the new markers
`Native instrument noju active` and `B3C qualification noju_lock`.

Repository searches found the former identifier in native registry lookup
and logs, the synthetic descriptor, and historical evidence. There is no
native persisted module identifier, public name-based selector, or
committed log parser using the old string. Windows startup still selects
the same registry entry by index. R11 looks up the new identifier from the
same registry. The module descriptor layout, version and order, MIDI
channel, parameter and preset IDs, and storage/partition formats are
unchanged. No compatibility alias or data migration is required for native
Modula. Consumers of the internal descriptor symbol must rebuild with the
renamed sources.

## References retained

The reference audit classified 431 tracked text lines across 82 files,
plus three original Tulip/AMY filenames. Remaining categories are:

- The original Tulip Juno-6 app, assets, patch-0 bootstrap
  `tulip_start_juno`, and legacy and AMYboard documentation and tooling.
- AMY's pinned Juno preset corpus and the staging tool's exact source
  matcher, plus the host mock of AMY's `juno_filter_midi_handler` API.
- Historical Modula milestone results, coverage denominators, snapshots,
  qualification captures and asset attribution. Three source links use
  their original Git revisions so the referenced code stays available
  after the move.

The local line-by-line inventory is
`.idf/noju-naming-cleanup/remaining-juno.tsv`. The upstream source and
recorded copyright, notices, licenses and attribution are unchanged.

## Validation

The accepted C3 revision and the renamed tree were built with the same
local tools. Baselines, build logs, section checks and raw PCM hashes are
in the ignored `.idf/noju-naming-cleanup` directory. The AMY pin and
native dependency set are unchanged.

Windows Debug and Release, R11 default audio-off and audio-enabled
qualification, and the standalone R11 audio test image built successfully.
The checked AMY/NOJU core, WinMM MIDI, module lifecycle and canary tests,
Windows SDL lifecycle and R11 audio host regression passed. Windows smoke
passed five cases in the offline session. The operator passed both remaining
cases on the renamed Windows Release build, `test_midi_with_native_lvgl`
and `test_mouse_controls_and_close_during_note`, and confirmed human
acceptance with all four listening renders byte-identical.

The preset table source is byte-identical, as are its numeric
initializers and names. In the Windows Release object, the four preset
name pointers refer to offsets two bytes earlier within the same string
section because the display name changed from `Juno-6` to `NOJU`. All
four still resolve to Init, Bass, Pluck and Pad. All four C3 listening
diagnostics were rerendered offline with the baseline and renamed module
and registry objects against the same engine. Their raw PCM hashes match.
The 128 excluded inherited factory commands remain absent from every
checked native executable and firmware image.

| Artifact | Before | After | Linked writable section size change |
| --- | ---: | ---: | ---: |
| Windows Debug EXE | 11,036,314 B | 11,036,314 B | 0 B |
| Windows Release EXE | 11,617,908 B | 11,617,908 B | 0 B |
| R11 default firmware BIN | 1,167,536 B | 1,167,536 B | 0 B |
| R11 qualification firmware BIN | 1,176,032 B | 1,176,032 B | 0 B |

The individual instruction sections and code relocation records of the
renamed Windows module match after accounting for symbol names. The PE
linker sorts `.text$*`, `.data$*` and `.rdata$*` lexically, so renamed
sections move. The linked instruction bytes, pointer values and unwind
table entries consequently differ by layout and relocation. Updated
strings and symbol/debug names also appear in the executable. Section
sizes stay the same.

The checked R11 module and native audio/validation object instructions,
literals and code relocations match. The complete linked `.flash.text`
and `.iram0.text` sections are byte-identical in both images. The changed
labels and build metadata affect read-only data and the image checksum.
Linked code and writable section sizes stay the same.

Standalone NOJU compilation without Modula platform defines verified the
same undefined symbols and the existing Modula/AMY/standard C include
boundary. Native R11 effective SDK configuration, generated SDK header
and partition table are byte-identical. Production audio,
qualification and flashing approval gates remain in force.

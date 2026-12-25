# NOJU-001B1 · Native initialization sound

Base revision 14cf46324fd780fb2a36bab3694bf51b4ece20ff. Validation uses
the uncommitted task branch and pinned AMY revision
a3bd14b6c6594ac01ee075e30e07c511bb89c471. NOJU is a provisional public
name. The internal module identifier remains juno.

## Provenance and behavior

- **Original initialization sound.** The Modula contributors authored this
  patch independently for this task. It uses a single sine oscillator at
  0.30 gain, a 12 ms attack, a 90 ms decay to 0.78 sustain and a 110 ms
  release, with the engine's usual pitch and velocity response. The patch
  uses no samples, factory data or factory name. This patch data and its
  source are licensed by the Modula contributors under
  [MIT](https://spdx.org/licenses/MIT.html).
  [Patch source](https://github.com/fredmerk/tulipcc/blob/ff35651e97d793687ec4d2196a17ed1384ac4ad9/tulip/shared/modula/juno_module.c)
- **Inherited factory data.** The pinned AMY converter identifies the
  bank as Juno-106 tone data and refers to an upstream serialized file.
  AMY's preset guide describes it as Juno-60. Redistribution permission
  for the inherited bank remains unresolved. The preparation step
  verifies the pinned sources, then empties command slots 0–127 and
  zeros their oscillator counts in the build-local header. It preserves all
  later IDs and entries. The staged loader rejects those IDs before
  modifying a synth. The upstream checkout and notices stay intact.
  The separate provenance review for recordings and other AMY assets stays
  open. [Staging](../tools/prepare_amy_core.py) ·
  [License audit](audit/LICENSE_AUDIT.md)
- **Startup and recovery.** Both native audio paths disable AMY's default
  synth setup. They activate the same static module, and R11 recovery
  calls the same start path after confirmed release. The module uses
  AMY's temporary in-memory patch slot. Oscillator 0 supplies the sound
  and silent oscillator 5 reserves the full layout. Activation verifies
  six distinct voices with six contiguous assignments each before
  publishing success. Failed activation follows the existing rollback
  and core-pin contract.
- **MIDI.** The native Windows bridge discards Program Change and Bank
  Select MSB/LSB. Notes, sustain and other supported CCs use the existing
  routing path. R11 MIDI transport activation remains gated. Any future
  R11 route into AMY needs the same restriction until approved catalog
  selection is implemented.

## Verification and release gates

The standard Windows Debug and Release builds and both R11 builds passed.
R11 was built with the default audio-off configuration and with audio
enabled for the existing DIRECT_PSRAM / LOCAL qualification configuration.
Hardware activation gates remain in force.

An independent check reconstructed the expected staged header from the
pinned inputs and compared it byte for byte with each prepared header.
It scanned the linked Windows executables, R11 ELFs and R11 app images
for each original null-terminated factory command. All 128 were present
in the baseline artifacts and zero in the task artifacts.

The real Windows Debug AMY/Juno harness exercised initial sine setup,
note rendering, all 128 exclusions with an active instrument, six
complete oscillator blocks, partial-allocation rollback and a subsequent
successful activation. It also verified that Bank Select and Program
Change were discarded while notes and sustain still reached AMY, and
that normal and inverted sustain recovery kept the expected order.
The WinMM, SDL lifecycle, Miniaudio stub and R11 host fault/recovery suites passed.
R11 MIDI ingress and TX passed their 12 and 11 scenarios. The R11
recovery host tests use a test instrument for fault injection.

Five Windows smoke cases passed in the development session. The two
playback cases required an operator session with a usable audio endpoint.
The operator confirmed that both passed against the Windows Release
build.

- `test_midi_with_native_lvgl`
- `test_mouse_controls_and_close_during_note`

NOJU-001B1 is accepted for development. The offline render assertion
used the real module and AMY. Audible R11 qualification remains open.

## Size comparison

The Windows baseline was rebuilt at the exact base revision in a detached
checkout with the same GCC and SDL and the same generated drum input.
R11 comparisons use the retained before-build artifacts for the respective
profiles. Values are bytes. PE and ELF file sizes include build metadata
and debug information, which can also vary with checkout paths.

| Configuration | Artifact before → after | Read-only data before → after |
|---|---:|---:|
| Windows Debug | EXE 11,068,011 → 11,004,896 | 4,415,536 → 4,380,912 |
| Windows Release | EXE 11,646,370 → 11,583,767 | 4,416,560 → 4,382,448 |
| R11 default | BIN 1,199,024 → 1,164,944 · ELF 11,127,620 → 11,096,868 | 653,640 → 619,304 |
| R11 audio validation | BIN 1,207,584 → 1,173,488 · ELF 11,214,456 → 11,179,672 | 655,816 → 621,464 |

Writable static data and BSS stayed the same in each configuration.
These section totals do not measure temporary patch allocations, audio
task stack use or recall execution time. The scan and build logs are
local under the ignored .idf/noju-001b1 directory.

**Release package verification remains required.** Inspect the actual
source archive, installer and firmware package for unresolved tone data,
generated web tables, bundled reference material and other assets with
separate provenance. The artifact scan covers the four native build
configurations above. Shipping the inherited bank would require resolved
provenance and documented permission. No release packages were assembled
and no hardware was flashed.

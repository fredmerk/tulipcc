# MODULAR-001 native instruments

Use the opt-in Modular profile for the product candidate. The ordinary
build keeps the accepted static path. ModuleProbe is a separate boot
diagnostic. See the [physical evidence and limits](../docs/MODULAR_001.md).
Commands below run in PowerShell at the repository root with the pinned
Windows tools and ESP-IDF 5.4.1. Use fresh package output directories.

## Build the host once per target

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -Configuration Release -Modular
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes -Modular
    python -B tools/test_modular_product.py

The product test links a test driver to the Release objects before building
the packages. It uses AMY without hardware, an offscreen LVGL display,
temporary storage and replayed UART traffic. R11 output goes to
tulip/esp32s3/build/modular-product. These commands do not flash a board.

## Build or update an instrument independently

    $out = 'tulip/esp32s3/build/packages'
    foreach ($target in 'windows-x86_64','tulip4-r11') {
        python -B tools/build_instrument.py $target instruments/noju/instrument.c "$out/$target/noju" --product --version 2 --id noju --name NOJU --description 'Dual tone synth' --accent a04000 --schema 3
        python -B tools/build_instrument.py $target instruments/template/instrument.c "$out/$target/tp" --product --id template --name NO-TP --description 'Sine voice'
        python -B tools/build_instrument.py $target instruments/transpose/instrument.c "$out/$target/tx" --product --id template-transpose --name NO-TX --description 'Transpose'
    }

Follow the [NO-TP template notes](template/README.md) for a new ID. The builder defines
MODULA_BANK_ID from the first four SHA-256 bytes of the ASCII ID in
little-endian order, preserving the three existing IDs explicitly.
Check uniqueness across your catalog. Reusing an ID also reuses its data.
Keep the ID stable, increment --version and supply --schema matching
the bank. Customize the mark with --name, --accent RRGGBB and --icon
(16 hexadecimal digits for eight rows, most significant pixel first).
[NO-TX](transpose/instrument.c) adds transposition without changing the
host. [NOJU](noju/README.md) compiles the original sound implementation and
schema into the module. [NO-YU](noyu/README.md) shows a custom performance panel.
The host creates the common controls even for a module without a panel.
See the [platform and panel ownership rules](../docs/INSTRUMENTS.md#common-modula-header).

The product file instrument.mxp has a 104-byte little-endian header
(MXW1 or MXR1, ID, entry offset, payload length, 16-byte name,
48-byte description, ABI, version, schema, maximum state, RGB, icon
and a 32-bit product contract revision, currently 2). A Windows DLL or R11 MX01 image follows.
The trailing SHA-256 covers header and payload. The physical probe
accepts only its three pinned raw images. Product packages use the
bounded descriptor, image validation and deliberate local approval.

**Trust boundary.** Compare both lines on the device with the package
digest printed by a trusted build before approving. A digest supplied
with an unknown package cannot establish authorship. Installation runs
native code for compatibility checks, including DLL initialization on
Windows. Modules run with host privileges. Protect the toolchain, the
transfer computer and local storage. There is no sandbox or signature.
Do not write the managed catalog files directly. Keep a trusted recovery
image available. No Wi-Fi or web service is needed or enabled.

## Install, play and transfer

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Simulate-Tulip.ps1 -Configuration Release -Modular -SkipBuild
    $data = 'tulip/windows/build-standard/modular/data'
    python -B tools/module_transfer.py --directory $data "$out/windows-x86_64/noju/instrument.mxp"

1. Empty catalogs start in silent MAINTENANCE. From PLAY, hold the
   settings gear for two seconds, release and tap CONTINUE. CANCEL keeps
   PLAY. Wait for any save to finish. Use Select bank, Stage package,
   check the identity and digest, then approve the destination. Repeat
   with other modules. Replacement changes one bank. Removal leaves a
   gap and preserves user data. EXIT MAINTENANCE tries the last valid
   instrument, then a usable installed bank. No maintenance latch is saved.
2. Tap the instrument mark to switch. Send CC0=0 then CC32=0..31 and
   Program Change 0..127 on the same input and channel for bank 01..32
   and sound 001..128. Standalone PC recalls within the active bank.
   A change fences input, drains pending Save, stops the voice and audio,
   unloads, then starts the destination. Unconfirmed release blocks reuse.
3. Set input and channel in PLAY. In MIDI compare the active route, sound
   and CCs with the saved session. Tap a parameter, adjust the CC (0
   clears) and choose APPLY to stage an edit. SAVE in this dialog is
   Save MIDI. It commits the full session, including input, channel,
   assignments and sound. CANCEL discards pending edits across pages
   and leaves confirmed saves intact. NOJU defaults Noise to CC2.
   Edits outside the dialog remain live. Unsaved session changes
   are temporary. Sound Save writes only 065..128. Reset recalls the
   current slot. Program Change overrides the saved program for this
   activation. The session and the startup route preference are separate.
4. Select a user slot in PLAY before Export sound. In maintenance choose
   the bank, export a sound or bank, then retrieve the MXB1 file. Import
   merges occupied slots of a matching ID, schema and record size after
   validation. Existing slots outside the mask survive. Import writes
   inactive copies before publishing the updated catalog.

    python -B tools/module_transfer.py --directory $data --receive saved.mxb
    python -B tools/module_transfer.py --directory $data saved.mxb

Choose Import after staging the file. Use a fresh output filename for
each export. On an authorized R11 **product** build use the IDF Python
with pyserial, replace --directory and its argument with --port and the
identified serial port, and use the tulip4-r11 package. Start the tool
before tapping Stage package, Import or Export. The link uses 115200
without a requested reset. Check success on the instrument. Never use
this protocol with the boot probe. First install must reach a working
PLAY session for normal Writes confirmation.

## Instrument panels and MIDI Learn

The generic parameter surface is the default for NO-TP and NO-TX.
To supply a custom panel, place panel_impl.h beside instrument.c and
include it for MX_PANEL_CLIENT builds. Build the modular R11 host once
to establish the pinned sdkconfig. Use the [panel contract](sdk/panel.h)
and [widget services](sdk/widgets.h) as in [NOJU](noju/panel_impl.h).
Reserve the areas defined by the [common header contract](../docs/INSTRUMENTS.md#common-modula-header).
Return the panel table during DESCRIBE. The host rejects a mismatched
product contract or table size. Use the same pinned LVGL headers on
both sides. The widget service table is valid only on the LVGL owner.
Keep widgets under the supplied root, callbacks tied to those widgets,
and no outstanding tasks or timers. Only the serialized control owner
touches the instrument and storage. Exchange bounded gestures and
readouts by value. The host gates input and waits for UI teardown before
unloading the library. A failed stop retains the code.

NOJU builds the original two-row surface into its own package. Tap
NO-JU to select an instrument, use the bottom MIDI button for session
values and manual assignment, and hold the gear for two seconds to
enter maintenance. Use the preset list to search or revert, the disk
button to save a named sound, and the master slider or reset control
to change output level. On Windows the text fields accept keyboard input.

To learn a MIDI control, select and play the instrument, set its input
and channel, enter maintenance and keep that bank selected. Choose MIDI
Learn and tap RECORD on one row. Move a control and check the last CC
and channel. Tap RECORDING to stop capture and stage the last eligible
CC. A silent capture leaves the draft unchanged. Clear stages removal.
A conflicting assignment must be cleared first. Edit several rows or
pages, then use SAVE to commit just those assignments in one write.
CANCEL closes Learn and discards unsaved changes, including any capture.
A failed save retains the draft for retry and leaves the saved record
intact. An unchanged draft requires no write.

CC0/32, 64, 6/38, 96..101 and 120..127 are reserved. Notes and programs
cannot reach the instrument. Input loss discards the current capture.
The owner uses the last saved session or validated startup defaults as
the base. EXIT MAINTENANCE keeps the live input and channel for the
immediate return to the same instrument. To retain that route on
reselection or restart, use MIDI > SAVE in PLAY. Otherwise the last
saved route or startup default returns.

For a focused Windows run with existing trusted packages, use
`python -B tools/test_modular_product.py --menus NOJU.mxp NO-TP.mxp`
with the paths to the two Windows product files. Set MX_FRAME, MX_MIDI,
MX_STOPPED and MX_LEARN to absolute output filenames for raw 1024 by
600 RGB332 frames. This mode skips package builds and loader checks.

## Development SDK and regression tests

Use the pinned Windows toolchain and ESP-IDF 5.4.1 already installed for
Modula. The smoke test uses the Release object tree from
[Build-Desktop.ps1](../.vscode/Build-Desktop.ps1) and the R11 Writes compilation database from [Build-Tulip.ps1](../.vscode/Build-Tulip.ps1). Run from the repository root.
Use fresh output directories.

```powershell
python -B tools/test_instrument_sdk.py
python -B tools/build_instrument.py windows-x86_64 instruments/template/instrument.c tulip/esp32s3/build/no-tp-win
python -B tools/build_instrument.py tulip4-r11 instruments/template/instrument.c tulip/esp32s3/build/no-tp-r11
python -B tools/install_instrument.py windows-x86_64 tulip/esp32s3/build/no-tp-win tulip/esp32s3/build/instrument-catalog 32
```

Use a new output directory per build. Copy the template, choose a unique
preset identity and change the package ID and name with --id and --name.
[NO-TX](transpose/instrument.c) enables the transposition example.
[NOJU](noju/instrument.c) builds the same musical code as the static
registry. The Windows test links the host before building DLLs. Its
temporary catalog accepts vacant banks 01 through 32. The installer
checks ABI, target, size and digest before publishing a staged directory.
Only install trusted code. A digest alone cannot establish origin.
Windows can execute DLL code before the entry point is checked.

## Serialized owner and ABI

[The entry point](sdk/module_v1.h) receives the host table, aligned
zeroed state, operation and two values. Probe ABI and size first.
Keep the host and services alive from START through STOP. Keep code
and dependencies on a failed STOP. Run outside the audio callback.
[Services](sdk/services.h) bind the public AMY voice editor, preset
library and C functions. Use GCC and matching headers on both sides.

NOTE takes key and velocity, zero releases. LEVEL uses thousandths
for the diagnostic example. PARAMETER takes semitones 0 through 12 on NO-TX,
or a NOJU parameter ID and value on NOJU. PROGRAM and SAVE use
zero-based slots. CAPTURE and RESTORE exchange preset bytes through
host scratch. [Save MIDI](sdk/session.c) stores a versioned snapshot
of those bytes, preset reference, CC mapping and the MIDI settings
record. Only explicit save writes it. Validate restored sound with the
module before enabling the route.

With --product, build both sides against the version 1 host table
including its size-checked extension. BANK supplies a borrowed preset_bank
for silent validation and transfer. DESCRIBE and DETAIL expose identity,
schema and up to 32 ordered integer controls with range, default and
optional CC. Parameter IDs start at one. READ returns the current value
and PARAMETER receives ID and value. Do not retain owner scratch, use
private AMY data, launch tasks or call services after STOP. Return a
clean refusal on failed START. Keep state within 1024 bytes. The host
checks the declared size and ABI before starting an instrument.

The [switch owner](sdk/switch.h) requires a verified catalog and
serialized callbacks. Admit CC0=0 then CC32=0..31 on the same source
and channel followed by Program Change. Standalone PC recalls live.
Local selection supplies bank 1..32 and MX_LOCAL. Producers must
stamp input with the admission epoch and discard stale events.
A two-second gear release arms confirmation. A fresh affirmative
action must call mx_confirm. Quiesce must finish pending writes and
confirm musical input and audio have stopped before release. Tests
exercise these callbacks without device drivers. A retained dependency
blocks further activation.

## Xtensa MX01

The linker places code and literals at zero and constants, initialized
data and BSS at 0x100000. The packer accepts resolved local slot
operations and expansion markers plus aligned R_XTENSA_32 sites.
The little-endian 24-byte header contains MX01, code, initialized and
zero-fill byte counts, entry offset and fixup count. Code and initialized
bytes precede sorted 32-bit offsets into their concatenation. A pointer
below the code size is code-relative. Data uses the 0x100000 base.
The loader validates before allocating. It copies words to internal IRAM
and data to byte-addressable RAM, aligns code separately from the IDF
allocation handle, zeros BSS and executes memw and isync. Only the
pinned CPU0 owner may execute or release images. Code and data each
allow 64 KiB subject to actual contiguous memory.

## Development boot probe

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Playable Writes -ModuleProbe

The build writes to tulip/esp32s3/build/module-probe. The default IDF
flash recipe is outside the approved OTA scope. The probe waits 1.5
seconds at boot for MX26GO. The [helper](../tools/module_probe.py)
uses an already identified 115200 link and three approved images in TP,
TX, JU order. It answers requests of up to 64 bytes. The host pins all
three hashes for this experiment. Changed images need an updated
allowlist. Unknown or partial files fail closed. After LittleFS readback,
two passes use separate AMY cores, synthetic input and PCM checks.
Failure parks the owner before startup confirmation. Success proceeds
to normal startup and the unchanged Writes confirmation checks.
MX PASS alone cannot confirm OTA.

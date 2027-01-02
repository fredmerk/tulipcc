# NO-YU Ambient Synthesizer

Private listening prototype for NOYU-001 (#41). Host baseline
ed5a7bb083225c6ac91b2d0bd37beaa27fcbf4b4, AMY pin
a3bd14b6c6594ac01ee075e30e07c511bb89c471. The product module uses
the existing ABI, preset storage, MIDI Learn and LVGL widget table.

## Developer reference

Use the [instrument guide](../../docs/INSTRUMENTS.md) for the module lifecycle,
data ownership and common header. [The instrument entry](instrument.c) maps the
eight stable parameter IDs into a complete AMY patch and voice targets. Preset
records hold only the validated values and name. The host owns the preset
session, MIDI mapping and serialized dispatch.

[The panel](panel_impl.h) owns the XY cursor, assignment and gesture preview.
It copies bounded edits to the control owner and reads acknowledged values
back, including changes made via MIDI. [The preset view](preset_ui.h) submits
name and slot requests through the existing worker. The platform owns the
header controls. NO-YU owns the musical surface and preset controls.
The parameter values and preset title use the [optional segment fonts](../resources/fonts/README.md).

## Sound provenance

Fred and Dot's private NO-YU DREAM research informs the three tone
layers, their octave and detune relationship, stereo placement,
low-pass timbre, slow envelopes, noise and small pitch movement.
Reference: amy-lab/models/noyu/noyu_dream.c,
SHA-256 a0ce94c6c55331a2a625d16f4a8e112cc875b9b8e65b32656ea24c5d280822d2.
See the laboratory's AUDIO-HISTORY.csv for the original listening
comparisons, including DREAM, the feedback bypass and WARBLE.
The implementation uses the MIT-licensed Modula voice and panel
interfaces. It includes no laboratory source file, recording, third-party
model or external coefficient table.

The published voice API exposes two editable lanes and an extra gain
lane. LIGHT balances a sine and a brighter oscillator and opens the
cutoff. WARMTH darkens the low-pass response. GRAIN changes the shape
and texture of the brighter oscillator. DRIFT sets its detune over
the slow pitch LFO. AIR varies stereo spread. BLOOM and FADE set the
attack and release of the main layers. A separate oscillator adds noise.

GRAIN switches from triangle to pulse at 50. The pulse onset uses a
cutoff-dependent level correction from 50 to 55. At 56 the original
level curve resumes. The factory presets retain their synthesis settings.

YANCHA uses the former MEMORY parameter ID. Preset values and MIDI
assignments at that ID control the FM layer. AMY algorithm 5 uses
feedback 0.78 on a modulator feeding a detuned carrier. Version 5
tests grain-like gain dips on that layer. A 0.37 Hz LFO modulates the
rate and depth of a second LFO centered at 2 Hz. The dry path sustains
underneath, and the 2.4 kHz FM low-pass remains active. Above 45 the
FM mix increases faster. Above 70 the dry layers recede to expose
the movement. The dips come from smooth modulation and are not
randomly scheduled cuts of the output.

### Listening test

Recall Afterglow and hold the same chord at YANCHA 0, 30, 60 and
100. Listen for a quiet halo at 30, discrete pulses at 60 and stronger
stereo grains at 100. Check that the note and release retain continuity
and that the objectionable nasal harmonic stays under control.
The Windows PCM test checked the FM carrier band around 390 Hz on
MIDI note 60 and found a growing contribution at 30, 60 and 100,
with gain modulation near 2 Hz. Sound and feel still require listening.

Dream is the soft reference, Silver Air is bright with no FM layer by
default, and Afterglow emphasizes that layer. MIDI and preset IDs are
unchanged. DREAM's stereo delay feedback and Freeze require access to
the instrument audio stream. The FM layer acts within each voice.

## Windows listening

From the repository root, start the already built Release Modular host:

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Simulate-Tulip.ps1 -Configuration Release -Modular -SkipBuild

An empty catalog starts in Maintenance. From PLAY, hold the settings
gear for two seconds, release and tap CONTINUE. Select an empty bank,
tap Stage package and compare the displayed digest to the trusted build
output before tapping Install. To update NO-YU, select its existing bank.
Exit Maintenance, tap the instrument
name and select NO-YU. Choose the MIDI input and channel in the header.
The XY pad follows the finger continuously. GRAIN is X and YANCHA is Y
at launch. Each key fills in proportion to its value. Start a drag anywhere
on the key. Drag horizontally to adjust
its value from where it started, or start vertically for finer changes.
The initial direction holds until you lift your finger. Small changes
in position leave the value steady. Keep a key still until the
long press registers and release to choose X or Y. Assigning a key
already on the other axis swaps the axes. Double tap a key to restore
its Dream default. HOLD keeps the XY values on release. RETURN brings
both values back to where they were before touching the pad. Axis
assignments and HOLD/RETURN are local to the current panel session.

The top bar follows NOJU's preset workflow. Use minus and
plus to move to adjacent slots. Tap the sound name to scroll the drop-down
list or use the adjacent search by number or name. The picker uses Modula's
common type, with the segment font on the closed preset label. Revert to saved reloads the
sound from its preset. A star marks unsaved changes. The Save icon
opens the user destination and a 1?12 character name field, with
confirmation before overwriting an occupied slot. Factory sounds are
001 Dream, 002 Silver Air and 003 Afterglow. Factory space is
001?064, and user sounds are 065?128.

Older eight-byte presets and saved MIDI sessions are read with
generated names while retaining their control values and assignments.
Explicit Save writes the new named record. Old sound archives use a
different record length. Recall the old sound and make a new export
from version 6 or later if needed. The version 6 tests exercised Windows
catalog conversion and repeated saves to an old slot. Its R11 build
was checked offline.

If there is no staged package, use the existing local transfer tool:

    python -B tools/module_transfer.py --directory tulip/windows/build-standard/modular/data tulip/esp32s3/build/noyu/windows-review/instrument.mxp

An empty catalog also requires separately staging NOJU into a different
bank for comparison, using the same workflow and its trusted package.

## Independent build

    python -B tools/build_instrument.py windows-x86_64 instruments/noyu/instrument.c tulip/esp32s3/build/noyu/windows-review --product --version 15 --id noyu --name NO-YU --description 'Ambient Synthesizer' --accent 77628a
    python -B tools/build_instrument.py tulip4-r11 instruments/noyu/instrument.c tulip/esp32s3/build/noyu/r11-review --product --version 15 --id noyu --name NO-YU --description 'Ambient Synthesizer' --accent 77628a

Use fresh output directories. The complete interface requires the
updated Modular host. R11 uses the existing Writes configuration and
the [independent transfer procedure](../README.md#install-play-and-transfer).

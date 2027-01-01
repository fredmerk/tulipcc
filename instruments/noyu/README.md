# NO-YU Ambient Synthesizer

Private listening prototype for NOYU-001 (#41). Host baseline
ed5a7bb083225c6ac91b2d0bd37beaa27fcbf4b4, AMY pin
a3bd14b6c6594ac01ee075e30e07c511bb89c471. The product module uses
the existing ABI, preset storage, MIDI Learn and LVGL widget table.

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

Version 2 uses the former MEMORY parameter ID for YANCHA. Existing
preset values and MIDI assignments at that ID now control the level of
an octave FM layer. Its operator feeds its own output back to its
phase via AMY algorithm 32, with fixed feedback 0.78 and a bounded
output gain. Dream is the soft reference, Silver Air is bright with no
FM layer by default, and Afterglow emphasizes that layer. Recall the
factory sounds to hear the new settings even if a saved session loads.

DREAM's stereo delay feedback and Freeze require access to the
instrument audio stream. The FM feedback operates per voice. Version 3
softens the Pulse layer by using a wider duty cycle and less gain, and
low-passes the FM output at 2.4 kHz. The adjustment addresses harsh
note-tracking harmonics without changing any preset or MIDI IDs. The
FM layer
changes the harmonics during a note without carrying audio from one
chord to the next. Output coloration remains in the laboratory.

## Windows listening

From the repository root, start the already built Release Modular host:

    powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Simulate-Tulip.ps1 -Configuration Release -Modular -SkipBuild

An empty catalog starts in Maintenance. From PLAY, hold the settings
gear for two seconds, release and tap CONTINUE. Select an empty bank,
tap Stage package and compare the displayed digest to the trusted build
output before tapping Install. To update NO-YU, select its existing bank.
Exit Maintenance, tap the instrument
name and select NO-YU. Choose the MIDI input and channel in the header.
The XY grid uses seven positions per axis with two independent
selectors. The three factory buttons recall Dream, Silver Air and
Afterglow. The slot controls select a destination for Recall or Save.
Save user requires an empty slot from 065 to 128.

If there is no staged package, use the existing local transfer tool:

    python -B tools/module_transfer.py --directory tulip/windows/build-standard/modular/data tulip/esp32s3/build/noyu/yancha-v3/instrument.mxp

An empty catalog also requires separately staging NOJU into a different
bank for comparison, using the same workflow and its trusted package.

## Independent build

    python -B tools/build_instrument.py windows-x86_64 instruments/noyu/instrument.c tulip/esp32s3/build/noyu/windows-review --product --version 3 --id noyu --name NO-YU --description 'Ambient Synthesizer'
    python -B tools/build_instrument.py tulip4-r11 instruments/noyu/instrument.c tulip/esp32s3/build/noyu/r11-review --product --version 3 --id noyu --name NO-YU --description 'Ambient Synthesizer'

Use fresh output directories. The R11 build uses the existing Writes
configuration. It has not been installed or exercised on hardware.

# Modula

*A little computer with a musical purpose.*

Modula is a small, open-source instrument host for the Tulip Creative Computer and Windows.
The idea is to play a whole collection of electronic instruments on the same little machine, one at a time.
Plug in a MIDI keyboard and meet **NOJU**, the first instrument in the collection.

![NOJU on a Tulip R11 with a MIDI keyboard in the foreground](docs/design/modula-noju.webp)

[Installation, backup and recovery](docs/INSTALL.md) | [Draft release notes](docs/RELEASE_NOTES_1_0_0.md) | [Distribution review](docs/RELEASE_FINAL_001.md)

[Build and play on Windows](docs/WINDOWS.md#build-and-run) · [R11 hardware status](#playing-on-the-r11) · [Build an instrument](docs/INSTRUMENTS.md) · [Roadmap](ROADMAP.md)

## One computer, many instruments

Imagine a small box that could be a polyphonic synthesizer today, a vintage string machine tomorrow
and a rather primitive drum machine the day after.

**The hardware stays the same. The instrument changes.**

Modula takes care of MIDI, the screen, preset storage and audio output. Each instrument brings its own
sound, controls and bank of presets. That leaves the person building it free to decide what happens
when you turn a knob or hold a note a little longer.

## The instrument collection

**NOJU is the only instrument you can play today.** It comes built into Modula.
We plan to explore switching between built-in instruments after the first stable release.

| Instrument | Inspiration | Status |
| --- | --- | --- |
| [NO-JU](#meet-noju) | Early polyphonic analogue synthesizers | Playable now |
| NO-NA | Logan String Melody II | Planned |
| Pocket synth | Casio VL-1 | Idea |
| Rhythm machine | Early analogue drum machines | Idea |
| Tape player | The wobble of an old tape | Idea |

```mermaid
flowchart TB
    K[MIDI keyboard] --> M["Modula<br/>Instrument host"]
    T[Touchscreen or mouse] --> M
    M <--> P[Preset storage]
    M --> N[NO-JU]
    M -.-> S[NO-NA]
    M -.-> D[Rhythm machine]
    M -.-> X[Your instrument]
    N --> A["AMY sound engine"]
    S -.-> A
    D -.-> A
    X -.-> A
    A --> O[Stereo audio]
```

The solid lines show how NOJU works today. Dotted lines show where future instruments could fit.
Only one instrument plays at a time.

### Playing other instruments

Sometimes the sound you want is already sitting next to you on the desk.
After 1.0.0, we’d like to explore two small MIDI tools for Modula.

- **A simple step sequencer** to send a repeating bass line to an external synth through the R11’s TRS MIDI output.
- **A small MIDI control surface** with just a few on-screen knobs or sliders for the controls you reach for most.

In either case, Modula would send the notes or control changes. The other instrument would make the sound.

## Small is beautiful

We have a soft spot for little keyboards. The ones with a handful of switches,
a built-in speaker and, occasionally, a rather questionable drum machine.

On the Tulip, a single ESP32-S3 has to make the sound, listen to the keyboard and keep the screen up to date.
There’s only so much room for each of those jobs. So we start with a sound we like,
choose a few controls that make it interesting to play and see how far we can take it.

*We believe that an instrument can be technically modest and musically interesting.*

## Meet NOJU

NOJU is a six-voice synth with two tones and 24 controls on a single screen.
It makes round bass sounds, soft pads, slightly imperfect strings
and a few other noises we happen to like.

NOJU grew out of [Tulip’s Juno-6 instrument](tulip/shared/py/juno6.py).
We kept AMY as the sound engine and rebuilt the instrument in native C, so it runs without
MicroPython or TinyCC. We made [16 sounds of our own](docs/NOJU_BANK_001_RESULTS.md)
and [excluded the inherited Juno factory bank](docs/NOJU_001B1_RESULTS.md) from both native builds
because we couldn’t verify permission to redistribute it.

Each row on the screen shapes one of the two tones. Pick a sine, triangle or pulse wave on the left.
Mix the tones and adjust their brightness in the middle. On the right, set how quickly each tone
comes in and how long it lingers after you let go.

Try **Low Tide** with a repeating bass line. Turn down the upper tone until only the deep sine wave remains,
then bring it back a little at a time. Switch to **Amber String** and hold a chord.
Listen to the two tones beating gently against each other.

| What you can do | How it works |
| --- | --- |
| Play up to six notes at once | Use velocity and the sustain pedal to shape a phrase. |
| Change sounds mid-phrase | Step through presets, search by name or number, or send MIDI Program Change. |
| Keep a sound you like | Choose from 16 original sounds and save your own variations in 64 user slots. The bank has 128 positions in all. |
| Stop a stuck note | Tap **PANIC** to silence the voices and keep your sound ready to play. |

## The sound of AMY

[AMY](https://github.com/shorepine/amy), created by Brian Whitman and contributors, makes the sound as you play.
One of our favourite tricks is to give one tone a sharp attack and let the other swell slowly.
With a single keystroke you get a pluck that opens into a pad.

AMY can also play samples and use one wave to change the pitch of another, a technique called FM synthesis.
There’s plenty left for us to explore on this little board.

## From Tulip to Modula

Brian Whitman and the contributors to the [Tulip Creative Computer](https://github.com/shorepine/tulipcc)
brought music, graphics and programming together on a small computer. Modula is an independent, unofficial project
built on their work.

The inspiration comes from the synths of the 1970s and 1980s. You could leave one hand on the keys and reach
for a control with the other. That gesture guides the design of Modula, from the single-screen layout to the
priority we give sound and MIDI when the instrument is busy.

## Playing on the R11

**Development hardware only.** The [R11 prototype](https://github.com/fredmerk/tulipcc/issues/30) accepts a MIDI keyboard through **MIDI IN (TRS)** or a compatible USB MIDI controller through **USB-KEY**, one input at a time.
The prototype runs on a prepared TULIP4_R11. The current prototype expects a 1024 × 600 touchscreen configuration.

On R11, **Writes** remembers the last confirmed MIDI input and channel across instruments and restarts. First boot and older channel-only settings use **MIDI TRS** when ready, otherwise **Unassigned**. A saved **USB MIDI** choice appears grey while waiting for a compatible controller. Audio and controls start immediately. Connecting or reconnecting the controller activates USB automatically. Choose **MIDI TRS** or **Unassigned** to cancel the wait. **Volatile** starts with the defaults each time.

Stock boards may differ. Hardware qualification is ongoing and the default development build keeps audio off.

### Installation and risks

[Private 1.0.0](ROADMAP.md#private-100-contract) covers the prepared development unit. [Generic installation and recovery](https://github.com/fredmerk/tulipcc/issues/13) remain open for public qualification.

Firmware flashing can erase user data or leave the device unable to boot.
Development flashing requires a verified backup, a compatible R11 and a
recovery plan. Review the documented procedure before writing to a device.
End-user installation and rollback are still pending. The software is provided
as is, without warranty, under the applicable licenses.

Installation and use are at your own risk.
To the fullest extent permitted by applicable law,
the authors and contributors accept no liability for
hardware damage, data loss, device malfunction or
inability to restore the original firmware.

[Development validation and recovery](docs/M1_012B3C2C_VALIDATION.md#on-demand-recovery) ·
[Installation and recovery status](docs/TECHNICAL_DEBT.md#end-user-installation-and-recovery)

## Build and explore

- [Native Windows x86-64 setup](docs/WINDOWS.md) and [desktop tasks](.vscode/README-desktop.md)
- [Native ESP32-S3 TULIP4_R11 firmware build](.vscode/README-esp-idf.md)
- [Roadmap](ROADMAP.md), [audit evidence](docs/audit/README.md) and [origin of the name](docs/ORIGIN.md)
- [Instrument guide](docs/INSTRUMENTS.md) and [module API](docs/MODULA_MODULES.md)
- [Factory sound guide](docs/NOJU_BANK_001_RESULTS.md) and [preset contributions](CONTRIBUTING.md)

<details>
<summary>Native builds and project history</summary>

Both targets use C, AMY and LVGL. Windows x86-64 uses SDL2. The ESP32-S3 build uses ESP-IDF and LittleFS.
Instruments are statically linked. Native builds run independently of MicroPython and TinyCC.
AMY is the sole project submodule. CPython runs build and test tools on the host.
[Native build validation](docs/MICROPYTHON_RETIREMENT_E5_RESULTS.md)

Legacy Tulip builds, including Linux, macOS, WASM, AMYboard, VCV Rack and
other ESP32-S3 boards, are retired from the supported Modula build paths.
Their source revisions and build inputs are recorded in the
[historical build manifest](docs/LEGACY_TULIP_BUILD_MANIFEST.md).

</details>

## Credits and licenses

Modula builds on Tulip, [AMY](https://github.com/shorepine/amy),
[LVGL](https://github.com/lvgl/lvgl), [ESP-IDF](https://github.com/espressif/esp-idf),
[MicroPython](https://github.com/micropython/micropython) and other contributors'
work. Existing copyright, attribution, license and distribution obligations
apply.
[Credits](CREDITS.md) · [Original license](LICENSE) · [Component licenses](LICENSES/README.md) ·
[Third-party notices](THIRD_PARTY_NOTICES.md) · [License inventory](docs/audit/LICENSE_AUDIT.md)

NOJU is a working name. The original credits and license notices remain in place.
Final source and binary packages still require provenance and redistribution checks.
[Sound provenance](docs/NOJU_001B1_RESULTS.md)

*Cover illustration adapted with ChatGPT from two photographs of the working R11 prototype by Fred Merk. Illustration © 2026 Fred Merk, licensed under the [MIT License](LICENSE).*

# Modula

*A little computer with a musical purpose.*

Modula turns the Tulip Creative Computer into a small, standalone electronic instrument.
Plug in a MIDI keyboard and play **NOJU**, a six-voice synth with two tones and 24 controls on a single screen.
You can also play it on Windows.

![NOJU on a Tulip R11 with a MIDI keyboard in the foreground](docs/design/modula-noju.webp)

[Build and play on Windows](docs/WINDOWS.md#build-and-run) · [R11 hardware status](#playing-on-the-r11) · [Build an instrument](docs/INSTRUMENTS.md) · [Roadmap](ROADMAP.md)

## Small is beautiful

We have a soft spot for little keyboards. The ones with a handful of switches,
a built-in speaker and, occasionally, a rather questionable drum machine.

On the Tulip, a single ESP32-S3 has to make the sound, listen to the keyboard and keep the screen up to date.
There’s only so much room for each of those jobs. So we start with a sound we like,
choose a few controls that make it interesting to play and see how far we can take it.

*We believe that an instrument can be technically modest and musically interesting.*

## Meet NOJU

NOJU is our first attempt. It makes round bass sounds, soft pads, slightly imperfect strings
and a few other noises we happen to like.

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

## One instrument at a time

NOJU is the only instrument built in today. Modula takes care of MIDI, the screen, presets and audio output.
We’d like someone building the next instrument to spend most of their time deciding how it should sound
and what each knob should do.

```mermaid
flowchart LR
    K[MIDI keyboard] --> M[Modula]
    T[Touch or mouse] --> M
    P[Preset bank] <--> M
    M --> N[NOJU]
    N --> A[AMY]
    A --> S[Stereo out]
```

### A few ideas for later

- A pocket synth inspired by the Casio VL-1.
- A string machine inspired by the Logan String Melody II.
- A simple rhythm box in the spirit of early analogue drum machines.
- A sample player that makes a little music out of the wobble of an old tape.

These are sketches for instruments we’d enjoy playing.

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
Stock boards may differ. Hardware qualification is ongoing and the default development build keeps audio off.

### Installation and risks

Current app-only board tests use a prepared lab device. [Standalone installation](https://github.com/fredmerk/tulipcc/issues/13) and verified recovery remain required before release.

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

NOJU is a working name. The native builds use [original sounds](docs/NOJU_BANK_001_RESULTS.md) and exclude the inherited Juno factory bank.
Final source and binary packages still require provenance and redistribution checks.
[Sound provenance](docs/NOJU_001B1_RESULTS.md)

*Cover illustration adapted with ChatGPT from two photographs of the working R11 prototype by Fred Merk. Illustration © 2026 Fred Merk, licensed under the [MIT License](LICENSE).*

# Modula

*Technical underneath. Musical on the surface.*

Modula turns the Tulip Creative Computer into a hands-on electronic instrument and runs on Windows too.
Its first synth, **NOJU**, puts six voices, two layers of sound and 24 controls on one screen.
Hold a chord on your MIDI keyboard, sweep the filter and switch sounds without lifting your fingers.

![NOJU on a Tulip R11 with a MIDI keyboard in the foreground](docs/design/modula-noju.webp)

[Build and play on Windows](docs/WINDOWS.md#build-and-run) · [R11 hardware status](#playing-on-the-r11) · [Build an instrument](docs/INSTRUMENTS.md) · [Roadmap](ROADMAP.md)

## Play NOJU

Start with **Low Tide**. Play a bass line, then turn down the upper tone until only the deep sine wave remains.
Bring it back in as the pattern repeats. Switch to **Amber String**, hold a chord and listen to the two layers drift against each other.

Each row on the screen is a complete tone. Start on the left with a sine, triangle or pulse wave.
Move across to mix the two tones, place them in stereo and shape their brightness.
On the right, set how quickly each tone rises and how long it lingers when you let go.

| What you can do | How it works |
| --- | --- |
| Play up to six notes at once | Use velocity and the sustain pedal to shape a phrase. |
| Change sounds mid-phrase | Step through presets, search by name or number, or send MIDI Program Change. |
| Keep a sound you like | Choose from 16 original sounds and save your own variations in 64 user slots. The bank has 128 positions in all. |
| Stop a stuck note | Tap **PANIC** to silence the voices and keep your sound ready to play. |

## The sound of AMY

[AMY](https://github.com/shorepine/amy) generates the sound as you play. A pair of simple waves, tuned a little apart,
can make a chord shimmer. Give one a sharp attack and let the other swell slowly, and the same keystroke
becomes a pluck that opens into a pad.

AMY can also play samples and use one wave to change the pitch of another, a technique called FM synthesis.
That gives future instruments a much wider palette, from bell-like keys to percussion.

## One instrument at a time

Modula handles the keyboard, screen, presets and audio output. Each instrument defines its own sound and controls.
Today NOJU is built in. The goal is to make a new instrument easy to build without writing another MIDI driver or preset manager.

```mermaid
flowchart LR
    K[MIDI keyboard] --> M[Modula]
    T[Touch or mouse] --> M
    P[Preset bank] <--> M
    M --> N[NOJU]
    N --> A[AMY]
    A --> S[Stereo out]
```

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

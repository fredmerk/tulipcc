# Modula

*Technical underneath. Musical on the surface.*

Modula is an independent, unofficial firmware project derived from the
[Tulip Creative Computer](https://github.com/shorepine/tulipcc), created by Brian
Whitman and contributors. Tulip brings synthesis, graphics and programming
together in a compact creative computer. Modula takes that foundation in a
different direction, toward a dedicated electronic instrument.

Modula grew out of a personal interest in embedded
engineering, electronic music and the creative
possibilities of constrained hardware.

## Philosophy

Music comes first. We value sound character over feature count and work on
reliability before adding capabilities. A simple architecture with one active
instrument at a time makes efficient use of limited memory and processing
power.

The design draws on electronic instruments of the 1970s and 1980s, retro
computing and industrial design. Hardware limitations help shape the sound and
the controls. The aim is a simple, immediate interface with a character of its own.

Today Modula is for embedded developers, synthesizer enthusiasts, hardware
hackers, DIY musicians and open-source enthusiasts who enjoy working close to
the hardware. In time, we want adventurous musicians to be able to play it
without learning to program.

## Technical direction

Modula uses native C with statically linked instrument modules.
Both native builds use AMY for synthesis and LVGL for graphics.
The first instrument is provisionally named NOJU. Windows runs as a
standalone application with SDL2.
The ESP32-S3 firmware uses ESP-IDF and LittleFS. Clean builds and runtime
dependency checks confirmed that native Windows x86-64 and ESP32-S3
TULIP4_R11 are independent of MicroPython and TinyCC. AMY is the sole project
submodule. Host CPython remains part of the build and test tooling.
[Instrument module API](docs/MODULA_MODULES.md)
[Retirement validation](docs/MICROPYTHON_RETIREMENT_E5_RESULTS.md)

## Development status and hardware

[Modula 1.0.0](ROADMAP.md#release-contract-and-remaining-work) requires acceptance on both native targets. TULIP4_R11 is the product and real-time reference. Windows x86-64 is a supported release target and development simulator. Windows has a [NOJU user bank](docs/WINDOWS.md#noju-user-sounds-preset-001-accepted) and manual MIDI selection. Live recall, Program Change and persistent MIDI preferences remain release work.
The tested R11 setup has conditional acceptance for development use. Full
hardware qualification is still pending. Modula's R11 firmware keeps audio
disabled by default. Audio was enabled for supervised testing.
[R11 validation](docs/M1_012B3C2C_VALIDATION.md#conditional-development-acceptance-and-consolidation-review) ·
[Remaining qualification work](docs/TECHNICAL_DEBT.md#r11-hardware-qualification-and-activation)

## Build and development

- [Native Windows x86-64 setup](docs/WINDOWS.md) and [desktop tasks](.vscode/README-desktop.md)
- [Native ESP32-S3 TULIP4_R11 firmware build](.vscode/README-esp-idf.md)
- [Roadmap](ROADMAP.md), [audit evidence](docs/audit/README.md) and [origin of the name](docs/ORIGIN.md)

Legacy Tulip builds, including Linux, macOS, WASM, AMYboard, VCV Rack and
other ESP32-S3 boards, are retired from the supported Modula build paths.
Their source revisions and build inputs are recorded in the
[historical build manifest](docs/LEGACY_TULIP_BUILD_MANIFEST.md).

## Credits and licenses

Modula builds on Tulip, [AMY](https://github.com/shorepine/amy),
[LVGL](https://github.com/lvgl/lvgl), [ESP-IDF](https://github.com/espressif/esp-idf),
[MicroPython](https://github.com/micropython/micropython) and other contributors'
work. Existing copyright, attribution, license and distribution obligations
apply.
[Credits](CREDITS.md) · [Original license](LICENSE) · [Component licenses](LICENSES/README.md) ·
[Third-party notices](THIRD_PARTY_NOTICES.md) · [License inventory](docs/audit/LICENSE_AUDIT.md)

NOJU is the provisional name of Modula's first native instrument. Modula
develops its own instrument identity and sounds on the Tulip and AMY
foundation. Its releases are intended to carry original or expressly licensed
assets with their attribution. The native builds include four original sounds
and exclude the inherited Juno factory bank. Verification
of the final source and binary packages remains a release prerequisite.
[Preset contribution policy](CONTRIBUTING.md) ·
[Preset provenance and validation](docs/NOJU_001B1_RESULTS.md)

## Installation and risks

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

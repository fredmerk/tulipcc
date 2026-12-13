# M1-008C module architecture review and final validation

M1-008C covers the architecture review and regression work previously assigned
to M1-008D. The native Windows host runs Juno-6 on MIDI channel 1 with preset 0
and six voices.

## Review

- The read-only registry and descriptors have process lifetime. The host owns
  the mutable slot and serializes lifecycle calls on the audio-control thread.
  Juno stores its channel in the slot and owns that channel assignment while
  active. AMY owns and releases the voices and oscillator state.
- The descriptor validator bounds state to 1–1,024 bytes and requires
  power-of-two alignment up to 16 bytes. The slot is 16-byte aligned, starts
  zeroed and places two 16-byte canaries directly beside the requested range.
  Guard damage faults the slot and suppresses further callbacks.
- AMY can reject a voice request or register voices without oscillator
  blocks. Activation now checks channel ownership and verifies the six voice
  assignments under the existing render lock. If setup is incomplete, Juno
  releases any partial assignment. The framework leaves the slot inactive and
  the Windows host unloads it and exits with a failure status.
- WinMM can enqueue during startup. The audio-control thread begins routing
  after activation, and ends routing before deactivation. The SDL thread stops
  delivering UI events before signaling teardown and joins the control thread
  before closing WinMM. Module callbacks stay on the control thread, with
  startup and shutdown sharing AMY's existing render lock. The audio
  render function gained no module dispatch or waits.
- Adding an instrument requires its source, descriptor and a registry entry.
  Callbacks already receive their state explicitly. The current single slot
  and fixed channel selection are host and Juno choices. Future concurrent
  instances will need caller-selected slots and channel ownership without
  changing how descriptors are defined.

## Automated validation

| Check | Result |
| --- | --- |
| Windows native Debug and Release | Both builds passed using `Build-Desktop.ps1 -NativeLvgl`. |
| Windows standard Debug and Release | Both builds passed using `Build-Desktop.ps1`. |
| Windows smoke suite | 16 of 16 passed in each configuration. The sandbox blocked audio initialization in 12 cases per configuration. The previous build showed the same device error. The 12 affected cases per configuration passed with device access. |
| Module foundation | Registry, descriptor and lifecycle checks passed, including retry after activation failure. Separate leading- and trailing-canary cases passed. |
| Windows MIDI queue and build identity | Both standalone test programs passed. |
| ESP32-S3 `TULIP4_R11` | Firmware build passed using `Build-Tulip.ps1` and ESP-IDF 5.4.1. |
| `git diff --check` | Passed. |

The Windows builds report VERSION `0.0.0-dev`, target `windows-x86_64`,
revision `aee454529cb7bbb8171ffce3822973f4764917ca` and `dirty=true`. They
were built from that revision with the reviewed changes applied. The pre-existing
local settings and MicroPython edits were preserved. The Windows builds and
focused C tests used workspace GCC 15.2.0. Logs, build identities and pinned
submodule revisions are under `.idf/m1-008c/`.

| Windows executable | Bytes | SHA-256 |
| --- | ---: | --- |
| Native Debug | 17,327,573 | `3e46861b36cca5ad39f59111ebc6d862637fae4bdb5c55f202d42d12a035ff42` |
| Native Release | 16,293,580 | `eda70fc156b9043d65be77785bc420a466570ebeffdbe7e7a53c1fa6b924a5a4` |
| Standard Debug | 27,527,755 | `9f3686e0586ccd738722a663a1e71eb4e3f4209fcbfd865197009b42385f719f` |
| Standard Release | 26,507,894 | `0c399ef3fcf1fe6f63c0dfd5751f55ffe1773856971070af21347873e0b6649c` |

ESP-IDF reported `tulip-windows-baseline-18-gaee45452-dirty` for the ESP32-S3
build at the same source revision. The 3,167,744-byte image leaves 567,808 bytes
(15%) of the smallest application partition free. Its SHA-256 is
`09416f9ee4e838e92aa3e584c621061f538f73436c545a57e636dfa0949ada23`.

## Remaining limitations

The Windows smoke tests exercised native Juno startup, scripted notes,
mute and restore controls, and unload while a note was held. The WinMM test
opened the Arturia KeyStep ports and checked driver submission. Physical MIDI
delivery and audible playback quality were outside this validation.
ESP32-S3 validation was build-only. Flashing and on-device checks remain
pending.

Canaries detect adjacent writes at lifecycle boundaries. They provide no
protection against arbitrary invalid memory accesses. The focused tests
exercise framework activation failure with a fixture. Forcing AMY resource
exhaustion in the integrated host remains future fault-injection work.
Future audio work can measure contention on AMY's render lock and deadlines
under representative load.

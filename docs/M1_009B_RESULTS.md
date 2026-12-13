# M1-009B native Windows AMY and MIDI isolation

The native AMY connector keeps AMY setup, the linked drum kit, the UI sine
voice, Juno preset setup and the C MIDI mapping hook. Its public header no
longer imports MicroPython. Juno uses the same module callbacks, oscillator
allocation checks and render lock through that header.

Native Windows now compiles out the Python MIDI queue and SysEx snapshot,
MIDI and overload callbacks, and the QSTR-based `amy.message` formatter. The
native build omits `tsequencer.c`, and the remaining `_tulip` binding excludes
the associated Python MIDI and sequencer observer APIs and GC roots. The
standard and firmware targets still compile their Python paths.

The MIDI input hook still lets AMY handle mappings on channels with
instruments. It forwards short messages for channels without instruments to
the existing mapping handler. The WinMM queues, control-thread routing, and AMY
and module startup and shutdown ordering are the same as in M1-008C.
[Dependency analysis](M1_009A_RESULTS.md) · [Module validation](M1_008C_RESULTS.md)

## Validation

The Windows builds used workspace GCC 15.2.0. The native configurations used
fresh object directories to avoid reusing old QSTR fragments. The previous
directories were preserved alongside the new ones. Build logs, object
inspection and the mapping probe are under `.idf/m1-009b/`.

The Windows executables report VERSION `0.0.0-dev`, target
`windows-x86_64`, revision `70a5729f01253bd55f8bbb7187e11a952baa91ad`
and `dirty=true`. That revision was built with the M1-009B changes applied
and the pre-existing local settings and MicroPython edits preserved.

| Check | Result |
| --- | --- |
| Native Windows Debug and Release | Both builds passed using `Build-Desktop.ps1 -NativeLvgl`. |
| Native Juno smoke tests | Both tests passed in each configuration. They covered preset 0, six assigned voices, the scripted Note On/Off sequence, and unload during a held note. |
| Standard Windows Debug | `Build-Desktop.ps1` passed. The Python MIDI observer and WinMM driver-output smoke cases passed. The build retained the observer roots and formatter QSTR. |
| Module foundation and WinMM queue | Registry, descriptor, lifecycle and both canary cases passed. The queue harness passed short-message copy, wraparound, overflow recovery and shutdown under input. |
| ESP32-S3 `TULIP4_R11` | `Build-Tulip.ps1` passed with ESP-IDF 5.4.1. |
| `git diff --check` | Passed. |

| Windows executable | Bytes | SHA-256 |
| --- | ---: | --- |
| Native Debug | 17,211,175 | `044a2b54744c07e2db665ba3cbfed6eff95c80e7937612300a70918bfc27409d` |
| Native Release | 16,197,350 | `94760baaab8972e24cc48aebd9b3beebad2eb5a45cbdf1e56d227ec88b9b71c4` |
| Standard Debug | 27,527,755 | `2d1a4af056cf6b7f4d0393b7d2d7cf9cfe47796b7750f261326ce66e9a5f19b0` |

The firmware reports `tulip-windows-baseline-20-g70a5729f-dirty` for
`esp32s3`. The 3,167,744-byte image leaves 567,808 bytes (15%) free in
the smallest application partition. Its SHA-256 is
`7fe2f63546a3542698e95851e3e29d479cea9f5ebaafd7bfa45eb3166c603c3d`.
Firmware validation was build-only. Windows smoke ran with local device
access and checked driver submission. Physical MIDI delivery and audio
deadlines remain unverified.

In both native configurations, compiler `.P` files, `nm -u` and
`objdump -r` show no MicroPython headers, undefined symbols or relocations
in `amy_connector.o`, `juno_module.o`, `win_midi.o` or
`win_midi_bridge.o`. The link response omits `tsequencer.o`. Generated
QSTR and root-pointer files omit the inspected formatter and observer
entries. The hook still references `instrument_number_exists` and
`midi_msg_handler`. AMY setup still references `tulip_win_midi_output`.

The mapping probe links the actual native connector, module and AMY build
objects and starts AMY with audio disabled. It checks that the Juno channel
does not dispatch through the fallback and that the full C routing path
queues its CC mapping once. It calls the connector hook directly for a
channel without an instrument and verifies that the configured CC mapping
queues a change. The probe also checks that the hook ignores empty messages
and SysEx. The full route queues two copies of the configured CC change
on that channel because AMY dispatches the mapping before the connector
fallback. The previous and current Release hooks have identical machine
instructions and relocations. This existing behavior is outside the
isolation change.

## Remaining dependencies

The rest of the native executable still links MicroPython for its shared
entry, HAL, display and binding code. The native PE still contains
`mp_init`, `mp_execute_bytecode` and `tulip_module`. The native build uses MicroPython
Make rules, generated headers and `mpy-cross`. The next migration step is to
isolate the native entry, console and display before removing those build
dependencies.

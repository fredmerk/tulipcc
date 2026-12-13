# M1-009C native Windows entry point and console

Both Windows configurations use the Win32 and CRT console helper in
`win_console.c`. It attaches to the parent console or allocates one for
`--console`, preserving redirected streams. The Python `tulip.win_console()`
wrapper uses the same helper and refreshes the REPL's cached input handle after
successful attachment.

The native entry compiles out its direct MicroPython includes and VM heap,
REPL, scheduler and exception paths. The Python stderr printer and uncaught
NLR handler now live in `win_mphal.c`, where the remaining VM objects can
resolve them. Command parsing, the native Ctrl-C handler, storage, diagnostic
exit codes and the order of SDL, audio, MIDI and module startup and shutdown
keep their existing paths. [Dependency analysis](M1_009A_RESULTS.md)

## Dependency evidence

In both native builds, `nm` and `objdump -r` show no MicroPython symbols or
relocations in `main.o` or `win_console.o`. The compiler's `win_console.P`
has no MicroPython prerequisites. The entry's `main.P` no longer lists
direct VM inputs such as `py/compile.h`, `py/repl.h`, `pyexec.h` or
`genhdr/mpversion.h`. It still reaches `py/runtime.h`, `py/mphal.h` and
`genhdr/qstrdefs.generated.h` through shared `display.h` and its helpers.
Display header and UI glue isolation belongs to M1-009D.

The native link response still includes `win_mphal.o` and the residual
MicroPython and display objects. The HAL defines `mp_stderr_print` and
`nlr_jump_fail`. The standard entry references the printer for Python
exceptions, while the native entry and Win32 console helper have no reference
to either symbol. The native build still uses the existing MicroPython build
and generation rules.

## Automated validation

| Check | Result |
| --- | --- |
| Native Windows Debug and Release | Both builds passed using `Build-Desktop.ps1 -NativeLvgl`. |
| Native targeted smoke tests | Four cases passed per configuration. Covered binary storage round trip, startup with an invalid storage path, video failure and Python command rejection, and window close during a held Juno note. |
| Console and redirected output | The Debug probe verified parent-console attachment. The Release probe verified a distinct console allocated by `--console`. Both preserved redirected stdout and exited with code 0 after a real Ctrl-C during the held note, reporting zero Juno voices and LVGL teardown before the scheduled Note Off. A separate Release invocation verified redirected help output on stderr under `--console`. |
| Build identity | The standalone test passed. `--build-info` on all three binaries matched their generated identity JSON. |
| Standard Windows Debug | `Build-Desktop.ps1` passed. The Python imports and exit-status smoke case passed. |
| `git diff --check` | Passed. |

The Ctrl-C probe used isolated Windows consoles and checked process membership
before sending each event. The probes used scripted MIDI and local Windows audio
devices. Physical MIDI delivery and audio deadlines remain unverified.

The executables report version `0.0.0-dev`, target `windows-x86_64`,
revision `4bdda9d46df0f036fdc02f3508d043dfb856d3e8` and `dirty=true`.
The builds include the M1-009C worktree changes. The pre-existing local settings
and MicroPython edits were preserved. Logs, build identities and object
inspection are under `.idf/m1-009c/`.

| Windows executable | Bytes | SHA-256 |
| --- | ---: | --- |
| Native Debug | 17,212,179 | `ab53520bc9cbd3b741af1c177de3b5b79d71c333b30fce1767a1e34c407a8acb` |
| Native Release | 16,198,706 | `0d5f4b6ff8515bf5f7a289c2f7f6271b424842b10adc50560c54d2ba9c8fd022` |
| Standard Debug | 27,529,811 | `e335647132dbe9ed585f726cfc2e2f3b36607a29d7e5304ed6274dcfb04a713b` |

## M2 review

M1-009B found that a configured MIDI CC mapping on a channel without an
instrument queues twice because AMY dispatches it before the connector's
fallback. The native MIDI behavior is the same in this step.
[M1-009B mapping evidence](M1_009B_RESULTS.md#validation)

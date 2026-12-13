# M1-009A residual MicroPython dependencies in native Windows

The native Windows executable starts and stops without initializing a MicroPython
VM. It still compiles 200 MicroPython objects as linker inputs and retains VM
code in both Debug and Release. The active Windows console helper also lives in
the same translation unit as the Python HAL. Removing the VM therefore requires
separating a few live C entry points from the Python bridges, then changing the
native build inputs.

## Evidence and scope

The source under review is `2a21212b69f2c36728007bf42ec14bd2ee72c6ef`.
The existing native Debug and Release binaries report `windows-x86_64`,
VERSION `0.0.0-dev`, revision `aee454529cb7bbb8171ffce3822973f4764917ca`
and `dirty=true`. Their hashes match the M1-008C binaries built with the
reviewed changes applied. The MicroPython pin is
`82e69df33e379bf491bea647e217d6d56c5b8090`. This review used the M1-008C
artifacts and smoke results, with no rebuild or new audio, MIDI or timing run.
[M1-008C build identities and validation](M1_008C_RESULTS.md)

M1-004A describes the original Windows VM boot, VFS, scheduler and LVGL
bindings. M1-005 moved WinMM delivery onto the native AMY path. M1-006 added
the C LVGL UI, M1-007 added native storage and disabled the remaining AMY VM
observers, and M1-008 moved Juno into the native module lifecycle.
[M1-004A](audit/M1_004A_ARCHITECTURE.md) · [M1-005](M1_005_RESULTS.md) ·
[M1-006](M1_006_RESULTS.md) · [M1-007](M1_007_RESULTS.md) · [M1-008C](M1_008C_RESULTS.md)

Each native `link-args.txt` has 536 objects, including 126 MicroPython
`py/`, 62 `extmod/`, two `shared/libc/`, five port and five other shared
objects. The 200 count excludes paths through `../../micropython/../` that
resolve to Tulip, AMY or LVGL. Both final PE symbol tables contain `mp_init`,
`mp_deinit`, `mp_compile`, `mp_execute_bytecode`, `gc_alloc`,
`mp_sched_schedule`, `qstr_find_strn`, `mp_vfs_open` and `tulip_module`.
`nm` reports 1,027 distinct defined `mp_` names in Debug and 943 in Release.
Neither PE imports a Python DLL. A response file records linker inputs, a
defined symbol records code or data present in the executable, and object
relocations identify references. Runtime reachability below is based on the
native branches and hook registration.

## Residual dependency inventory

| Dependency | Purpose, consumers and evidence | Simplest removal |
| --- | --- | --- |
| **Runtime C code in the Windows HAL** | `main` calls `tulip_win_console_attach` before CLI handling, including `--build-info`. The function uses Win32 and CRT calls for console attachment, `--console` and redirected streams. `win_mphal.o` also carries REPL I/O, scheduler locks, clocks, delay and random helpers. Relocations from the console helper itself are Win32/CRT. Native Ctrl-C uses `stop_native_on_console_event`. [Entry point](../tulip/windows/main.c#L458) · [HAL](../tulip/windows/win_mphal.c#L79) | Move or conditionally isolate the existing console helper so the native target can omit the Python HAL functions. Guard the Python stderr and `nlr_jump_fail` glue in `main.c`. Preserve redirection, exit status and the native Ctrl-C handler. |
| **Runtime AMY startup and MIDI in a shared bridge** | `run_amy` starts miniaudio, registers the input hook and WinMM output, and initializes the linked drum kit and UI sine voice. The input hook validates short messages and handles native mappings before the VM gate. Release input-hook relocations lead to `instrument_number_exists` and `midi_msg_handler`. Debug still carries scheduler and MIDI snapshot relocations behind the constant-false gate. The overload and sequencer hooks are unregistered in the native configuration. Juno uses the C preset helper. [AMY connector](../tulip/shared/amy_connector.c#L233) · [Callback gate](../tulip/shared/vm_callbacks.h) · [Juno](../tulip/windows/juno_module.c) | Compile only the C startup, preset helper and mapping portion for native Windows. Exclude the Python MIDI observer ring/SysEx copy, scheduler and sequencer observers, and the QSTR-based `amy.message` formatter. Keep WinMM queue and AMY mapping semantics, including the active-channel check that avoids double delivery. |
| **Link-time Python module and helper graph** | Generated `moduledefs.h` registers `_tulip`. `objmodule.o` has a relocation from the built-in module table to `tulip_module`. `modtulip.o` references the AMY formatter, MIDI observer reader, screenshot and Python WinHTTP adapter. Both PEs retain these symbols and import `WINHTTP.dll`. This graph serves the Python APIs. The native host mounts no MicroPython VFS, boots no Python and installs no VM-backed AMY file hooks. [Module registration](../tulip/shared/modtulip.c#L2004) · [WinHTTP adapter](../tulip/windows/win_http.c#L36) · [Storage boundary](M1_007_RESULTS.md#startup-and-remaining-vm-dependencies) | Omit `modtulip.c`, the Python WinHTTP adapter, sequencer observer and VM-only helper objects from the native input list after removing their native-side references. Recheck imports. There is no native HTTP, Python file or sequencer API to replace in this step. |
| **Runtime display and link-time display glue** | SDL drives native pointer events and `lv_timer_handler`. The native frame branch omits `tulip_frame_isr`. Both builds retain `display_screenshot`, whose object references NLR, `mp_raise_*` and `write_file`; the Python binding calls it. Python touch and keyboard helpers also remain on the link. Native LVGL selects the C allocator, confirmed by `lv_mem_core_clib.o` relocations to `malloc`, `realloc` and `free`. The enumerated MicroPython allocator object has no allocator relocations. [SDL input](../tulip/shared/desktop/unix_display.c#L394) · [Display](../tulip/shared/display.c#L613) · [LVGL config](../lv_binding_micropython_tulip/lv_conf.h#L47) | Keep the native framebuffer, timers and pointer path. Exclude the Python-facing screenshot wrapper and scheduler glue from the native compile. Keep any shared C display state still referenced by display initialization or composition. Native screenshots are outside this slice. |
| **Compile-time MicroPython headers** | `native_lvgl.P` and `unix_display.P` list `py/runtime.h`, `py/mphal.h`, `extmod/vfs.h` and generated QSTR headers through `display.h`, `tulip_helpers.h`, `keyscan.h` and `polyfills.h`. `main.c` also directly includes VM, port and generated version headers. `juno_module.P` picks up `py/obj.h` through `amy_connector.h` for a Python formatter declaration Juno never uses. `polyfills.c` uses the C monotonic clock on Windows. WinMM, native storage, the module foundation and miniaudio lack these MicroPython prerequisites in their `.P` files. [Display header](../tulip/shared/display.h#L5) · [Polyfills](../tulip/shared/polyfills.h) · [Connector header](../tulip/shared/amy_connector.h) | Move Python-only declarations and includes to the code that uses them, and add direct C includes where the build previously got them transitively. Keep the native build identity header. |
| **Build-time QSTR and generated headers** | `native.mk` uses `native_qstr.py` to pass saved preprocessing arguments to MicroPython's `makeqstrdefs.py`. The native `qstr-args.txt` includes `modtulip.c` and `amy_connector.c`. The generated QSTR table includes `_tulip` and `amy_message`, and `root_pointers.h` includes MIDI, frame and sequencer state. MicroPython rules also generate compressed error text and `mpversion.h`. [Response-file rules](../tulip/windows/native.mk#L12) · [Header generators](../micropython/py/py.mk#L227) | Remove the native dependency on this pipeline after the last native input stops using VM headers or objects. Keep CPython for the existing build identity and AMY asset generation. |
| **Build-time Make rules and unused inputs** | Windows `Makefile` includes MicroPython `mkenv.mk`, `py.mk`, `extmod.mk` and `mkrules.mk`, plus port configs, and includes `PY_O` in `OBJ`. Legacy port/shared inputs serve REPL, GC, VFS and CRT helpers. The inspected native entry does not call the port `init` or `deinit`. Native link responses have no generated `lv_mpy.o` or `frozen_content.o`. The `py/frozenmod.o` input alone does not supply a frozen boot payload. The PowerShell wrapper still invokes `mpy-cross` and checks all recursive pins even on the native path. [Windows Makefile](../tulip/windows/Makefile) · [Build wrapper](../.vscode/Simulate-Tulip.ps1#L32) | Skip `mpy-cross` for native Windows independently of removing QSTR generation. Once the C inputs are clean, use a native-only source list and Make rules with the current response-file link, output paths and toolchain. Scope the native prerequisite check to repositories the native build actually consumes while preserving pin checks and full Git dirty-state reporting. |

The runtime path remains native storage and SDL/LVGL setup, then AMY and Juno
activation on the control thread before MIDI routing. On close, the UI stops
delivering events, the control thread deactivates and unloads Juno then stops
AMY, and the main thread joins before stopping WinMM and destroying the display.
`run_vm`, `mp_init`, frozen boot and VM deinit calls are excluded from the
native entry path. The C module registry uses neither QSTR nor VM state.
[Native Windows lifecycle](../tulip/windows/main.c#L546) · [Static registry](MODULA_MODULES.md)

## Proposed removal order

1. **Isolate native AMY and MIDI.** Preserve the existing setup and routing
   while excluding the Python-only connector code. Verify Debug and Release
   native connector and Juno objects have no MicroPython references or
   prerequisites. Run the module and WinMM queue harnesses and the scripted
   Juno MIDI smoke case. Check the mapping behavior for active and unused
   channels.
2. **Isolate native entry, console and display.** Separate their C interfaces
   from the Python HAL, input callbacks and screenshots. Check compiler
   prerequisites and relocations, then run the native storage and LVGL smoke
   cases, including close during a held note. Check redirected output and
   Ctrl-C shutdown with a console attached.
3. **Build from native inputs only.** Drop VM objects, generated VM headers,
   QSTR and the native wrapper's `mpy-cross` invocation. Build fresh Debug and
   Release output trees with the MicroPython submodule uninitialized in an
   isolated checkout. Inspect both link responses, dependency files and PE
   symbols/imports. Run the existing native tests against those binaries and
   verify `--build-info` still reports the correct target, version, commit and
   dirty state.

## Risks and blockers

- Debug leaves callback references that Release can optimize away. Check both
  object trees and use fresh output for final validation so old generated headers
  cannot satisfy hidden dependencies.
- The main blockers to removing `PY_O` are the mixed AMY, display and HAL
  translation units and the transitive headers above. Keep Python-facing
  callers working while changing the native source selection. Preserve the
  executable identity, response-file handling, dependency pins and notices.
- Keep queue ownership, Juno activation order, channel mapping behavior and
  shutdown ordering intact. Use the existing control and render locks. Leave
  file operations and generated-asset work outside the audio render path.
- The inspected binaries establish presence and selected references. They
  cannot quantify the size savings of a future clean link or identify every
  linker retention root. The archived smoke tests cover functional behavior,
  with physical MIDI delivery and audio deadlines outside this analysis.

## Reproducing the inspection

From the repository root, use the existing Debug or Release object tree.
`link-args.txt` lists input objects, `.P` files list compiler prerequisites,
and `genhdr` contains the QSTR and registration evidence.

```powershell
$nativeObjects = 'tulip/windows/build-standard/native/release/tulip/obj'
$toolBin = '.idf/host/w64devkit/bin'
Get-Content "$nativeObjects/link-args.txt"
Get-Content "$nativeObjects/native_lvgl.P", "$nativeObjects/juno_module.P"
Select-String -Path "$nativeObjects/genhdr/moduledefs.h" -Pattern 'tulip_module'
& "$toolBin/nm.exe" --defined-only "$nativeObjects/tulip.exe" |
    Select-String 'mp_init|mp_deinit|mp_execute_bytecode|tulip_module|mp_vfs_open'
& "$toolBin/objdump.exe" -r "$nativeObjects/py/objmodule.o" |
    Select-String 'tulip_module'
& "$toolBin/objdump.exe" -p "$nativeObjects/tulip.exe" |
    Select-String 'DLL Name'
```

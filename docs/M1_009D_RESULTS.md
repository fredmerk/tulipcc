# M1-009D native Windows display isolation

The native Windows entry, SDL display and shared rendering code use C
interfaces. The display, keyboard and clock headers no longer pull in
MicroPython runtime, HAL or VFS headers. The C keyboard scan and CP437
conversion code remains available to the shared text framebuffer.

The screenshot implementation lives with its Python binding. Standard
Windows and ESP32-S3 use the existing PNG encoding, display restart and VFS
error handling. The native build excludes the Python screenshot and input
callback bindings, REPL keyboard dispatch, and the VM-scheduled LVGL input
drivers. Native SDL pointer input and LVGL timers continue to drive the
instrument UI. The Windows linker still receives MicroPython runtime
objects, and the build still runs the existing QSTR and mpy-cross rules.

## Native object inspection

In both native builds, the compiler's `.P` prerequisite files, `nm` symbol
tables and `objdump -r` relocations showed no MicroPython headers, generated VM
headers, symbols or references in `main.o`, `native_lvgl.o`, `unix_display.o`,
`display.o`, `keyscan.o`, `polyfills.o`, `bresenham.o`, `lvgl_u8g2.o`,
`u8g2_fonts.o` or `u8fontdata.o`. The entry still uses the generated build
identity header. Both native link response files omit `ui.o`. The remaining
native `modtulip.o` has no Python screenshot, key injection, frame, touch,
keyboard, UI switch or UI quit callback bindings.

Standard Debug retained the screenshot encoding, VFS and NLR relocations in
`modtulip.o`, the Python scheduler and interrupt relocations in `keyscan.o`,
and touch and LVGL scheduling relocations in `ui.o`.

## Validation

| Check | Result |
| --- | --- |
| Windows native Debug and Release | Both built with `.vscode/Build-Desktop.ps1 -NativeLvgl`. Five targeted cases passed per build. Covered storage round trip and startup failure, video failure and Python option rejection, scripted Juno MIDI playback, and resizing, muting, restoring volume and closing the SDL window during a held note. |
| Windows standard Debug | Built with `.vscode/Build-Desktop.ps1`. Five cases passed. Covered build identity, Python imports and exit status, LVGL launcher and instrument apps, PNG screenshots and error handling, and keyboard input and repeated window close with stdin open. |
| ESP32-S3 `TULIP4_R11` | Built with `.vscode/Build-Tulip.ps1` and ESP-IDF 5.4.1. The image fits the smallest app partition with 567,872 bytes free (15%). |
| `git diff --check` | Passed. |

The Windows tests used `tools/test_windows.py` with Discrete 4 playback 3/4
(index 2) and recording 1/2 (index 0). The sandbox runs could not open the
playback device for the two live native tests in each configuration. Both
passed when rerun with local audio access. The MIDI input was scripted.
Physical MIDI delivery, audio deadlines and on-device ESP32 behavior remain
unverified.

## Build identity

The Windows executables report version `0.0.0-dev`, target `windows-x86_64`,
revision `02ac677935701890d342d56c7929534500e2c1c6` and `dirty=true`. Each
`--build-info` result matched its generated JSON. Builds used the M1-009D
worktree, w64devkit GCC 15.2.0, SDL 2.30.9 and Python 3.11.9. Existing
MicroPython worktree edits and the local VS Code settings were preserved.

| Windows executable | Bytes | SHA-256 |
| --- | ---: | --- |
| Native Debug | 17,102,278 | `a0ac33fa09127523825b8ae2c53eb487c87d1cd5527932dfefb8a433f89d15ab` |
| Native Release | 16,137,123 | `d3c509d1a5cb4c9fc444e7d724a62b2404f67b3ba8d16787e64732fa8c708dfd` |
| Standard Debug | 27,520,102 | `dd259beac5d324da28185a20f3eb579d4a4544ef5e50ca3bbbc99dbfbdccb4d6` |

The `esp32s3` firmware reports project version `tulip-windows-baseline-24-g02ac6779-dirty`
for the same Git revision and dirty worktree. The `TULIP4_R11` image is
3,167,680 bytes with SHA-256
`3ec69d257f723814f2338f5587b0166ce76fa36c70b2778f361cf069901a4ad1`.

Build logs, smoke results and object inspection are under `.idf/m1-009d/`.

# M1-006 Native LVGL

The Windows simulator has a `-NativeLvgl` build configuration. It extends the
M1-005 native MIDI run loop with a label, a mouse-operated master volume
slider and a button that restores full volume. The standard Windows build
continues to provide the Python launcher and LVGL bindings.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -NativeLvgl
tulip/windows/build-standard/native/tulip.exe --native-midi --midi-in 0 -d 2 -C 0
```

Select audio and MIDI indices for the local devices. The native executable
also opens the UI with no arguments. `--native-midi-test` runs the scripted
MIDI note and release sequence. See [Windows build and run instructions](WINDOWS.md).

## Ownership and lifecycle

- The Windows main thread owns SDL and all native LVGL operations. It initializes
  LVGL with the C library allocator and static LVGL global state, supplies
  `SDL_GetTicks`, delivers SDL pointer events to LVGL and runs `lv_timer_handler`
  on the frame loop. SDL's existing logical renderer size maps resized-window
  mouse events to framebuffer coordinates.
- The display layer owns the RGB332 framebuffer and partial draw buffer. LVGL
  borrows the draw buffer and synchronously flushes into the framebuffer. The
  same thread composites it to the existing SDL texture. LVGL owns the
  display descriptor, pointer device and widgets.
- The slider submits an AMY bus 0 volume event under the existing Windows AMY
  control lock shared with MIDI. AMY applies the queued change on its audio
  render path. UI rendering and input processing run on the SDL thread.
- Closing the window ends input delivery and frame processing. The main thread
  signals and joins the AMY control thread and stops WinMM, calls `lv_deinit`
  while the draw buffer is live, then frees the SDL and display resources.
- The native build uses its own object tree and omits the generated Python LVGL
  binding and frozen boot. The standard Windows and ESP32-S3 builds select the
  GC-backed LVGL configuration.

## Build evidence

The builds used VERSION `0.0.0-dev` at base revision
`d754c924e4bfccba996cf759ed07e0d1929dbc00` with the M1-006 changes and
pre-existing workspace edits. Windows reports `windows-x86_64` and
`dirty=true`. ESP-IDF 5.4.1 reports
`tulip-windows-baseline-14-gd754c924-dirty` for ESP32-S3 `TULIP4_R11`.
The firmware fits its app partition with 567,824 bytes free.

| Artifact | Size in bytes | SHA-256 |
| --- | ---: | --- |
| Windows standard Debug | 27,527,521 | `1486eb9151d8c7ff2d11cb28f238701a8fa638873f31c592bbf6fb98113d3c90` |
| Windows standard Release | 26,506,636 | `fdcf48b1e85c7f65cd69cb7a52ca4bd68f92b40d017a20166980c945a92e84d2` |
| Windows native LVGL Debug | 17,292,587 | `8a69be3331cf8ef51ecbf829c83e638ed915f9a26353976469b1a6ac6b6f06b5` |
| Windows native LVGL Release | 16,265,054 | `957461fd480e0e85b3230c84b4533425d2eea97468ebc23aced889fee6a7b611` |
| ESP32-S3 application image | 3,167,728 | `d91d680f40a8b8a6fb95a4b4d117ba629a7c6366dead0a1e521017622f777d35` |

## Automated validation

The documented Windows build script passed for Debug and Release in both
configurations. The Windows smoke suite passed all 14 tests in each build.

- Both native builds rendered the label, slider and button in the SDL window.
  Captured window pixels distinguished the widgets from the background and
  showed the label changing after a mouse event.
- The smoke tests exercise a resized window, mute and restore volume while a
  MIDI note is held, and close before the scheduled Note Off. The process
  exits with status zero after LVGL teardown. They also exercise the complete
  MIDI note and recovery sequence, video startup failure, and rejection of
  `-c` by the native build.
- Both native builds expose the static LVGL global and C allocation entry
  points. The link inputs omit the generated binding and the binaries contain
  neither `mp_lv_roots` nor `mp_lv_init_gc`.
- The native simulator opened the Arturia KeyStep 32 WinMM input and output.
  Its driver counters reported zero errors and drops at close. The standard
  simulator smoke tests exercised the Python launcher, scripts, MIDI observers,
  and MIDI output on the KeyStep. The WinMM queue and Windows build identity
  regressions passed.

The loopback run used DirectSound playback index 2, capture index 0, and WASAPI
loopback index 1 on Discrete 4 Playback 7/8. Below are median 10 ms peaks as a
fraction of full scale during the scripted MIDI playback.

| Interval | Debug | Release |
| --- | ---: | ---: |
| Held note before mute | 0.05803 | 0.05803 |
| Held note with slider at 0% | 0 | 0 |
| Same note after restoring volume | 0.02376 | 0.02395 |
| Second held note | 0.03065 | 0.03065 |

Device initialization failed inside the Windows sandbox for both the baseline
and native build. The desktop and loopback cases ran with local device access
outside the sandbox. Build logs, smoke logs and raw loopback samples are
in `.idf/m1-006/`.

## Manual and untested behavior

The mouse and audible-output checks used automated window input and PCM
capture. Physical mouse use, listening quality, physical MIDI note delivery,
and per-block audio deadlines remain unverified. ESP32-S3 validation was
build-only.

## Remaining MicroPython dependencies and limitations

The native Windows build still uses the MicroPython build infrastructure and
links shared Tulip and AMY bridge code that references VM APIs. The native
entry point excludes VM creation and keeps the callback gate closed. The
standard Windows mode and ESP32-S3 firmware use the VM for the Python
launcher, apps, REPL, VFS, LVGL bindings, scheduled observers and arpeggiator
policy. The firmware also retains VM-backed AMY file hooks.

Native LVGL currently requires a Windows SDL window and handles mouse input.
Device startup error handling still follows the pinned AMY implementation.
The LVGL configuration retains its default assertion behavior under allocation
failure.

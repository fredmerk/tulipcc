# M1-010B independent native Windows build validation

A fresh isolated checkout of commit `fe4beb45f1fb480ae35db83bc16a2d060e870858`
was built with only the dependencies required by native Windows initialized.
The MicroPython submodule remained uninitialized and no prior application build
artifacts were reused.

## Results

- Fresh native Windows Debug and Release builds passed using the documented
  `Build-Desktop.ps1 -NativeLvgl` procedure.
- Each configuration compiled 327 objects. Compiler prerequisites, linker
  inputs, generated headers and executable symbols were inspected. No
  MicroPython, QSTR or `mpy-cross` dependency was present.
- Eight native smoke test executions passed. Four additional audio-dependent
  cases could not initialize the playback device in the isolated environment.
- Host Python versions validated were CPython 3.11.9 and NumPy 2.4.6.
- M1-010A audio validation passed when explicit playback and capture devices
  were selected. The isolated checkout's playback limitation does not alter
  that result.
- Build identity matched the isolated source revision and configuration.
  Debug and Release executable sizes were recorded in the validation output.
- `git diff --check` passed.

## Reproduction

In a separate checkout of the desired committed revision, initialize only the
native dependencies. Keep `micropython/` uninitialized, then run from the
repository root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -NativeLvgl
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Desktop.ps1 -NativeLvgl -Configuration Release
python tools/test_windows.py
```

Use the documented toolchain and SDL2 package in [Windows setup](WINDOWS.md).
Select playback and capture endpoints explicitly when available. The four
blocked executions were limited by playback device initialization. Physical
MIDI delivery, audio deadlines and ESP32-S3 behavior were not validated here.

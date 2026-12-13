# M1-007 Native storage and boot foundations

The Windows native LVGL executable creates or reuses `data` beside the executable
on the main thread before it starts SDL video, WinMM or AMY. It resolves the path
from the executable location and accepts Windows Unicode path names. Startup
reports a Windows error and exits if it cannot initialize the directory. Normal
startup continues to use command-line options and compiled defaults for audio,
MIDI and the UI.

Run the storage regression through the native executable or the Windows smoke
suite.

```powershell
tulip/windows/build-standard/native/tulip.exe --native-storage-test
python tools/test_windows.py NativeStorageSmoke
```

The diagnostic creates a uniquely named file in `data`, writes a binary payload,
reopens it, verifies the bytes and EOF, closes each stream, removes the file and
checks that reopening it reports `ENOENT`. It uses the Windows wide-path form of
`fopen` and the standard `fwrite`, `fread` and `fclose`. It exits before device
initialization. Startup supports the Win32 `MAX_PATH` range and the diagnostic
also inherits the shorter directory limit of `GetTempFileNameW`. Use a writable
installation directory for the native executable.

## Startup and remaining VM dependencies

This follows the storage and startup edges in the [M1-004A dependency audit](audit/M1_004A_ARCHITECTURE.md)
and the lifecycle changes recorded in [M1-004](M1_004_RESULTS.md), [M1-005](M1_005_RESULTS.md)
and [M1-006](M1_006_RESULTS.md).

- **Windows native LVGL.** Startup already skipped frozen `_boot.py`, user
  `boot.py`, and the MicroPython POSIX mount. This build now omits registration
  of AMY's Python overload and sequencer observers and fixes VM callback
  readiness to false at compile time. WinMM routing, AMY's native MIDI mappings,
  the linked drum bank and the M1-006 UI still use their existing paths. The build
  still uses MicroPython make and QSTR generation, and some shared C bridges
  still link against VM code. Native storage currently serves directory setup
  and the diagnostic. AMY file hooks and preset persistence remain outside this
  path, so the change adds no file I/O to rendering.
- **Standard Windows.** The wrapper prepares the Python data tree, the VM mounts
  host files through `VfsPosix`, and frozen boot initializes the `sys`, `user`,
  and `user/lib` layout, the import paths and `user/boot.py`. The VM still runs
  user `boot.py` and optional `main.py`, the REPL, launcher and apps, LVGL
  bindings, file helpers (including screenshots), MIDI observers and
  arpeggiator policy. Neither Windows variant installs the Tulip MicroPython
  AMY file hooks.
- **ESP32-S3.** Frozen boot mounts `system` at `/sys` and `vfs` at `/user`, sets
  the working directory and import paths, provisions the user library directory
  and confirms the active OTA partition. The VM runs user `boot.py`, optional
  `main.py`, the REPL and applications. AMY file open, read, write, seek and close
  use MicroPython VFS objects in the connector's handle table. The other VM
  dependencies include LVGL bindings and scheduled audio, MIDI and input
  observers. NVS initialization and the mapped `drums` partition already use
  native code.

## ESP32-S3 migration requirements

- Preserve on-flash compatibility with the two LittleFS images produced by
  `tulip/fs_create.py`. The R11 partition table labels them `system` and `vfs`
  with subtype `fat`, while the image format is LittleFS v2 with 4 KiB blocks.
  Define native mount ownership and pass the mounted paths to any retained
  Python code. Validate existing media, missing or corrupt storage, and resets
  without formatting existing user data on a mount error.
- Move file transfer and sample I/O to an owning control or storage context
  with bounded handles, close and error handling, and explicit readiness and
  shutdown. The pinned AMY renderer refills file-backed PCM during rendering.
  Preloading or buffering from a non-render context is needed before enabling
  native file streaming under the audio deadline constraint. Replacing the hooks
  alone would keep synchronous reads on that path.
- Separate native boot readiness and OTA confirmation from Python application
  startup. Preserve `/sys` and `/user` compatibility for the remaining Python
  paths until consumers migrate. Firmware storage migration is deferred.

## Build identity

The documented Windows and ESP-IDF wrappers built the task worktree at base
revision `affead44bb83a6d27e8c05a88c25878ea0815f8f` with VERSION `0.0.0-dev`.
The workspace was dirty with the task changes and the pre-existing local
MicroPython and `.vscode/settings.json` files. Windows reports `windows-x86_64`
and `dirty=true` in both variants and configurations. GCC 15.2.0, GNU Make
4.4.1, CPython 3.11.9 and the existing SDL2 2.30.9 package were used.

| Windows build | Bytes | SHA-256 |
| --- | ---: | --- |
| Standard Debug | 27,527,521 | `971ff301b89fdd4366034a72aa9d3658d61f997410f87627244bf4a9180bf980` |
| Standard Release | 26,506,636 | `1fbc8513862ce25b12cf3d6ca55ac0a25e4e2d5c3da88e0662d920fde9440de0` |
| Native LVGL Debug | 17,299,531 | `95e3232a1cef1abb85025d1efeaa402014f7ef6000cf46eed0dd62460b807407` |
| Native LVGL Release | 16,263,146 | `bfb31f48303435b74092680032ae2f3bf71140c3f5c96c9c0bb22ee8738924dc` |

ESP-IDF 5.4.1 (`4c2820d377d1375e787bcef612f0c32c1427d183`) built ESP32-S3
`TULIP4_R11` with the existing firmware lock. The ESP-IDF project descriptor
reports `tulip-windows-baseline-15-gaffead44`. The workspace status above records
the dirty state for this build. The 3,167,728-byte image leaves 567,824 bytes
(15%) in the app partition. Its SHA-256 is
`cde4bdae483938465b77f767c80a4e840d89a499f0ff6cff3665a1c5241cf008`.
All 84 recursive Git dependency entries match the recorded pins.

## Automated validation

| Check | Result |
| --- | --- |
| Windows standard and native LVGL builds | Debug and Release passed |
| Windows Debug smoke suite | 16/16 passed (49.4 s) |
| Windows Release smoke suite | 16/16 passed (42.0 s) |
| ESP32-S3 `TULIP4_R11` firmware build | Passed |
| `git diff --check` | Passed |

The smoke suite exercises the existing standard Python startup, file helpers,
launcher, MIDI observers and WinMM output, and the native MIDI and LVGL paths.
It used playback index 2, capture index 0, WinMM input 0 and output 1 with local
device access. Two storage cases use isolated copies of the native executable
under Unicode directory names and an invalid SDL video driver. They cover
directory creation and reuse, binary file creation, exact readback and EOF,
missing file detection after cleanup, preservation of existing data, and
startup rejection when a regular file occupies the directory path. The two
storage cases also passed separately on Debug inside the sandbox.

Build and test logs are under `.idf/m1-007/`.

## Manual validation and limitations

Windows runtime validation was automated. Physical MIDI delivery, listening
quality and per-block audio timing remain unmeasured. ESP32-S3 validation was
build-only, so on-device mounts, OTA confirmation and reset recovery still
require hardware validation.

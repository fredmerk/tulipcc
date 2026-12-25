# MicroPython retirement Stage D

Native Windows Debug and Release and native ESP32-S3 TULIP4_R11 compiled and
linked in a fresh checkout at `C:\WORSPACE\md-d`. The checkout was clean at
`1b787bb2c5357b4fcfec48d842b824f8a54bcab1`, with version `0.0.0-dev`.
Only AMY was initialized, at `a3bd14b6c6594ac01ee075e30e07c511bb89c471`.
The MicroPython gitlink remained uninitialized and its directory empty.
TinyCC was absent. LVGL and the configuration used by the native targets
were tracked sources under `lv_binding_micropython_tulip`, a historical
directory name. No binding generator, frozen module or `mpy-cross` was used.

## Inputs and builds

The fresh clone used independent Git objects and tracked source files. The
Windows builds reused w64devkit 2.4.0 with GCC 15.2.0, SDL2 2.30.9 and
CPython 3.11.9 with NumPy 2.4.6. The R11 build reused the verified ESP-IDF
5.4.1 installation and its installed Xtensa GCC 14.2.0 and Python tools.
These were the only build inputs shared with the original workspace. The
isolated build folders, generated AMY sources and managed-component tree
started empty. The SDK component manager resolved the three versions from
the checked-in lockfile in the fresh project tree. The compiler cache was
bypassed with `CCACHE_DISABLE=1` and its project cache directory was empty at
the start. Existing original-workspace artifacts were read for comparison
after linking.

From the fresh checkout, the Windows builds ran the documented
`.vscode/Build-Desktop.ps1` wrapper with `-Configuration Debug` or
`-Configuration Release` and explicit `-ToolchainBin`, `-SdlRoot` and `-Python`
paths. `LDFLAGS` added a linker map. Native R11 used the documented command
below with the local SDK and tools locations pointed at the verified installs.

```powershell
$env:CCACHE_DISABLE = '1'
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1 -Native
```

Debug built in 43 seconds, Release in 121 seconds, and native R11 in 201
seconds in this run. Both Windows `--build-info` records identified their
respective configuration, target `windows-x86_64`, the accepted revision and
`dirty: false`. R11 used `BACKGROUND_ONLY` scanout with native audio,
validation and qualification disabled. No legacy firmware was built in the
isolated checkout.

## Dependency and symbol audit

- Windows emitted 323 GCC prerequisite records and 925 distinct resolved
  input paths per configuration. The linker response files, maps and PE
  imports resolved through fresh project sources or the explicit compiler
  and SDL2 installations.
- The R11 application had 1,273 compile database entries and 3,123 distinct
  Ninja compiler prerequisites. The bootloader had 97 entries and 431
  distinct prerequisites. Both maps and the expanded compile paths resolved
  through the clean checkout, including its managed sources, LittleFS and
  SDK defaults, and the pinned ESP-IDF installation.
- Runtime symbol and link-input checks found no MicroPython VM, QSTR, frozen
  modules or TinyCC runtime in either PE or the R11 firmware. The
  dependency lock remained byte-identical to Stage C, with SHA-256
  `5e8c030eb840b03c74d27db63894124bef57dfdefad8081ee77c591128546adc`.

The pre-integration provenance review rechecked the existing records without
compiling or running tests. All 323 project objects linked per Windows
configuration were from their respective isolated object trees. Per
configuration, 555 compiler prerequisites resolved inside the isolated
checkout, 320 inside w64devkit and 50 inside the SDL2 package. The Windows
drum bank source, patched AMY and Miniaudio inputs and build identity headers
resolved inside the isolated checkout. For R11, the 3,123 application
prerequisites resolved to 597 isolated files, 2,268 ESP-IDF files and 258
installed tool files. The 431 bootloader prerequisites resolved to two
isolated files, 375 ESP-IDF files and 54 installed tool files. The application
metadata and prerequisites confirmed isolated generated SDK headers, checked
AMY sources and I2S backport inputs. No previous project objects or generated
project inputs from the original checkout were found in these records.

## Artifact comparisons

The R11 effective and combined `sdkconfig`, application and bootloader SDK
headers, flash arguments, partition table and initial OTA data were
byte-identical to the Stage C native build. The 32 MB flash layout and
partition offsets are compatible with that baseline.

| R11 artifact or section | Stage C native (bytes) | Stage D fresh (bytes) |
| --- | ---: | ---: |
| Application image | 1,199,024 | 1,198,896 |
| Application ELF | 11,127,620 | 11,121,076 |
| Bootloader image | 18,352 | 18,352 |
| `.flash.text` | 463,780 | 463,780 |
| `.flash.rodata` | 653,640 | 653,512 |
| `.iram0.text` | 68,859 | 68,859 |
| `.dram0.data` | 11,324 | 11,324 |
| `.dram0.bss` | 12,688 | 12,688 |

The shorter checkout reduced the size of LVGL diagnostic path strings.
With alignment, `.flash.rodata` and the firmware image each shrank by 128
bytes. The string inventory matched after substituting the checkout prefix.
The 3,077 sized application function symbols matched, with identical
function bodies. Remaining loaded differences were the timestamp in the
application descriptor and relocated read-only addresses, their section
boundary literals, and the matching thread-local offset adjustment. The
ELF also records the new paths in debug information. The bootloader ELF's
only allocated change was its build date and time in `.dram0.bootdesc`.

The Windows comparison uses the existing local Miniaudio lifecycle baseline
built with a dirty `d3afc9dca1e8514d5b1949a3fa0cf9dc5907fb51` identity. Both
new executable files are 5,120 bytes smaller, reflecting checkout-path
changes in debug information and its file alignment. The generated clean
Git identity is one byte longer in read-only data and consumes one byte of
padding. After accounting for that string and padding, `.rdata` matches
byte for byte. Disassembly accounts for the `.text` differences as
references in `main` to strings that moved one byte. Other loaded sections,
including `.data`, `.bss` and the import table, retain their sizes and contents.

| Windows artifact or section | Debug baseline → fresh (bytes) | Release baseline → fresh (bytes) |
| --- | ---: | ---: |
| Executable | 11,032,327 → 11,027,207 | 11,609,354 → 11,604,234 |
| `.text` | 1,391,184 → 1,391,184 | 692,288 → 692,288 |
| `.rdata` | 4,415,248 → 4,415,248 | 4,416,336 → 4,416,336 |
| `.data` | 43,920 → 43,920 | 39,584 → 39,584 |
| `.bss` | 3,072 → 3,072 | 3,072 → 3,072 |

## Native regressions

- Windows WinMM MIDI, module lifecycle including boundary cases, AMY/Juno,
  Miniaudio glue lifecycle and the 11 SDL startup and shutdown cases passed.
- Windows smoke tests passed five cases in each configuration. The two
  playback-dependent cases `test_midi_with_native_lvgl` and
  `test_mouse_controls_and_close_during_note` were explicitly skipped for
  this offline validation.
- R11 mock storage with and without AMY hooks, 31 platform and 12 native
  startup cases, MIDI ingress and TX ownership, and the mock AMY backend
  passed. Storage compile probes passed using the clean native R11 compiler
  metadata.

Stage D received human acceptance. The operator passed both Windows Release
playback-dependent tests, `test_midi_with_native_lvgl` and
`test_mouse_controls_and_close_during_note`, using the isolated Release
executable at the revision recorded above. The operator smoke directory
contains a byte-identical copy of that executable and its generated build
identity. Its executable SHA-256 is
`c2b29c4a50cae4462dc7d5184e4a2b8233d22e2908ce102391831987e3b37fff`.

The historical standalone platform archive probe in
[`tools/test_esp32_platform/compile_esp32.py`](../tools/test_esp32_platform/compile_esp32.py)
still follows the legacy build-directory workflow documented in
[M1-011E](M1_011E_RESULTS.md#reproduction-and-validation). Its dependency on
legacy `project_description.json`, `CMakeCache.txt` and `compile_commands.json`
is a Stage E cleanup item. The legacy procedure was outside this run. The
native build compiled `native_platform.c` directly and the platform host
harness passed all 31 cases.

Logs, maps and local audit scripts are under `C:\WORSPACE\md-d\.idf\stage-d`.
No hardware was flashed. This offline evidence leaves the B3C, B4 and B5
qualification and activation gates in force.

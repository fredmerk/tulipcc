# MicroPython retirement summary and Stage E5

Stages E4 and E5 received human acceptance. This completes the MicroPython
retirement milestone for the supported native targets.

Stage E5 validates E4 commit `108da41f01e8ececedd3b6b709cba3f1ff0a121a`
in `C:\WORSPACE\me-5`. The only project submodule is AMY at
`a3bd14b6c6594ac01ee075e30e07c511bb89c471`. The pre-E4 comparison is
`d1a91fed738931b6032c46287f8efdef2c9cbbbf` in a separate checkout at
`C:\WORSPACE\me-4`, with the same AMY pin. Both checkouts started clean,
without application objects, CMake caches, managed-component trees or
generated project sources. The comparison checkout's MicroPython gitlink
was uninitialized. The E5 checkout has no MicroPython or TinyCC gitlink.

Both checkouts reused the verified ESP-IDF 5.4.1 and Xtensa GCC 14.2.0
installations, w64devkit 2.4.0 with GCC 15.2.0, SDL2 2.30.9, and
CPython 3.11.9 with NumPy 2.4.6. The locked ESP-IDF package cache was
seeded from the Stage D download cache. Build and generated sources were
created within the corresponding checkout. `CCACHE_DISABLE=1` was set.

## Retirement stages

| Stage | Result |
| --- | --- |
| A | Recorded historical source refs, exact dependency revisions, toolchains, bootstrap inputs, licenses and reproducibility limits in the [legacy manifest](LEGACY_TULIP_BUILD_MANIFEST.md). |
| B | Extracted the four pinned LittleFS files byte for byte and preserved disk formats 2.0 and 2.1. [Stage B results](MICROPYTHON_RETIREMENT_B_RESULTS.md) |
| C | Extracted the two pinned SDK defaults in their original order. The effective configuration and R11 artifacts matched. [Stage C results](MICROPYTHON_RETIREMENT_C_RESULTS.md) |
| D | Built native Windows and R11 from a fresh AMY-only checkout and passed focused regressions and operator playback checks. [Stage D results](MICROPYTHON_RETIREMENT_D_RESULTS.md) |
| E1 and E2 | Verified the local MicroPython backup and retained the native platform compile probe. Historical AMY and LVGL probes remain associated with their original revisions. [Recovery and probe results](MICROPYTHON_RETIREMENT_E1_E2_RESULTS.md) |
| E3 | Retired legacy build entry points and CI, made native R11 the default, and preserved disabled deployment workflow evidence and qualification gates. [Stage E3 results](MICROPYTHON_RETIREMENT_E3_RESULTS.md) |
| E4 | Removed the MicroPython gitlink, binding infrastructure and exclusively VM-dependent files within the accepted scope. Preserved the relocated original, independent recovery archive, native LVGL, pins, assets and notice records. [Stage E4 results](MICROPYTHON_RETIREMENT_E4_RESULTS.md) |

## Repository metrics

| Metric | Before E4 | Committed E4 |
| --- | ---: | ---: |
| Direct project submodules | 2 | 1 |
| Recursive submodules including direct gitlinks | 84 | 1 |
| Tracked files excluding gitlinks | 2,286 | 1,968 |
| Tracked bytes excluding history and submodule checkouts | 277,208,218 | 264,100,198 |
| Tracked source and tooling bytes | 22,778,614 | 19,829,204 |

The 290 retired source and tooling files account for 81,002 lines. The
historical port sources, shared desktop glue, applicable notices and Git
references remain available. The original modified MicroPython checkout
and independent E1 archive remain outside the active repository.

## Build commands and regressions

From the isolated root, run `.vscode/Build-Desktop.ps1` once with
`-Configuration Debug` and once with `-Configuration Release`, passing
the verified `-ToolchainBin`, `-SdlRoot` and `-Python` explicitly. Set
`CCACHE_DISABLE=1` for the R11 builds and run the firmware wrapper with no
options for the default profile. Use `-NativeAudio -NativeValidation
-NativeQualification -NativeScanout DIRECT_PSRAM -ValidationWorkload LOCAL`
for the offline qualification build.

- Windows Debug and Release reported version `0.0.0-dev`, target
  `windows-x86_64`, their respective configuration and the clean E4 revision.
  Debug built in 74 seconds and Release in 210 seconds during the concurrent
  validation runs. All seven smoke tests passed in each configuration with
  zero skips, in 12.431 and 10.993 seconds respectively. This included LVGL
  MIDI playback and closing during a held note on the Discrete 4 endpoint.
- R11 default and audio-enabled qualification both compiled and linked, in
  355 and 275 seconds respectively. The project metadata reports target
  `esp32s3` and `tulip-windows-baseline-77-g108da41f` in both builds.
- Windows MIDI, module lifecycle including underflow and overflow, AMY/Juno,
  the 11 SDL lifecycle cases, the Miniaudio glue startup, failure, cleanup,
  and restart checks, and the build identity regression passed.
- R11 host tests passed for storage with and without AMY hooks, the 36
  platform readiness and shutdown cases, 14 native startup cases, 12 MIDI
  ingress cases, 11 TX cases, the AMY/I2S backend mocks and the I2S backport
  fault test. The native platform and both storage compile probes passed
  against the fresh R11 compiler metadata. The platform probe checks
  prerequisites and rejects VM symbols and direct `nvs_flash_erase` calls.

## Build provenance and consistency

Each Windows configuration linked 323 project objects from its own object
directory. Each had 925 distinct compiler prerequisites from the isolated
checkout, w64devkit or SDL2. The R11 application had 1,273 default and 1,276
qualification compiler entries, with 3,123 and 3,129 distinct prerequisites.
Each R11 bootloader had 97 compiler entries and 431 distinct prerequisites.
The R11 prerequisites came from fresh project sources and outputs, the
verified SDK, and its installed toolchain. Compile records, linker maps,
Windows link inputs and imports, and PE and ELF symbols showed no MicroPython
or TinyCC dependencies. The deferred MIDI ingress/TX services and AMY file
hook registration were absent from both linked firmware applications.

The three active CI workflow definitions and their referenced local tools
checked out correctly. The syntax audit, AMY documentation and keyword pin
checks, VS Code definitions, current documentation links and the license
inventory check passed. The 243 active asset entries and sole gitlink
matched the inventory. The archived Git objects and inventory rows are intact,
and the moved pycparser and PLY license texts match their original Git blobs.
The inventory check leaves distribution license clearance to release review.

## Artifact and configuration comparison

| Artifact or section | Windows Debug | Windows Release |
| --- | ---: | ---: |
| Executable bytes, pre-E4 and E4 | 11,027,207 | 11,604,234 |
| `.text` | 1,391,184 | 692,288 |
| `.rdata` | 4,415,248 | 4,416,336 |
| `.data` | 43,920 | 39,584 |
| `.bss` | 3,072 | 3,072 |

All Windows loaded bytes matched after replacing the embedded Git SHA. The
other differences were checkout paths and string-table offsets in DWARF.
Decoded DWARF matched after normalizing checkout paths and string references.

The R11 effective and combined SDK configurations, generated application and
bootloader configuration, managed-component lockfile, flash arguments,
partition table and initial OTA data were byte-identical in each comparison.
Flash remains `dout`, 80 MHz, 32 MB. The decoded partition table has equal
3,735,552-byte application slots at `0x10000` and `0x3a0000`, followed by
the original system, VFS and drums partitions. The default build retains
`BACKGROUND_ONLY` scanout with audio, validation and qualification disabled.
The firmware wrapper still rejects flashing before SDK activation and
enforces the explicit qualification flags. No hardware was flashed.

| R11 bytes, pre-E4 and E4 | Default | Audio-enabled qualification |
| --- | ---: | ---: |
| Application image | 1,198,896 | 1,207,440 |
| Application ELF | 11,121,076 | 11,207,864 |
| Bootloader image | 18,352 | 18,352 |
| Bootloader ELF | 566,424 | 566,432 |
| `.flash.text` | 463,780 | 469,372 |
| `.flash.rodata` | 653,512 | 655,672 |
| `.iram0.text` | 68,859 | 69,571 |
| `.dram0.data` | 11,324 | 11,400 |
| `.dram0.bss` | 12,688 | 17,048 |

R11 loaded differences were limited to checkout paths in LVGL diagnostic
strings and build timestamps in the application and bootloader descriptors.
The ELF debug changes were checkout paths and reordered string tables with
corresponding offsets. Decoded DWARF matched after normalization. The firmware
comparison verified each segment, the embedded application ELF SHA-256 and
the recalculated image checksums and appended digests. Code and writable
memory sections matched byte for byte in each profile. Both builds retained
the existing two board Kconfig warnings, for `XTAL_FREQ_AUTO` and
`SPIRAM_CACHE_WORKAROUND`. The isolated SDK junction resolved to the verified
SDK installation, as expected in the configure log.

Build, test and map logs remain in `C:\WORSPACE\me-5\.idf\stage-e5`.
The dependency and byte comparison outputs are in the original workspace's
ignored `.idf/micropython-retirement-e4` evidence directory.

## Remaining technical debt

The retirement leaves synchronous Miniaudio driver stalls and internal
joins, and WinMM startup and shutdown waits, open for Windows release
qualification. R11 still requires B3C physical timing and fault evidence,
B4 native MIDI/USB integration and measurement, and B5 runtime readiness,
recovery and activation acceptance. File operations and production audio
remain subject to their existing gates. Dual-target installation, recovery,
and distribution license clearance remain release requirements. The
[technical debt register](TECHNICAL_DEBT.md) and [roadmap](../ROADMAP.md)
record those prerequisites.

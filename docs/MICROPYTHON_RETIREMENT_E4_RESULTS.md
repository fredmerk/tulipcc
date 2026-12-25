# MicroPython retirement E4

Stage E4 starts at `d1a91fed738931b6032c46287f8efdef2c9cbbbf`. That revision
preserves the retired files and their per-file notices. The
[retirement path index](audit/archive/E4_RETIRED_VM_PATHS.tsv) records the
original Git object for every removed path. Use the
[historical build manifest](LEGACY_TULIP_BUILD_MANIFEST.md) when working with
older Tulip builds.

## Local preservation

Before removing the gitlink, the 6,646,814,720-byte E1 archive was rehashed
and matched `e544992071e8f6ad317aaa860e3b1f4e79ee977bfc2c987d0ad64e88371736dc`.
The modified files also matched the E1 record in the original and recovered
worktrees. The archive remains at
`C:\WORSPACE\modula-micropython-backup-621a77f6`, and its verified recovery
copy remains at `C:\WORSPACE\mpr621a`. The
[E1 recovery procedure](MICROPYTHON_RETIREMENT_E1_E2_RESULTS.md#e1-local-recovery)
records the archive layout and verification commands.

The original modified checkout and its Git metadata were moved together to
`C:\WORSPACE\mp-original-d1a91fed`, under `micropython` and
`.git\modules\micropython` respectively. The relocated checkout retained its
pinned HEAD, staged and unstaged diffs, index entries, and untracked files.
Verification also matched all 82 nested revisions and confirmed their Git
metadata resolves inside the relocated directory. Keep these relative paths
together. The E1 archive remains an independent recovery option.

## Removed and retained inputs

- The active project drops the MicroPython gitlink and its `.gitmodules`
  entry. The historical shell and CI bootstraps that initialized nested
  MicroPython dependencies were retired. The archived deployment workflows
  remain disabled and are kept as evidence for their original revisions.
- The LVGL binding generator, binding build rules, vendored `pycparser`, fake
  libc headers, VM drivers, examples and binding tests were retired. Native
  compile records and the retired generator's own imports identified
  `pycparser` as a binding-only dependency. The exact
  [pycparser](../LICENSES/pycparser-LICENSE.txt) and
  [PLY](../LICENSES/PLY-LICENSE.txt) license texts remain available.
- The unused R11/AMYboard VM component rules, frozen manifests, frozen boot
  modules, QSTR tools and exclusively VM-side runtime glue were removed.
  Mixed native/legacy files and deferred transport reference sources were
  retained, including the shared helper pair referenced by the old USB/T-Deck
  source. Host CPython scripts and test harnesses remain in place.
- The retired Linux, macOS, web and VCV Rack port sources remain available as
  historical evidence. Removing their remaining VM sources and shared desktop
  glue separately would require an explicit review of that historical scope.
- The [MicroPython dependency rows](audit/archive/E4_MICROPYTHON_DEPENDENCIES.csv)
  and [binding example asset rows](audit/archive/E4_BINDING_ASSETS.csv) moved
  to historical inventories with their original status and hashes.

The complete vendored LVGL tree, `lv_conf.h`, native override, and native
fonts are unchanged. Both native targets continue to exclude the upstream
MicroPython allocator backend. AMY remains pinned to
`a3bd14b6c6594ac01ee075e30e07c511bb89c471`. The vendored LittleFS 2.8.1
sources, SDK defaults, partition inputs and R11 qualification and activation
gates are unchanged.

## Repository metrics

Counts include only Git paths and bytes of tracked blobs, excluding object
history, ignored artifacts and dependency checkout contents. Direct and
recursive gitlink counts include the project root dependencies. Source/tool
bytes use the same text source and build/tooling extension set before and
after, excluding assets and prose documentation.

| Metric | Before | After |
| --- | ---: | ---: |
| Direct project submodules | 2 | 1 |
| Recursive project submodules, including direct gitlinks | 84 | 1 |
| Tracked paths, including gitlinks | 2,288 | 1,969 |
| Tracked files, excluding gitlinks | 2,286 | 1,968 |
| Tracked tree footprint in bytes | 277,208,218 | 264,100,198 |
| Tracked source and tooling bytes | 22,778,614 | 19,829,204 |

The 290 deleted source and tooling files account for 81,002 lines in the same
source and tooling set. The contents of the removed submodule are excluded.

## Remaining build dependencies

Both targets use the pinned AMY checkout, tracked LVGL and host CPython tooling.
Windows uses the approved MinGW/w64devkit and SDL2 installation, with NumPy
for AMY sample generation. R11 uses ESP-IDF 5.4.1 and the locked touch and mDNS
components, Xtensa GCC 14.2.0, CMake, Ninja, the tracked SDK defaults, and
vendored LittleFS. No dependency version changed.

## Focused validation

The E3 Windows Debug and Release and R11 native and bootloader prerequisite
records contained no retirement candidates. With MicroPython physically absent,
R11 default and qualification profiles both configured successfully in empty
build directories. The default had 1,273 compile entries and audio off. The
qualification profile had 1,276 entries. Each matched the corresponding pre-E4
source list after normalizing build-directory paths. Both used vendored LittleFS
and none of the retired paths. The effective `sdkconfig`, combined defaults,
generated SDK header, CMake and JSON settings, and dependency lockfile were
byte-identical. Partition inputs and native LVGL files were unchanged.

The older local qualification build directory still lists the pre-Stage-B
MicroPython LittleFS paths in its historical dependency database. That directory
was preserved as evidence. The current graph checks used fresh configurations.

The license inventory check passed for 243 assets and the AMY gitlink. The
retained Python syntax audit passed for 40 files. `git diff --check` passed
for the complete prospective change, including the archived evidence files.
Full clean-checkout builds and native regression validation remain for Stage E5.

# M1-011C Native ESP32-S3 storage foundation

Validated on 2026-12-19 on branch `modula/m1-011c-native-storage`, revision
`0542dea1e1fa8905e780c1b99344f6103771bd47`, Modula VERSION `0.0.0-dev`,
with a dirty worktree (local settings and new task files). This addresses
D-12 and OD-3 in the [MicroPython removal plan](architecture/MICROPYTHON_REMOVAL_PLAN.md)
and the storage requirements in [M1-007](M1_007_RESULTS.md).

## Existing layout and format

TULIP4_R11 uses `tulip/esp32s3/boards/N32R8/tulip-partitions-32MB.csv`.
The decoded regression build's partition table confirms the following geometry.

| Label | Existing type/subtype | Offset | Size (bytes) | 4 KiB blocks |
| --- | --- | ---: | ---: | ---: |
| `system` | data/fat | `0x730000` | `0x300000` (3,145,728) | 768 |
| `vfs` | data/fat | `0xa30000` | `0x1230000` (19,070,976) | 4,656 |

The `fat` subtype is historical. `tulip/fs_create.py` uses the host `littlefs`
package and explicitly sets `block_size=4096`, the partition-derived block
count and `disk_version=0x00020000` (LittleFS v2.0). It writes a user image
containing `boot.py` and a system image containing application, example and
image files. The existing firmware's shared frozen `_boot.py` mounts the
partitions at `/sys` and `/user` through MicroPython.

The existing MicroPython VFS uses LittleFS v2 with 32-byte read/program units,
128-byte caches, 32-byte lookahead and a wear-leveling cycle setting of 100.
The ESP32 `Partition` block device uses 4096-byte blocks and native
`esp_partition_read`, `esp_partition_write` and `esp_partition_erase_range`.
The pinned LittleFS engine supports disk version 2.1, so an already-used
partition may have that version. The engine can upgrade an older superblock
before its first write with the default configuration.

## Dependency choice and license

Reuse the four standalone LittleFS files `lfs2.c`, `lfs2.h`, `lfs2_util.c`
and `lfs2_util.h` from `micropython/lib/littlefs` in the existing MicroPython
pin `82e69df33e379bf491bea647e217d6d56c5b8090`. Its local Git history records
update `7ad84e0422a521fe97ce5d742df280c6b8a3ff87` to upstream LittleFS v2.8.1.
The library header reports API version `0x00020008` and current disk version
`0x00020001`. The source paths and content hashes are available from the
recorded submodule revision. No external component, downloaded package,
source copy or pin change is needed.

The four pinned source files carry BSD-3-Clause SPDX identifiers and copyright
notices for the LittleFS authors (2022) and Arm Limited (2017). These original
files and notices remain intact. The upstream project publishes its
[BSD-3-Clause license](https://github.com/littlefs-project/littlefs/blob/master/LICENSE.md).
The tagged v2.8.1 license page could not be retrieved in this session; the
local pinned source headers establish the applicable license. Source and
binary redistribution must retain the applicable copyright, conditions and
disclaimer, consistent with the existing [license policy](audit/LICENSE_POLICY.md).
No distribution or release is part of this task. The exact tagged license
text remains subject to the existing distribution notice review.

## Native implementation

`tulip/esp32s3/native_storage.c` and `native_storage.h` implement a small
partition-relative C API using the actual ESP-IDF partition functions and
standalone LittleFS. The API selects the system or user volume explicitly,
checks its expected label, subtype, address, size and erase geometry, and
supports mount, unmount, open, read, write, seek, sync, close, mkdir and remove.
Open modes cover read, truncate/create, existing read-write and append/create.
The caller owns the volume-relative path and all file operations in a serialized
control context outside the audio render path. There is no storage worker.

The archive uses `LFS2_NO_MALLOC` with fixed filesystem caches and lookahead
buffers per volume, and eight fixed file slots shared across both volumes.
Positive handles are issued monotonically, and closed handles become invalid.
The API returns negative LittleFS error codes, with explicit codes for busy,
missing/unmounted volumes and handle exhaustion. ESP partition failures map
to `LFS2_ERR_IO`. Zero-byte reads/writes succeed for valid handles and modes;
read EOF returns zero. Unmount rejects open handles. Close invalidates the
handle even if LittleFS reports an error committing the file, because the
pinned close implementation releases its file state in that case. No dynamic
allocation is used by the native wrapper or its LittleFS configuration.

Mount uses `LFS2_MULTIVERSION` to avoid changing disk versions. It first
mounts with program and erase callbacks disabled, inspects the superblock
version using `lfs2_fs_stat`, and remounts with an explicit 2.0 version if
necessary. An existing 2.1 volume uses the default 2.1 configuration. Writes
and erases become available only after the complete mount succeeds. All mount
errors return to the caller. The wrapper has no formatting operation or
reference to `lfs2_format`. A failed mount releases its internal state and
can be retried. The two volume mounts are independent; callers requiring
both volumes can unmount the first if the second fails.

The native archive is deliberately built in isolation. `LFS2_MULTIVERSION`
changes the LittleFS configuration ABI, and the existing firmware already
contains a separate LittleFS build without that option. Linking the native
archive into the VM firmware could resolve calls against an incompatible
`lfs2_config` layout or result in duplicate symbols. Its original CMake
sources and boot code remain unchanged. A future native-only target can link
`libmodula_storage.a` once its storage owner is
ready. Existing firmware startup continues to own both partitions exclusively.
The native API creates no MicroPython mtime attributes; existing file attributes
are compatible, and the test verifies an existing attribute remains intact.
AMY file hooks remain deferred to M1-011D.

## Reproduction

From the repository root in native Windows PowerShell with the existing
workspace ESP-IDF 5.4.1 environment and CPython 3.11.9:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .vscode/Build-Tulip.ps1
python tools/test_esp32_storage/compile_esp32.py

$env:Path = "$(Resolve-Path .idf/host/w64devkit/bin);$env:Path"
$out = 'tulip/esp32s3/build/m1-011c'
gcc -std=c11 -O0 -g -Wall -Wextra -Werror `
    -DLFS2_MULTIVERSION -DLFS2_NO_MALLOC -DLFS2_NO_DEBUG `
    -Itulip/esp32s3 -Itools/test_esp32_storage -Imicropython/lib/littlefs `
    tools/test_esp32_storage/test_storage.c tulip/esp32s3/native_storage.c `
    micropython/lib/littlefs/lfs2.c micropython/lib/littlefs/lfs2_util.c `
    -o "$out/test_storage.exe"
& "$out/test_storage.exe"
```

The compile probe reuses the ESP-IDF `esp_partition` component's actual
compiler flags from the R11 compile database and adds only the pinned LittleFS
include path and its native configuration flags. It compiles the three native
objects independently, verifies all GCC `-MD` prerequisites and undefined
symbols, then archives the objects using the Xtensa toolchain. No firmware is
linked by that probe. The host harness compiles the same native wrapper and
LittleFS sources with a mock ESP partition API implementing bounded NOR
read/program/erase operations in disposable memory images.

## Executed validation

| Check | Result |
| --- | --- |
| Partition geometry | Decoded built table matches both existing offsets and sizes. |
| LittleFS format compatibility | Passed direct-LittleFS fixtures with real partition block counts and disk version 2.0 for both labels, and 2.1 for `vfs`. Verified native reads/writes, remount with legacy default version configuration, original file/mtime attribute and unchanged superblock disk version after writes. |
| File operations | Passed multi-block binary write/readback, exact EOF, sync, relative/absolute seek, append, mkdir/remove, missing files, invalid mode operations, bounded handle exhaustion, stale handles and independent volume unmount. |
| Failure and cleanup | Passed blank/corrupt media, missing label, incorrect address/size and read I/O failures. Write/erase counters remained zero during failed mounts and successful mount discovery. Injected close write failure propagated `LFS2_ERR_IO` and released the handle; subsequent mount and direct fixture verification passed. |
| Native ESP32-S3 compilation | Passed `native_storage.o`, `lfs2.o`, `lfs2_util.o`; all three present in `libmodula_storage.a`. |
| Compiler prerequisites | 43 unique paths. The only prerequisites under the MicroPython tree are the four standalone LittleFS files. No VM headers. |
| Undefined symbols | No MicroPython runtime references. The wrapper references LittleFS functions and ESP partition APIs; the LittleFS objects reference the CRC implementation, C library and compiler routines. The wrapper object has no `lfs2_format` reference. |
| TULIP4_R11 regression firmware | Passed with `.vscode/Build-Tulip.ps1` using workspace tool access. `nm --defined-only` confirms that the final firmware ELF has no `modula_storage_*` symbols. |
| `git diff --check` | Passed. |

The Python `littlefs` image generator package is absent from the existing
host and ESP-IDF Python environments. No new installation was made. The
disposable fixtures reproduce the image generator's explicit block geometry
and disk format using the pinned C engine. Compatibility evidence therefore
covers the existing on-disk formats and legacy default reader configuration,
not a freshly generated full system image or a physical device partition.

## Build identity and limits

Host tests used w64devkit GCC 15.2.0. The ESP32-S3 native archive and regular
firmware used Xtensa GCC 14.2.0 (`esp-14.2.0_20241119`) and ESP-IDF 5.4.1.
The generated SDK configuration SHA-256 is
`83baa5afdd885ae1007ab01c4b983e72c61a6d3d02c35956ec4338bf31dd5165`.
The native storage object's static BSS is 2,888 bytes, with no dynamic
LittleFS allocations. The separate native archive is 669,636 bytes including
debug information; its SHA-256 is
`028165b1d8bb30251eeaa95e0c5fcefc596d2ccf6d64222baf098f6db4bdf3b5`.

The regression firmware's project description reports
`tulip-windows-baseline-38-g0542dea1`, target `esp32s3`, ESP-IDF `v5.4.1`.
The full worktree identity above records local untracked files, which are
excluded by the firmware's Git version generation. The image is 3,168,384
bytes (`0x305880`), leaving 567,168 bytes (`0x8a780`, 15%) in the 3,735,552-byte
application partition. SHA-256 is
`2cba802405150f8712390b2f9c896a2a72203f238bbd114437370134a1ff67da`.

Logs, prerequisites, native archive, compiler commands, symbol inspection
and host test results are under `tulip/esp32s3/build/m1-011c/`.
Windows product sources and build rules were untouched. AMY and MicroPython
pins remain `a3bd14b6c6594ac01ee075e30e07c511bb89c471` and
`82e69df33e379bf491bea647e217d6d56c5b8090`, respectively. The pinned LittleFS
source diff is empty; the pre-existing local MicroPython modifications and
VS Code settings were preserved.

Validation covers off-device storage operations and ESP32-S3 object compilation.
The existing MicroPython firmware is the only firmware linked in this task.
Native firmware linkage, actual device mounts, flash persistence and reset or
power-loss recovery on hardware remain to be validated. No physical device
storage access, flashing, erasing, partition changes, dependency updates,
commits or pushes were performed.
